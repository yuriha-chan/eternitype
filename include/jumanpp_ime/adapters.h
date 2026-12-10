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

// Unit 10 (Phase 3): production adapters over the live components —
// IMPLPLAN-10 §3. Design refs: §9 (scorer shape), §10 (decoder seams),
// §11 (rnnId==unkId exception path only), §13 (Phase-4 engine feed).
#pragma once

#include <string_view>

#include "jumanpp_ime/decoder.h"
#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/rnn_scorer.h"
#include "jumanpp_ime/unknown.h"

namespace jumanpp {
namespace ime {

// Production DecoderScorer: delegates to RnnScorer with per-record
// RnnStepInput. numCodepoints = normalized reading length == the input
// span the morpheme consumes in exact-reading mode (stock uses the
// node's input span for the unk-exception length; core_types.h:86).
// Preconditions (caller contract, IMPLPLAN-10 §2.5): rnn and dic loaded
// from the SAME env; buildVocabMap already ran on dic.
//
// Unit 11 (§11, IMPLPLAN-11 §3): synthetic ids >= dic.size() score through
// the stock unknown handling (resolveUnknownId + exception) and carry the
// unknown penalty as S_local (local_score = -unknownPenalty per §2.2).
// `unknowns` = the per-input fragment table; nullptr = dictionary-only.
class ProductionScorer final : public DecoderScorer {
 public:
  ProductionScorer(const RnnScorer& rnn, const MorphemeDictionary& dic,
                    const UnknownMorphemeGenerator* unknowns = nullptr,
                    float unknownPenalty = 3.0f);

  RnnState initialState() const override;
  RnnStepResult step(const RnnState& from, MorphemeId morpheme) const override;
  float finish(const RnnState& from) const override;

  // Unit 12 (§9 batching, IMPLPLAN-12 §4.5): delegates to
  // RnnScorer::stepBatch with the same input prep as step(); synthetic
  // ids carry -unknownPenalty in local_score afterwards.
  std::vector<RnnStepResult> stepBatch(
      const std::vector<const RnnState*>& states,
      const std::vector<BatchRequest>& requests) const override;

  // Constructor echo (IMPLPLAN-11 §6 U-C10 default-value contract).
  float unknownPenalty() const;

 private:
  const RnnScorer* rnn_;
  const MorphemeDictionary* dic_;
  const UnknownMorphemeGenerator* unknowns_;
  float unknownPenalty_;

  // Unit 12 refactor: the shared synthetic/dictionary input prep for
  // step() and stepBatch() (load-bearing: numCodepoints = normalized
  // reading length == the consumed input span, IMPLPLAN-10 §2.5).
  RnnStepInput prepInput(MorphemeId morpheme) const;
};

// Production SurfaceLookup: zero-copy views into the model's mmap'd
// string storage. Valid while the JumanppEnv stays alive.
// Unit 11: synthetic ids >= dic.size() view the generator's fragments.
class DictionarySurfaces final : public SurfaceLookup {
 public:
  explicit DictionarySurfaces(
      const MorphemeDictionary& dic,
      const UnknownMorphemeGenerator* unknowns = nullptr);

  std::string_view surface(MorphemeId id) const override;

 private:
  const MorphemeDictionary* dic_;
  const UnknownMorphemeGenerator* unknowns_;
};

}  // namespace ime
}  // namespace jumanpp
