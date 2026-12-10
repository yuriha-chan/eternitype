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

// Unit 15 (Phase 5): LinearScorer — GREEN implementation.
// Binding plan: docs/phase5/IMPLPLAN-15-linear-scorer.md (§4 = algorithm,
// §5 = provenance). Per-connection perceptron scores of a FIXED morpheme
// sequence, computed against the live model without a lattice and without
// re-feeding the surface to the stock analyzer.
#include "eternitype/linear_scorer.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

#include "core/analysis/analysis_input.h"
#include "core/analysis/extra_nodes.h"
#include "core/analysis/score_api.h"
#include "core/core.h"
#include "core/core_types.h"
#include "core/dic/dictionary.h"
#include "core/env.h"
#include "core/features_api.h"
#include "core/impl/feature_impl_types.h"
#include "jumandic/shared/jumandic_env.h"
#include "util/array_slice.h"
#include "util/memory.hpp"
#include "util/sliceable_array.h"
#include "util/stl_util.h"
#include "util/string_piece.h"
#include "util/types.hpp"

using jumanpp::Status;
using jumanpp::i32;
using jumanpp::u32;
using jumanpp::u64;
namespace core = jumanpp::core;
namespace jana = jumanpp::core::analysis;
namespace jfeat = jumanpp::core::features;
namespace util = jumanpp::util;

