// Copyright 2026 Yuriha
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// Unit 5 (Phase 2): RNN adapter — load + vocab map. IMPLPLAN-5 §4.
// Algorithm mirrors the empirically bit-exact probe (/tmp/opencode/probe5.cpp
// Part 1+2). Scoring methods (initialState/step/finish/resolveUnknownId) adapt
// probe Part 4 (IMPLPLAN-6 §4).
#include "eternitype/rnn_scorer.h"

#include <cstddef>
#include <cstring>
#include <new>
#include <string>
#include <utility>
#include <vector>

#include "core/analysis/rnn_id_resolver.h"
#include "core/analysis/rnn_scorer.h"
#include "core/dic/darts_trie.h"
#include "core/dic/dictionary.h"
#include "core/dic/field_reader.h"
#include "core/env.h"
#include "core/impl/model_format.h"
#include "rnn/mikolov_rnn.h"
#include "util/array_slice.h"
#include "util/serialization.h"
#include "util/types.hpp"

using jumanpp::i32;
using jumanpp::u32;
using jumanpp::Status;
using jumanpp::StringPiece;
namespace core = jumanpp::core;
namespace util = jumanpp::util;
namespace rnn = jumanpp::rnn;

namespace eternitype {

// Mirror of RnnModelHeader (rnn_scorer_gbeam.cc:348-373). Field order is
// binding: it must match the serialized layout exactly, with identical member
// types so jpp's SerializeImpl dispatches the same way.
struct RnnHeaderMirror {
  core::analysis::rnn::RnnInferenceConfig config;
  i32 unkIdx = 0;
  std::vector<u32> fields;
  rnn::mikolov::MikolovRnnModelHeader rnnHeader{};
};

template <typename Arch>
void Serialize(Arch& a, RnnHeaderMirror& o) {
  a& o.config.nceBias;
  a& o.config.unkConstantTerm;
  a& o.config.unkLengthPenalty;
  a& o.config.perceptronWeight;
  a& o.config.rnnWeight;
  a& o.config.eosSymbol;
  a& o.config.unkSymbol;
  a& o.config.rnnFields;
  a& o.config.fieldSeparator;
  a& o.unkIdx;
  a& o.fields;
  a& o.rnnHeader.layerSize;
  a& o.rnnHeader.maxentOrder;
  a& o.rnnHeader.maxentSize;
  a& o.rnnHeader.vocabSize;
  a& o.rnnHeader.nceLnz;
}

namespace {

// jumandic feature index -> Morpheme member (IMPLPLAN-5 §2.4). Stock keys the
// known-index vocabulary on the BASEFORM storage position — settled by
// probe8 (bit-exact vs stock on kanji inputs): 医者→2389, 今日→109, 行く→78,
// and the conjugated 行った→78 (= vocab word 行く: baseform keying), while the
// reading key gives DIFFERENT vocab words (59415/4104/581) and even MISSES
// for conjugated forms (行った's reading いった is absent from the trie).
// Field layout (FieldHolder-verified): surface=0, pos=1, subpos=2,
// conjFORM=3, conjTYPE=4, baseform=5, reading=6.
using MorphIntMember = i32 Morpheme::*;
constexpr size_t kFieldMemberCount = 7;
constexpr MorphIntMember kFieldMembers[kFieldMemberCount] = {
    &Morpheme::surfacePtr,  &Morpheme::posPtr,      &Morpheme::subposPtr,
    &Morpheme::conjFormPtr, &Morpheme::conjTypePtr, &Morpheme::baseformPtr,
    &Morpheme::readingPtr,
};

// Unit 12 (§9 batching): thread-local scratch for RnnScorer::stepBatch. It
// grows monotonically and is reused across calls; every buffer is 64-byte
// aligned because Eigen::Map<Aligned64> (mikolov_rnn_impl.h) requires it.
constexpr size_t kBatchAlign = 64;

template <typename T>
T* alignedBatchAlloc(size_t count) {
  return static_cast<T*>(
      ::operator new(count * sizeof(T), std::align_val_t(kBatchAlign)));
}

template <typename T>
void alignedBatchFree(T* ptr) {
  ::operator delete(ptr, std::align_val_t(kBatchAlign));
}

struct BatchWorkspace {
  float* ctx = nullptr;       // item-order from-states, N * layer
  float* emb = nullptr;       // item-order right embeddings, N * layer
  float* newCtx = nullptr;    // item-order next states, N * layer
  float* ctxKnown = nullptr;  // compacted known-subset from-states, K * layer
  float* nce = nullptr;       // compacted known-subset nce rows, K * layer
  float* scores = nullptr;    // K
  i32* ctxIds = nullptr;      // K * ctxLen
  i32* rightIds = nullptr;    // K
  size_t capCtx = 0;
  size_t capEmb = 0;
  size_t capNewCtx = 0;
  size_t capCtxKnown = 0;
  size_t capNce = 0;
  size_t capScores = 0;
  size_t capCtxIds = 0;
  size_t capRightIds = 0;

