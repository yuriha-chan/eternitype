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

#include "eternitype/decoder.h"
#include "eternitype/morphemes.h"
#include "eternitype/rnn_scorer.h"
#include "eternitype/unknown.h"

namespace eternitype {

// Unit 18 (IMPLPLAN-18 §2.1): every synthetic id emitted by
// UnknownMorphemeGenerator is a 1-cp (1-mora) fragment today; that
// "fill the gap" class (user m1591) gets a doubled S_local. Scoring
// constant, NOT a config knob.
inline constexpr float kOneMoraUnknownFactor = 2.0f;

// Unit 16 Stage B (IMPLPLAN-16 §2.2): the 和語動詞 stem signature and its
// S_local penalty. Matches dictionary records by RESOLVED ids (pos == 動詞's
// external id, conjForm == 語幹's external id; resolved programmatically at
// load, never hardcoded). `penalty == 0` disables the feature; the default
// ctor therefore keeps existing 4-arg constructions byte-identical.
struct StemRule {
  float penalty = 0.0f;
  uint32_t posId = 0;      // resolved external pos id of 動詞
  uint32_t conjFormId = 0; // resolved external conjForm id of 語幹
};

// Resolves the stem signature from the live model (D-f: loud failure).
// One dictionary pass: the first record whose pos-field string is 動詞
// yields the resolved pos id; the first whose conjform-field string is
// 語幹 yields the resolved conjForm id. Errors (null out, unloaded env,
// absent field, absent signature string) are InvalidParameter/InvalidState.
// `env` must have successfully loadModel()'d; `dic` must be loaded from
// the SAME env.
jumanpp::Status resolveStemRule(const jumanpp::core::JumanppEnv& env,
                                const MorphemeDictionary& dic, float penalty,
                                StemRule* out);

// Production DecoderScorer: delegates to RnnScorer with per-record
// RnnStepInput. numCodepoints = normalized reading length == the input
// span the morpheme consumes in exact-reading mode (stock uses the
// node's input span for the unk-exception length; core_types.h:86).
// Preconditions (caller contract, IMPLPLAN-10 §2.5): rnn and dic loaded
// from the SAME env; buildVocabMap already ran on dic.
//
// Unit 11 (§11, IMPLPLAN-11 §3): synthetic ids >= dic.size() score through
// the stock unknown handling (resolveUnknownId + exception) and carry the
// unknown penalty as S_local (local_score = -unknownPenalty ×
// kOneMoraUnknownFactor per IMPLPLAN-18 §2.2).
// `unknowns` = the per-input fragment table; nullptr = dictionary-only.
class ProductionScorer final : public DecoderScorer {
 public:
  ProductionScorer(const RnnScorer& rnn, const MorphemeDictionary& dic,
                    const UnknownMorphemeGenerator* unknowns = nullptr,
                    float unknownPenalty = 3.0f,
                    StemRule stemRule = {});

  RnnState initialState() const override;
  RnnStepResult step(const RnnState& from, MorphemeId morpheme) const override;
  float finish(const RnnState& from) const override;

  // Unit 12 (§9 batching, IMPLPLAN-12 §4.5): delegates to
  // RnnScorer::stepBatch with the same input prep as step(); synthetic
  // ids carry -unknownPenalty × kOneMoraUnknownFactor in local_score
  // afterwards (IMPLPLAN-18 §2.1).
  std::vector<RnnStepResult> stepBatch(
      const std::vector<const RnnState*>& states,
      const std::vector<BatchRequest>& requests) const override;

  // Constructor echo (IMPLPLAN-11 §6 U-C10 default-value contract).
  float unknownPenalty() const;

  // Constructor echo (Unit 16 Stage B): the configured stem penalty
  // (0.0f = feature disabled).
  float stemPenalty() const;

 private:
  const RnnScorer* rnn_;
  const MorphemeDictionary* dic_;
  const UnknownMorphemeGenerator* unknowns_;
  float unknownPenalty_;
  StemRule stemRule_;

  // Unit 12 refactor: the shared synthetic/dictionary input prep for
  // step() and stepBatch() (load-bearing: numCodepoints = normalized
  // reading length == the consumed input span, IMPLPLAN-10 §2.5).
  RnnStepInput prepInput(MorphemeId morpheme) const;

  // Unit 16 Stage B + Unit 18: S_local for any id — synthetic ids
  // (> dictionary size) get -unknownPenalty × kOneMoraUnknownFactor;
  // dictionary ids matching the stem signature
  // (pos == posId && conjForm == conjFormId) get -stemPenalty; else 0.0f.
  float localScoreFor(MorphemeId morpheme) const;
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

// Unit 21 (IMPLPLAN-21 §2.3): production MorphemeCellLookup — copies
// pos/conjType/conjForm from the dictionary record. Synthetic ids
// (>= dic.size()) return MorphemeCell{}.
class DictionaryCells final : public MorphemeCellLookup {
 public:
  explicit DictionaryCells(const MorphemeDictionary& dic);

  MorphemeCell cell(MorphemeId id) const override;

 private:
  const MorphemeDictionary* dic_;
};

}  // namespace eternitype
