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

// Unit 9 (Phase 3): constrained beam decoder over input positions
// (design §10). IMPLPLAN-9 §3.
// Design refs: §10.1 Hypothesis/backpointers, §10.2 per-position beam,
// §10.3 width/nbest/dedup/widen, §13 ConversionOptions/Candidate,
// §17.3 reference-decoder compatibility (test-side).
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "eternitype/constraint.h"
#include "eternitype/form_legality.h"  // MorphemeCell (Unit 21)
#include "eternitype/rnn_scorer.h"     // RnnState, RnnStepResult

namespace eternitype {

// The shipped model's own RNN weight (jumandic.conf.in --feature-weight-rnn),
// adopted as the engine default per the §18 measurement (IMPLPLAN-20 §1).
inline constexpr float kStockRnnWeight = 0.0176f;

// §13 conversion options. beam_width >= 1, nbest >= 0 are preconditions.
struct ConversionOptions {
  size_t beam_width = 64;
  size_t nbest = 10;
  float rnn_weight = kStockRnnWeight;  // alpha (IMPLPLAN-20: measured best)
  float linear_weight = 1.0f;          // beta  (IMPLPLAN-20: measured best)
  float local_weight = 1.0f;   // gamma (S_local: unknown/stem penalties)
};

// Unit 20 (IMPLPLAN-20 §2): per-position diversity caps. At most this many
// surviving hypotheses may share one exact surface prefix, and at most this
// many may share one reading segmentation (cumulative boundary sequence).
// The caps are policy, not identity: completion still dedupes real surfaces.
inline constexpr size_t kSurfaceDiversityCap = 2;
inline constexpr size_t kSegmentationDiversityCap = 8;

// §13 one conversion result.
struct Candidate {
  std::string surface;                // concatenated morpheme surfaces
  std::vector<MorphemeId> morphemes;  // backpointer-reconstructed ids
  float score = 0.0f;                 // final ranked total (excludes EOS; conversion segments are not sentence-split)
  float rnn_score = 0.0f;             // sum of per-morpheme RNN scores
  float linear_score = 0.0f;          // 0.0 until Phase 5
  float local_score = 0.0f;           // 0.0 until §11 wiring
};

// Unit 12 (§9 batching): one per-position scoring request — score and
// advance from states[request.stateIdx] consuming `request.morpheme`.
struct BatchRequest {
  uint32_t stateIdx = 0;
  MorphemeId morpheme = 0;
};

// The decoder's view of a morpheme-sequence scorer (§9 RnnScorer shape).
// Production adapter wraps RnnScorer + MorphemeDictionary (Unit 10);
// tests provide artificial LMs per §17.3. step() must be non-destructive
// (§9) — the decoder branches repeatedly from the same state.
class DecoderScorer {
 public:
  virtual ~DecoderScorer() = default;
  virtual RnnState initialState() const = 0;
  virtual RnnStepResult step(
      const RnnState& from, MorphemeId morpheme) const = 0;
  virtual float finish(const RnnState& from) const = 0;

  // Unit 12 (§9 batching): one per-position scoring batch. requests[i] =
  // (survivor state index, morpheme). Default implementation loops step()
  // — artificial components (§17.3) keep working unchanged; the production
  // adapter overrides with RnnScorer::stepBatch delegation.
  virtual std::vector<RnnStepResult> stepBatch(
      const std::vector<const RnnState*>& states,
      const std::vector<BatchRequest>& requests) const;
};

// The decoder's view of per-morpheme surface lookup (dedup key +
// Candidate.surface materialization). Production adapter wraps
// MorphemeDictionary (Unit 10).
class SurfaceLookup {
 public:
  virtual ~SurfaceLookup() = default;
  virtual std::string_view surface(MorphemeId id) const = 0;
};

// Supplies the (pos, conjType, conjForm) triple for a morpheme id.
// Synthetic ids have no dictionary cell; implementations return
// MorphemeCell{} (all zero).
class MorphemeCellLookup {
 public:
  virtual ~MorphemeCellLookup() = default;
  virtual MorphemeCell cell(MorphemeId id) const = 0;
};

// §10.2 constrained beam decoder over INPUT POSITIONS. Scoped to the
// exact-reading constraint family (§8): constraint state values are input
// consumption positions in [0, inputLength()]. §16 constraints extend
// this decoder in later units.
class BeamDecoder {
 public:
  // The scorer and surfaces references must outlive the decoder and every
  // decode() call. `formLegality` and `cells` are optional and must be both
  // null or both non-null. When either is null, the decoder's local term is
  // byte-identical to the pre-form-legality behavior. When both are non-null,
  // they must also outlive the decoder and every decode() call.
  BeamDecoder(const DecoderScorer& scorer, const SurfaceLookup& surfaces,
              const FormLegality* formLegality = nullptr,
              const MorphemeCellLookup* cells = nullptr);

  // §10.2/§10.3. Approximate n-best — no exactness guarantee.
  // Empty input -> exactly one (empty) candidate; no-match -> {}.
  std::vector<Candidate> decode(
      const Constraint& constraint,
      const ConversionOptions& options) const;

 private:
  const DecoderScorer* scorer_;
  const SurfaceLookup* surfaces_;
  const FormLegality* formLegality_;
  const MorphemeCellLookup* cells_;
};

}  // namespace eternitype