  ~BatchWorkspace() {
    alignedBatchFree(ctx);
    alignedBatchFree(emb);
    alignedBatchFree(newCtx);
    alignedBatchFree(ctxKnown);
    alignedBatchFree(nce);
    alignedBatchFree(scores);
    alignedBatchFree(ctxIds);
    alignedBatchFree(rightIds);
  }

  template <typename T>
  static void grow(T*& ptr, size_t& cap, size_t need) {
    if (need <= cap) {
      return;
    }
    alignedBatchFree(ptr);
    ptr = alignedBatchAlloc<T>(need);
    cap = need;
  }

  void ensure(size_t nItems, size_t nKnown, size_t layer, size_t ctxLen) {
    grow(ctx, capCtx, nItems * layer);
    grow(emb, capEmb, nItems * layer);
    grow(newCtx, capNewCtx, nItems * layer);
    grow(ctxKnown, capCtxKnown, nKnown * layer);
    grow(nce, capNce, nKnown * layer);
    grow(scores, capScores, nKnown);
    grow(ctxIds, capCtxIds, nKnown * ctxLen);
    grow(rightIds, capRightIds, nKnown);
  }
};

thread_local BatchWorkspace g_batchWorkspace;

}  // namespace

struct RnnScorer::RnnData {
  // Anchors every StringPiece view below (data points into the env's mmap;
  // the JumanppEnv must outlive the scorer).
  core::model::ModelInfo modelInfo;

  core::analysis::rnn::RnnInferenceConfig config;
  i32 unkIdx = 0;
  std::vector<u32> fields;
  rnn::mikolov::MikolovRnnModelHeader rnnHeader{};

  core::dic::DoubleArray knownIdx;
  core::dic::DoubleArray unkIdxTrie;

  rnn::mikolov::MikolovRnn rnn;
  // Views into modelInfo.data[4] / data[5], each V x L floats.
  util::ArraySlice<float> embeddings;
  util::ArraySlice<float> nceEmbeddings;

  RnnLoadConfig cfg;
  std::string eosSymbol;
  std::string unkSymbol;
  std::vector<std::string> rnnFieldNames;

  // maxentOrder - 1, floored at 1 (gatherPrevStateIds fills all slots with
  // the immediate previous id).
  size_t ctxLen = 1;
  // Position of the "未定義語" string in the pos column; the constant part of
  // the unk-index key for a runtime unknown.
  i32 posUnknownPtr = -1;

