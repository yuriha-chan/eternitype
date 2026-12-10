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
// RnnScorer's unknown path and carry -unknownPenalty in local_score
// (design §3: 未知語処理 is the S_local term; Transition.penalty stays
// reserved for §16 constraints).
#include "jumanpp_ime/adapters.h"

#include <cstdint>

#include "jumanpp_ime/normalize.h"

namespace jumanpp {
namespace ime {

ProductionScorer::ProductionScorer(const RnnScorer& rnn,
                                    const MorphemeDictionary& dic,
                                    const UnknownMorphemeGenerator* unknowns,
                                    float unknownPenalty)
    : rnn_(&rnn),
      dic_(&dic),
      unknowns_(unknowns),
      unknownPenalty_(unknownPenalty) {}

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

RnnStepResult ProductionScorer::step(const RnnState& from,
                                     MorphemeId morpheme) const {
  RnnStepResult result = rnn_->step(from, prepInput(morpheme));
  // §11: synthetic fragments carry the unknown penalty as S_local
  // (design §3: 未知語処理 is the S_local term; dictionary path keeps
  // the RnnScorer default 0.0f).
  if (morpheme >= dic_->size()) {
    result.local_score = -unknownPenalty_;
  }
  return result;
}

float ProductionScorer::finish(const RnnState& from) const {
  return rnn_->finish(from);
}

// Unit 12 (IMPLPLAN-12 §4.5): batched step. Maps requests to RnnBatchItems
// via the shared prepInput(), delegates to rnn_->stepBatch in one call,
// then post-passes local_score (-unknownPenalty_ per synthetic id, 0.0f for
// dictionary ids).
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
    results[i].local_score =
        requests[i].morpheme >= dic_->size() ? -unknownPenalty_ : 0.0f;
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

}  // namespace ime
}  // namespace jumanpp
