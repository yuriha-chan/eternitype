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

// Unit 15 (Phase 5): linear (perceptron) re-scoring of FIXED morpheme
// sequences — IMPLPLAN-15 §2. Design refs: §12 Phase A (never re-feed
// surface to stock jumanpp), §3 S_linear, §17.2-style live gate.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "util/status.hpp"
#include "util/string_piece.h"

#include "eternitype/morphemes.h"
#include "eternitype/reading_index.h"

namespace jumanpp {
namespace core {
class JumanppEnv;
}  // namespace core
}  // namespace jumanpp

namespace eternitype {

// §12 Phase A result: per-connection linear scores of one FIXED
// morpheme sequence. steps has k+1 entries: [morpheme 1 .. morpheme k,
// EOS]. total = left-to-right sum of steps (the S_linear(M) of design
// §3 for this sequence).
struct LinearScores {
  std::vector<float> steps;
  float total = 0.0f;
};

// Linear re-scorer over the jpp perceptron kernels. All jpp state is
// held in the out-of-line Impl (no jpp implementation headers here,
// engine.h policy).
class LinearScorer {
 public:
  // Per-sequence capacity (buffer rows allocated at load: k+1 nodes).
  static constexpr size_t kMaxMorphemes = 4096;

  // env must have loadModel()'d the jumandic model; dic must be loaded
  // from the SAME env. Calls env->initFeatures(jumandicStaticFeatures())
  // iff static features are not yet initialized (patternStatic == null;
  // engine load order viability — the engine never runs JumanppExec).
  // In-place load into *result; failure leaves the instance inert.
  static jumanpp::Status load(jumanpp::core::JumanppEnv* env,
                              const MorphemeDictionary* dic,
                              LinearScorer* result);

  // Scores one FIXED dictionary-morpheme sequence against its surface
  // string (== concatenation of the morphemes' surfaces — engine
  // invariant, §17.4 auto-check property; a misaligned surface is
  // REJECTED by guard 5). BOS enters only through the per-row state
  // constants; EOS is appended as the (k+1)-th node. Returns false —
  // leaving *out untouched — when:
  //   1. not loaded;
  //   2. morphemes.size() > kMaxMorphemes;
  //   3. any id >= dic->size() (synthetic unknown: Phase-A limitation,
  //      §12 — stock unk-node linear scoring needs unk-creator content
  //      replication, deferred);
  //   4. the surface is not valid UTF-8 / exceeds the jpp input bounds
  //      (AnalysisInput::reset fails; > 65535 codepoints rejected,
  //      LatticePosition = u16);
  //   5. the byte-walk over the codepoint array proves the surface is
  //      NOT the concatenation of the morphemes' surfaces.
  // Guards are evaluated in the listed order (fail-fast economics;
  // IMPLPLAN-15 §9 records that L-C9/L-C10 pass under either order —
  // the order is not a test-pinned contract). Re-entrant for sequential
  // calls (per-call state is local); ONE instance is not safe for
  // concurrent calls (load-time buffers are shared). `surface` need
  // not outlive the call.
  bool scoreSequence(jumanpp::StringPiece surface,
                     const std::vector<MorphemeId>& morphemes,
                     LinearScores* out) const;

  LinearScorer();
  ~LinearScorer();
  LinearScorer(const LinearScorer&) = delete;
  LinearScorer& operator=(const LinearScorer&) = delete;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace eternitype