  // Shared NCE scoring construction for step (known ids) and finish (EOS):
  // one site for the probe5-verified buffer / ParallelStepData shape.
  float scoreKnown(const RnnState& from, i32 rightId, size_t nceRow) const;
};

RnnScorer::RnnScorer() = default;
RnnScorer::~RnnScorer() = default;

Status RnnScorer::load(const core::JumanppEnv* env, RnnScorer* result,
                       const RnnLoadConfig& cfg) {
  if (env == nullptr || result == nullptr) {
    return Status::InvalidParameter() << "RnnScorer::load: null argument";
  }

  auto mi = env->modelInfoCopy();
  const auto* part = mi.firstPartOf(core::model::ModelPartKind::Rnn);
  if (part == nullptr) {
    return Status::InvalidState() << "RnnScorer::load: model has no RNN part";
  }
  if (part->data.size() != 7) {
    return Status::InvalidState()
           << "RnnScorer::load: RNN part has " << part->data.size()
           << " blobs, expected 7";
  }

  RnnHeaderMirror hdr{};
  {
    util::serialization::Loader l{part->data[0]};
    if (!l.load(&hdr)) {
      return Status::InvalidState() << "RnnScorer::load: failed to parse header";
    }
  }

  const size_t lsz = static_cast<size_t>(hdr.rnnHeader.layerSize);
  const size_t vsz = static_cast<size_t>(hdr.rnnHeader.vocabSize);
  const size_t msz = static_cast<size_t>(hdr.rnnHeader.maxentSize);
  if (lsz == 0 || vsz == 0 || msz == 0) {
    return Status::InvalidState() << "RnnScorer::load: empty model dimensions";
  }

  constexpr size_t kHeaderBytes = 73;
  constexpr size_t kFloatSize = sizeof(float);
  if (part->data[0].size() < kHeaderBytes ||
      part->data[3].size() < lsz * lsz * kFloatSize ||
      part->data[4].size() < vsz * lsz * kFloatSize ||
      part->data[5].size() < vsz * lsz * kFloatSize ||
      part->data[6].size() < msz * kFloatSize) {
    return Status::InvalidState() << "RnnScorer::load: short RNN blob";
  }

  auto data = std::make_unique<RnnData>();
  data->config = hdr.config;
  data->unkIdx = hdr.unkIdx;
  data->fields = std::move(hdr.fields);
  data->rnnHeader = hdr.rnnHeader;
  data->cfg = cfg;
  data->eosSymbol = hdr.config.eosSymbol.value();
  data->unkSymbol = hdr.config.unkSymbol.value();
  data->rnnFieldNames = hdr.config.rnnFields.value();

  Status knownStatus = data->knownIdx.loadFromMemory(part->data[1]);
  if (!knownStatus.isOk()) {
    return Status::InvalidState()
           << "RnnScorer::load: known index: " << knownStatus.message();
  }
  Status unkStatus = data->unkIdxTrie.loadFromMemory(part->data[2]);
  if (!unkStatus.isOk()) {
    return Status::InvalidState()
           << "RnnScorer::load: unk index: " << unkStatus.message();
  }

  util::ArraySlice<float> rnnMatrix{
      reinterpret_cast<const float*>(part->data[3].data()), lsz * lsz};
  util::ArraySlice<float> maxentW{
      reinterpret_cast<const float*>(part->data[6].data()), msz};
  Status rnnStatus = data->rnn.init(data->rnnHeader, rnnMatrix, maxentW);
  if (!rnnStatus.isOk()) {
    return Status::InvalidState()
           << "RnnScorer::load: rnn init: " << rnnStatus.message();
  }

  data->embeddings = util::ArraySlice<float>{
      reinterpret_cast<const float*>(part->data[4].data()), vsz * lsz};
  data->nceEmbeddings = util::ArraySlice<float>{
      reinterpret_cast<const float*>(part->data[5].data()), vsz * lsz};

  // C-chain in stock order: init -> load-quirk -> CLI-equivalent override.
  if (data->config.rnnWeight.defined()) {
    data->rnn.setNceConstant(data->config.rnnWeight.value());
  }
  data->rnn.setNceConstant(cfg.nceBias);

  const i32 maxentCtx = static_cast<i32>(data->rnnHeader.maxentOrder) - 1;
  data->ctxLen = maxentCtx > 0 ? static_cast<size_t>(maxentCtx) : 1;

  const core::CoreHolder* core = env->coreHolder();
  if (core == nullptr) {
    return Status::InvalidState()
           << "RnnScorer::load: model was not loaded into the environment";
  }
  const core::dic::DictionaryField* posField =
      core->dic().fieldByName(StringPiece("pos"));
  if (posField == nullptr) {
    return Status::InvalidState()
           << "RnnScorer::load: dictionary has no pos field";
  }
  {
    core::dic::impl::StringStorageTraversal trav{posField->strings};
    StringPiece sp;
    while (trav.next(&sp)) {
      if (sp == StringPiece("未定義語")) {
        data->posUnknownPtr = trav.position();
        break;
      }
    }
  }
  if (data->posUnknownPtr < 0) {
    return Status::InvalidState()
           << "RnnScorer::load: pos field has no \"未定義語\" value";
  }

  data->modelInfo = std::move(mi);
  result->data_ = std::move(data);
  return Status::Ok();
}

Status RnnScorer::buildVocabMap(MorphemeDictionary* dic, RnnVocabStats* stats) {
  if (dic == nullptr) {
    return Status::InvalidParameter() << "buildVocabMap: null dictionary";
  }
  if (data_ == nullptr) {
    return Status::InvalidState() << "buildVocabMap: model not loaded";
  }

  std::vector<MorphIntMember> members;
  members.reserve(data_->fields.size());
  for (u32 field : data_->fields) {
    if (field >= kFieldMemberCount) {
      return Status::InvalidState()
             << "buildVocabMap: unsupported RNN field index " << field;
    }
    members.push_back(kFieldMembers[field]);
  }

  uint64_t hits = 0;
  uint64_t misses = 0;
  const size_t total = dic->size();
  for (size_t i = 0; i < total; ++i) {
    const Morpheme& m = dic->at(i);
    core::analysis::rnn::RnnReprBuilder builder;
    for (MorphIntMember member : members) {
      builder.addInt(m.*member);
    }
    auto traversal = data_->knownIdx.traversal();
    i32 id;
    if (traversal.step(builder.repr()) == core::dic::TraverseStatus::Ok) {
      id = traversal.value();
      ++hits;
    } else {
      id = data_->unkIdx;
      ++misses;
    }
    dic->setRnnId(i, static_cast<uint32_t>(id));
  }

  if (stats != nullptr) {
    stats->total = total;
    stats->knownHits = hits;
    stats->knownMisses = misses;
  }
  return Status::Ok();
}

float RnnScorer::RnnData::scoreKnown(const RnnState& from, i32 rightId,
                          size_t nceRow) const {
  const size_t lsz = static_cast<size_t>(rnnHeader.layerSize);
  std::vector<i32> ctxIds(ctxLen, from.lastId);
  std::vector<i32> rightIds{rightId};
  util::ConstSliceable<i32> ctxIdsSlice{
      util::ArraySlice<i32>{ctxIds.data(), ctxIds.size()}, ctxLen, 1};
  util::ArraySlice<i32> rightSlice{rightIds.data(), rightIds.size()};
  util::ConstSliceable<float> ctx{
      util::ArraySlice<float>{from.hidden.data(), from.hidden.size()}, lsz, 1};
  util::ConstSliceable<float> nce{
      util::ArraySlice<float>{nceEmbeddings, nceRow * lsz, lsz}, lsz, 1};
  float score = 0.0f;
  util::MutableArraySlice<float> scoreSlice{&score, 1};
  rnn::mikolov::ParallelStepData psd{ctxIdsSlice, rightSlice, ctx, nce,
                                     scoreSlice};
  rnn.applyParallel(&psd);
  return score;
}

RnnState RnnScorer::initialState() const {
  RnnState state;
  if (data_ == nullptr) {
    return state;
  }
  const size_t lsz = static_cast<size_t>(data_->rnnHeader.layerSize);
  std::vector<float> zeros(lsz, 0.0f);
  state.hidden.assign(lsz, 0.0f);

  util::ConstSliceable<float> zeroCtx{
      util::ArraySlice<float>{zeros.data(), zeros.size()}, lsz, 1};
  util::ConstSliceable<float> emb0{
      util::ArraySlice<float>{data_->embeddings, 0, lsz}, lsz, 1};
  util::Sliceable<float> out{
      util::MutableArraySlice<float>{state.hidden.data(), state.hidden.size()},
      lsz, 1};
  rnn::mikolov::ParallelContextData pcd{zeroCtx, emb0, out};
  data_->rnn.computeNewParCtx(&pcd);

  state.lastId = 0;
  return state;
}

RnnStepResult RnnScorer::step(const RnnState& from, const RnnStepInput& in) const {
  RnnStepResult result;
  if (data_ == nullptr) {
    return result;
  }
  const size_t lsz = static_cast<size_t>(data_->rnnHeader.layerSize);
  const i32 id = static_cast<i32>(in.rnnId);
  const size_t row = static_cast<size_t>(id < 0 ? 0 : id);
  float score = 0.0f;

  if (id == data_->unkIdx) {
    score = data_->cfg.unkConstantTerm +
            data_->cfg.unkLengthPenalty * static_cast<float>(in.numCodepoints);
  } else {
    score = data_->scoreKnown(from, id, row);
  }

  std::vector<float> next(lsz);
  util::ConstSliceable<float> ctx{
      util::ArraySlice<float>{from.hidden.data(), from.hidden.size()}, lsz, 1};
  util::ConstSliceable<float> emb{
      util::ArraySlice<float>{data_->embeddings, row * lsz, lsz}, lsz, 1};
  util::Sliceable<float> out{
      util::MutableArraySlice<float>{next.data(), next.size()}, lsz, 1};
  rnn::mikolov::ParallelContextData pcd{ctx, emb, out};
  data_->rnn.computeNewParCtx(&pcd);

  result.score = score;
  result.state.hidden = std::move(next);
  result.state.lastId = id;
  return result;
}

float RnnScorer::finish(const RnnState& from) const {
  if (data_ == nullptr) {
    return 0.0f;
  }
  // EOS: the known-id scoring path with rightId 0 and nce row 0; NO state
  // update (terminal).
  return data_->scoreKnown(from, 0, 0);
}

// Unit 12 (IMPLPLAN-12 §4.4): batched step. Fills the thread-local aligned
// workspace, runs ONE applyParallel over the known-id subset (unk items never
// enter the Eigen score rows) and ONE computeNewParCtx over ALL items, then
// assembles per-item results bitwise-identical to step().
std::vector<RnnStepResult> RnnScorer::stepBatch(
    const std::vector<const RnnState*>& states,
    const std::vector<RnnBatchItem>& items) const {
  if (data_ == nullptr || items.empty() || states.empty()) {
    return {};
  }
  for (const RnnBatchItem& item : items) {
    if (item.stateIdx >= states.size()) {
      return {};
    }
  }

  const size_t lsz = static_cast<size_t>(data_->rnnHeader.layerSize);
  const size_t n = items.size();
  const size_t ctxLen = data_->ctxLen;

  std::vector<i32> knownOf(n, -1);
  size_t knownCount = 0;
  for (size_t i = 0; i < n; ++i) {
    if (items[i].input.rnnId != static_cast<uint32_t>(data_->unkIdx)) {
      knownOf[i] = static_cast<i32>(knownCount++);
    }
  }

  BatchWorkspace& ws = g_batchWorkspace;
  ws.ensure(n, knownCount, lsz, ctxLen);

  size_t knownSlot = 0;
  for (size_t i = 0; i < n; ++i) {
    const RnnState& from = *states[items[i].stateIdx];
    const i32 id = static_cast<i32>(items[i].input.rnnId);
    const size_t row = static_cast<size_t>(id < 0 ? 0 : id);
    std::memcpy(ws.ctx + i * lsz, from.hidden.data(), lsz * sizeof(float));
    std::memcpy(ws.emb + i * lsz, data_->embeddings.data() + row * lsz,
                lsz * sizeof(float));
    if (knownOf[i] >= 0) {
      std::memcpy(ws.ctxKnown + knownSlot * lsz, from.hidden.data(),
                  lsz * sizeof(float));
      std::memcpy(ws.nce + knownSlot * lsz,
                  data_->nceEmbeddings.data() + row * lsz, lsz * sizeof(float));
      for (size_t j = 0; j < ctxLen; ++j) {
        ws.ctxIds[knownSlot * ctxLen + j] = from.lastId;
      }
      ws.rightIds[knownSlot] = id;
      ++knownSlot;
    }
  }

  if (knownCount > 0) {
    util::ConstSliceable<i32> ctxIds{
        util::ArraySlice<i32>{ws.ctxIds, knownCount * ctxLen}, ctxLen,
        knownCount};
    util::ArraySlice<i32> rightIds{ws.rightIds, knownCount};
    util::ConstSliceable<float> knownCtx{
        util::ArraySlice<float>{ws.ctxKnown, knownCount * lsz}, lsz,
        knownCount};
    util::ConstSliceable<float> nce{
        util::ArraySlice<float>{ws.nce, knownCount * lsz}, lsz, knownCount};
    util::MutableArraySlice<float> scoreSlice{ws.scores, knownCount};
    rnn::mikolov::ParallelStepData psd{ctxIds, rightIds, knownCtx, nce,
                                       scoreSlice};
    data_->rnn.applyParallel(&psd);
  }

  util::ConstSliceable<float> ctx{
      util::ArraySlice<float>{ws.ctx, n * lsz}, lsz, n};
  util::ConstSliceable<float> emb{
      util::ArraySlice<float>{ws.emb, n * lsz}, lsz, n};
  util::Sliceable<float> newCtx{
      util::MutableArraySlice<float>{ws.newCtx, n * lsz}, lsz, n};
  rnn::mikolov::ParallelContextData pcd{ctx, emb, newCtx};
  data_->rnn.computeNewParCtx(&pcd);

  std::vector<RnnStepResult> results(n);
  for (size_t i = 0; i < n; ++i) {
    if (knownOf[i] >= 0) {
      results[i].score = ws.scores[knownOf[i]];
    } else {
      results[i].score =
          data_->cfg.unkConstantTerm +
          data_->cfg.unkLengthPenalty *
              static_cast<float>(items[i].input.numCodepoints);
    }
    results[i].state.hidden.assign(ws.newCtx + i * lsz,
                                   ws.newCtx + i * lsz + lsz);
    results[i].state.lastId = static_cast<int32_t>(items[i].input.rnnId);
    results[i].local_score = 0.0f;
  }
  return results;
}

int32_t RnnScorer::resolveUnknownId(StringPiece surface) const {
  if (data_ == nullptr) {
    return -1;
  }
  core::analysis::rnn::RnnReprBuilder builder;
  for (size_t i = 0; i < data_->fields.size(); ++i) {
    const bool isBaseform =
        i < data_->rnnFieldNames.size() && data_->rnnFieldNames[i] == "baseform";
    if (isBaseform) {
      builder.addString(surface);
    } else {
      builder.addInt(data_->posUnknownPtr);
    }
  }
  auto traversal = data_->unkIdxTrie.traversal();
  if (traversal.step(builder.repr()) == core::dic::TraverseStatus::Ok) {
    return traversal.value();
  }
  return data_->unkIdx;
}

int32_t RnnScorer::layerSize() const {
  return data_ == nullptr ? 0 : static_cast<int32_t>(data_->rnnHeader.layerSize);
}
int32_t RnnScorer::vocabSize() const {
  return data_ == nullptr ? 0 : static_cast<int32_t>(data_->rnnHeader.vocabSize);
}
int32_t RnnScorer::maxentOrder() const {
  return data_ == nullptr
             ? 0
             : static_cast<int32_t>(data_->rnn.modelHeader().maxentOrder);
}
int32_t RnnScorer::unkId() const { return data_ == nullptr ? 0 : data_->unkIdx; }
float RnnScorer::nceConstant() const {
  return data_ == nullptr ? 0.0f : data_->rnn.nceConstant();
}
float RnnScorer::nceBias() const {
  return data_ == nullptr ? 0.0f : data_->cfg.nceBias;
}
float RnnScorer::unkConstantTerm() const {
  return data_ == nullptr ? 0.0f : data_->cfg.unkConstantTerm;
}
float RnnScorer::unkLengthPenalty() const {
  return data_ == nullptr ? 0.0f : data_->cfg.unkLengthPenalty;
}

const std::string& RnnScorer::eosSymbol() const {
  static const std::string kEmpty;
  return data_ == nullptr ? kEmpty : data_->eosSymbol;
}

const std::string& RnnScorer::unkSymbol() const {
  static const std::string kEmpty;
  return data_ == nullptr ? kEmpty : data_->unkSymbol;
}

const std::vector<std::string>& RnnScorer::rnnFieldNames() const {
  static const std::vector<std::string> kEmpty;
  return data_ == nullptr ? kEmpty : data_->rnnFieldNames;
}

}  // namespace eternitype
