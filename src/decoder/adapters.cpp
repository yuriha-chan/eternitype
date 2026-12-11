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

// Unit 10 (Phase 3): production adapters over the live components.
// IMPLPLAN-10 §4 algorithm: thin delegation, no caching, no logging.
// GREEN-verified 12/12 (tests/adapters_test.cpp, C1–C12).
// Unit 11 (§11): synthetic-id branches score unknown fragments through
// RnnScorer's unknown path and carry
// -unknownPenalty * kOneMoraUnknownFactor in local_score
// (design §3: 未知語処理 is the S_local term; Transition.penalty stays
// reserved for §16 constraints).
#include "eternitype/adapters.h"

#include <cstdint>
#include <string>

#include "core/dic/dictionary.h"
#include "core/env.h"
#include "eternitype/normalize.h"

using jumanpp::Status;
using jumanpp::StringPiece;
namespace core = jumanpp::core;

namespace eternitype {

ProductionScorer::ProductionScorer(const RnnScorer& rnn,
                                    const MorphemeDictionary& dic,
                                    const UnknownMorphemeGenerator* unknowns,
                                    float unknownPenalty, StemRule stemRule)
    : rnn_(&rnn),
      dic_(&dic),
      unknowns_(unknowns),
      unknownPenalty_(unknownPenalty),
      stemRule_(stemRule) {}

float ProductionScorer::stemPenalty() const { return stemRule_.penalty; }

Status resolveStemRule(const core::JumanppEnv& env,
                       const MorphemeDictionary& dic, float penalty,
                       StemRule* out) {
  if (out == nullptr) {
    return Status::InvalidParameter() << "resolveStemRule: null out";
  }
  const core::CoreHolder* coreHolder = env.coreHolder();
  if (coreHolder == nullptr) {
    return Status::InvalidState()
           << "resolveStemRule: model was not loaded";
  }
  const core::dic::DictionaryHolder& holder = coreHolder->dic();
  const core::dic::DictionaryField* posField =
      holder.fieldByName(StringPiece("pos"));
  const core::dic::DictionaryField* conjFormField =
      holder.fieldByName(StringPiece("conjform"));
  if (posField == nullptr || conjFormField == nullptr) {
    return Status::InvalidState()
           << "resolveStemRule: required dictionary field was absent";
  }

  // One dictionary pass (IMPLPLAN-16 §2.3, lead-simplified from the
  // StringStorageTraversal draft: identical contract, the raw pointer of
  // a matching record is not needed because the resolved ids come from
  // the record itself). First record whose pos string is 動詞 fixes the
  // resolved pos id; first whose conjform string is 語幹 fixes the
  // resolved conjForm id. Missing signature -> loud failure (D-f).
  const std::string verb = "動詞";
  const std::string stem = "語幹";
  bool posFound = false;
  bool conjFormFound = false;
  uint32_t posId = 0;
  uint32_t conjFormId = 0;
  for (size_t i = 0; i < dic.size(); ++i) {
    const Morpheme& m = dic.at(i);
    if (!posFound) {
      StringPiece s;
      if (m.posPtr >= 0 && posField->strings.readAt(m.posPtr, &s) &&
          verb == std::string(s.begin(), s.end())) {
        posId = m.pos;
        posFound = true;
      }
    }
    if (!conjFormFound) {
      StringPiece s;
      if (m.conjFormPtr >= 0 &&
          conjFormField->strings.readAt(m.conjFormPtr, &s) &&
          stem == std::string(s.begin(), s.end())) {
        conjFormId = m.conjForm;
        conjFormFound = true;
      }
    }
    if (posFound && conjFormFound) break;
  }
  if (!posFound || !conjFormFound) {
    return Status::InvalidState()
           << "resolveStemRule: 動詞/語幹 signature was absent from the "
              "dictionary";
  }
  *out = StemRule{penalty, posId, conjFormId};
  return Status::Ok();
}

RnnState ProductionScorer::initialState() const {
  return rnn_->initialState();
}

// Unit 12 refactor: the one synthetic/dictionary input prep shared by
// step() and stepBatch() — kept as a single definition so the two paths
// cannot drift (the numCodepoints derivation is the Unit-10 pin).
RnnStepInput ProductionScorer::prepInput(MorphemeId morpheme) const {
  // Synthetic ids (>= dic.size()) are §11 fallback fragments: resolve the
  // fragment through the RNN unknown path.
  if (morpheme >= dic_->size()) {
    const size_t idx = morpheme - dic_->size();
    const StringPiece fragment = unknowns_->fragment(idx);
    RnnStepInput in;
    in.rnnId = static_cast<uint32_t>(rnn_->resolveUnknownId(fragment));
    in.numCodepoints = unknowns_->fragmentCodepoints(idx);
    return in;
  }
  const Morpheme& m = dic_->at(morpheme);
  const StringPiece reading = dic_->reading(morpheme);
  RnnStepInput in;
  in.rnnId = m.rnnId;
  in.numCodepoints = static_cast<uint32_t>(
      normalize(std::string_view(reading.data(), reading.size())).size());
  return in;
}

float ProductionScorer::localScoreFor(MorphemeId morpheme) const {
  if (morpheme >= dic_->size()) {
    return -unknownPenalty_ * kOneMoraUnknownFactor;
  }
  if (stemRule_.penalty != 0.0f && stemRule_.posId != 0 &&
      stemRule_.conjFormId != 0) {
    const Morpheme& m = dic_->at(morpheme);
    if (m.pos == stemRule_.posId && m.conjForm == stemRule_.conjFormId) {
      return -stemRule_.penalty;
    }
  }
  return 0.0f;
}

RnnStepResult ProductionScorer::step(const RnnState& from,
                                     MorphemeId morpheme) const {
  RnnStepResult result = rnn_->step(from, prepInput(morpheme));
  // S_local per §3 (unknown = 未知語処理; Unit 16 Stage B adds the verb
  // stem penalty on the dictionary path).
  result.local_score = localScoreFor(morpheme);
  return result;
}

float ProductionScorer::finish(const RnnState& from) const {
  return rnn_->finish(from);
}

// Unit 12 (IMPLPLAN-12 §4.5): batched step. Maps requests to RnnBatchItems
// via the shared prepInput(), delegates to rnn_->stepBatch in one call,
// then applies the shared S_local rule (localScoreFor) per request.
std::vector<RnnStepResult> ProductionScorer::stepBatch(
    const std::vector<const RnnState*>& states,
    const std::vector<BatchRequest>& requests) const {
  std::vector<RnnBatchItem> items;
  items.reserve(requests.size());
  for (const BatchRequest& request : requests) {
    items.push_back({request.stateIdx, prepInput(request.morpheme)});
  }
  std::vector<RnnStepResult> results = rnn_->stepBatch(states, items);
  for (size_t i = 0; i < results.size(); ++i) {
    results[i].local_score = localScoreFor(requests[i].morpheme);
  }
  return results;
}

float ProductionScorer::unknownPenalty() const { return unknownPenalty_; }

DictionarySurfaces::DictionarySurfaces(const MorphemeDictionary& dic,
                                       const UnknownMorphemeGenerator* unknowns)
    : dic_(&dic), unknowns_(unknowns) {}

std::string_view DictionarySurfaces::surface(MorphemeId id) const {
  // Synthetic ids (>= dic.size()) resolve to their input fragment.
  if (id >= dic_->size()) {
    const StringPiece sp = unknowns_->fragment(id - dic_->size());
    return std::string_view(sp.data(), sp.size());
  }
  const StringPiece sp = dic_->surface(id);
  return std::string_view(sp.data(), sp.size());
}

DictionaryCells::DictionaryCells(const MorphemeDictionary& dic) : dic_(&dic) {}

MorphemeCell DictionaryCells::cell(MorphemeId id) const {
  if (id >= dic_->size()) {
    return MorphemeCell{};
  }
  const Morpheme& morpheme = dic_->at(id);
  return MorphemeCell{morpheme.pos, morpheme.conjType, morpheme.conjForm};
}

}  // namespace eternitype