namespace eternitype {

struct LinearScorer::Impl {
  jumanpp::core::JumanppEnv* env_ = nullptr;
  const core::CoreHolder* core_ = nullptr;
  const jana::FeatureScorer* scorerBase_ = nullptr;
  const jfeat::GeneratedPatternFeatureApply* pat_ = nullptr;
  const jfeat::PartialNgramFeatureApply* ngram_ = nullptr;
  const core::dic::FieldsHolder* fields_ = nullptr;
  core::dic::DictionaryEntries entries_{nullptr};
  const MorphemeDictionary* dic_ = nullptr;
  u32 numPatterns_ = 0;
  u32 numFeatures_ = 0;
  u64 bosRow_ = 0;
  // mgr_ owns the pages; pool_ is the allocation cursor over them and must
  // outlive fbuf_/emptyCtx_ (both hold slices/pointers into those pages).
  std::unique_ptr<jumanpp::util::memory::Manager> mgr_;
  std::unique_ptr<jumanpp::util::memory::PoolAlloc> pool_;
  jfeat::FeatureBuffer fbuf_{};
  std::unique_ptr<jana::ExtraNodesContext> emptyCtx_;
  bool loaded_ = false;
};

// Both ctor and dtor are defined out-of-line (D1 fix, RED report): an
// inline `= default` ctor cannot instantiate with an incomplete Impl
// (the unwind path needs unique_ptr<Impl>'s destructor), the RnnScorer
// pattern (rnn_scorer.h:133 / rnn_scorer.cpp:204).
LinearScorer::LinearScorer() = default;
LinearScorer::~LinearScorer() = default;

Status LinearScorer::load(jumanpp::core::JumanppEnv* env,
                          const MorphemeDictionary* dic,
                          LinearScorer* result) {
  if (env == nullptr || dic == nullptr || result == nullptr) {
    return Status::InvalidParameter() << "LinearScorer::load: null argument";
  }
  const core::CoreHolder* holder = env->coreHolder();
  if (holder == nullptr) {
    return Status::InvalidState()
           << "LinearScorer::load: model was not loaded into the environment";
  }

  if (holder->features().patternStatic == nullptr) {
    JPP_RETURN_IF_ERROR(
        env->initFeatures(jumanpp::jumandic::jumandicStaticFeatures()));
  }

  auto impl = std::make_unique<Impl>();
  impl->env_ = env;
  impl->core_ = holder;
  impl->scorerBase_ = env->featureScorer();
  impl->pat_ = holder->features().patternStatic.get();
  impl->ngram_ = holder->features().ngramPartial;
  impl->fields_ = &holder->dic().fields();
  impl->entries_ = holder->dic().entries();
  impl->dic_ = dic;

  const auto& fspec = holder->spec().features;
  impl->numPatterns_ =
      static_cast<u32>(fspec.pattern.size() - (size_t)fspec.numUniOnlyPats);
  impl->numFeatures_ = static_cast<u32>(impl->entries_.numFeatures());
  impl->bosRow_ =
      static_cast<u64>(static_cast<u32>(core::EntryPtr::BOS().rawValue()));

  impl->mgr_ = std::make_unique<jumanpp::util::memory::Manager>(size_t{1} << 22);
  impl->pool_ = impl->mgr_->core();
  auto* pool = impl->pool_.get();
  const u32 cap = static_cast<u32>(kMaxMorphemes + 1);
  jfeat::AnalysisRunStats stats{cap, cap};
  impl->ngram_->allocateBuffers(&impl->fbuf_, stats, pool);
  impl->emptyCtx_ = std::make_unique<jana::ExtraNodesContext>(
      pool, static_cast<i32>(impl->numFeatures_),
      static_cast<i32>(fspec.numPlaceholders));

  impl->loaded_ = true;
  result->impl_ = std::move(impl);
  return Status::Ok();
}

bool LinearScorer::scoreSequence(jumanpp::StringPiece surface,
                                 const std::vector<MorphemeId>& morphemes,
                                 LinearScores* out) const {
  if (impl_ == nullptr || !impl_->loaded_ || out == nullptr) {
    return false;
  }
  const size_t k = morphemes.size();
  if (k > kMaxMorphemes) {
    return false;
  }
  for (MorphemeId id : morphemes) {
    if (static_cast<size_t>(id) >= impl_->dic_->size()) {
      return false;
    }
  }

  jana::AnalysisInput input{surface.size() + 1};
  if (!input.reset(surface).isOk()) {
    return false;
  }
  const auto& cps = input.codepoints();
  const size_t cpCount = cps.size();

  const size_t N = k + 1;
  std::vector<core::NodeInfo> nodeInfos;
  nodeInfos.reserve(N);
  u32 cpPos = 0;
  size_t bytePos = 0;
  for (size_t j = 0; j < k; ++j) {
    const u32 start = cpPos;
    const size_t byteEnd =
        bytePos + static_cast<size_t>(impl_->dic_->surface(morphemes[j]).size());
    while (bytePos < byteEnd) {
      if (cpPos >= cpCount) {
        return false;
      }
      bytePos += cps[cpPos].bytes.size();
      ++cpPos;
    }
    nodeInfos.push_back(core::NodeInfo{
        core::EntryPtr{impl_->dic_->at(morphemes[j]).entryPtrRaw},
        static_cast<jumanpp::u16>(start),
        static_cast<jumanpp::u16>(cpPos)});
  }
  if (cpPos != cpCount) {
    return false;
  }
  const auto endPos = static_cast<jumanpp::u16>(cpCount);
  nodeInfos.push_back(core::NodeInfo{core::EntryPtr::EOS(), endPos, endPos});

  const size_t numFeatures = impl_->numFeatures_;
  const size_t numPatterns = impl_->numPatterns_;
  std::vector<i32> entryStore(N * numFeatures);
  util::Sliceable<i32> entryRows{
      util::MutableArraySlice<i32>{entryStore.data(), entryStore.size()},
      numFeatures, N};
  std::vector<u64> patStore(N * numPatterns);
  util::Sliceable<u64> patternMatrix{
      util::MutableArraySlice<u64>{patStore.data(), patStore.size()},
      numPatterns, N};
  std::vector<float> t0(N, 0.0f);

  jfeat::FeatureBuffer fb = impl_->fbuf_;
  util::fill(fb.valueBuffer1, 0u);

  jfeat::impl::PrimitiveFeatureContext pfc{
      impl_->emptyCtx_.get(), *impl_->fields_, impl_->entries_, cps};
  jana::FeatureScorer* scorerMut =
      const_cast<jana::FeatureScorer*>(impl_->scorerBase_);

  fb.currentElems = static_cast<u32>(N);
  impl_->pat_->patternsAndUnigramsApply(
      &pfc, util::ArraySlice<core::NodeInfo>{nodeInfos}, entryRows, &fb,
      patternMatrix, scorerMut,
      util::MutableArraySlice<float>{t0.data(), t0.size()});

  const auto t1Orig = fb.t1Buffer;
  const auto t21Orig = fb.t2Buffer1;
  const auto t22Orig = fb.t2Buffer2;
  const u32 numBigrams = impl_->ngram_->numBigrams();
  const u32 numTrigrams = impl_->ngram_->numTrigrams();
  const u64 bosRow = impl_->bosRow_;

  std::vector<float> steps(N, 0.0f);
  std::vector<float> res(1, 0.0f);
  std::vector<u64> p1row(numPatterns, bosRow);
  std::vector<u64> p2row(numPatterns, bosRow);
  for (size_t i = 0; i < N; ++i) {
    std::fill(p1row.begin(), p1row.end(), bosRow);
    std::fill(p2row.begin(), p2row.end(), bosRow);
    if (i >= 1) {
      std::memcpy(p1row.data(), &patStore[(i - 1) * numPatterns],
                  numPatterns * sizeof(u64));
    }
    if (i >= 2) {
      std::memcpy(p2row.data(), &patStore[(i - 2) * numPatterns],
                  numPatterns * sizeof(u64));
    }

    fb.currentElems = 1;
    fb.t1Buffer = util::MutableArraySlice<u64>{
        t1Orig, static_cast<size_t>(i * numBigrams),
        static_cast<size_t>(numBigrams * (N - i))};
    fb.t2Buffer1 = util::MutableArraySlice<u64>{
        t21Orig, static_cast<size_t>(i * numTrigrams),
        static_cast<size_t>(numTrigrams * (N - i))};
    fb.t2Buffer2 = util::MutableArraySlice<u64>{
        t22Orig, static_cast<size_t>(i * numTrigrams),
        static_cast<size_t>(numTrigrams * (N - i))};

    res[0] = t0[i];
    impl_->ngram_->applyBiStep2(
        &fb, util::ArraySlice<u64>{p1row}, scorerMut,
        util::MutableArraySlice<float>{res.data(), res.size()});
    impl_->ngram_->applyTriStep2(&fb, util::ArraySlice<u64>{p1row});
    impl_->ngram_->applyTriStep3(
        &fb, util::ArraySlice<u64>{p2row}, scorerMut,
        util::MutableArraySlice<float>{res.data(), res.size()});
    steps[i] = res[0];
  }

  float total = 0.0f;
  for (float step : steps) {
    total += step;
  }

  out->steps = std::move(steps);
  out->total = total;
  return true;
}

}  // namespace eternitype
