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

// Unit 13 (Phase 4): ConversionEngine public API (design §13).
// Façade over JumanppEnv + MorphemeDictionary + RnnScorer + ReadingIndex
// (§23: components stay separate; this class only assembles them).
// BINDING plan: docs/phase4/IMPLPLAN-13-conversion-engine.md.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "util/status.hpp"

#include "eternitype/decoder.h"  // ConversionOptions, Candidate, MorphemeId
#include "eternitype/linear_scorer.h"
#include "eternitype/morphemes.h"
#include "eternitype/rnn_scorer.h"
#include "eternitype/reading_index.h"

namespace jumanpp {
namespace core {
class JumanppEnv;
}  // namespace core
}  // namespace jumanpp

namespace eternitype {

// §13 load-time configuration (fields per IMPLPLAN-13 §2.2).
struct ModelConfig {
  std::string model_path;        // jumandic .jppmdl (REQUIRED)
  std::string cache_path;        // ReadingIndex cache; "" = memory-only
  float unknown_penalty = 3.0f;  // §11 S_local magnitude
  float stem_penalty = 3.0f;     // Unit 16 Stage B: 和語動詞 stem S_local
};

// §13 public API. `load` adaptation (Status + out-param): design line 527
// marks the §13 sketch as a proposed interface; project error-reporting
// convention is jpp Status, no exceptions (IMPLPLAN-13 §2.1).
class ConversionEngine {
 public:
  // Loads the model and builds (or cache-loads) every component. On non-Ok,
  // `*result` must be discarded (convert() defensively returns {}).
  static jumanpp::Status load(const ModelConfig& config, ConversionEngine* result);

  // §13 conversion. `reading` = RAW UTF-8 (normalized internally per §7;
  // internal components never re-normalize — the engine is the outermost
  // caller of the one-normalizer rule). §11 fallback is always enabled:
  // any nonempty input yields >= 1 candidate. Approximate n-best (§10).
  // beam_width == 0 or nbest == 0 -> {}.
  std::vector<Candidate> convert(
      std::string_view reading, const ConversionOptions& options) const;

  // Id -> string resolution for candidates' morphemes (CLI JSON "morphemes",
  // §17.4 auto-check). `rawReading` MUST be the same input passed to
  // convert(); it is used only for SYNTHETIC ids (id >= dictionarySize()):
  // the fragment is normalized input[id - dictionarySize()] (§11 contract,
  // unknown.h id space). Dictionary ids ignore rawReading.
  // Out-of-contract ids (id >= dictionarySize() + normalized size) give
  // ""/{} defensively.
  std::string surfaceOf(std::string_view rawReading, MorphemeId id) const;
  std::u32string readingOf(std::string_view rawReading, MorphemeId id) const;

  size_t dictionarySize() const;  // 0 when not loaded
  float unknownPenalty() const;   // ModelConfig.unknown_penalty echo
  float stemPenalty() const;      // ModelConfig.stem_penalty echo (Stage B)

  ConversionEngine();
  ~ConversionEngine();
  ConversionEngine(const ConversionEngine&) = delete;
  ConversionEngine& operator=(const ConversionEngine&) = delete;

 private:
  // In-place construction (RnnScorer is non-movable); see IMPLPLAN-13 §4.1.
  std::unique_ptr<jumanpp::core::JumanppEnv> env_;
  std::unique_ptr<MorphemeDictionary> dic_;
  std::unique_ptr<RnnScorer> rnn_;
  // §12 Phase A re-ranker; loaded after RnnScorer/vocabMap.
  std::unique_ptr<LinearScorer> linear_;
  std::unique_ptr<ReadingIndex> index_;
  float unknownPenalty_ = 3.0f;
  // Unit 16 Stage B: scalars from resolveStemRule (StemRule lives in
  // adapters.h; storing scalars keeps engine.h free of that dependency).
  // Used by convert() to build the scorer's StemRule.
  float stemPenalty_ = 3.0f;
  uint32_t stemPosId_ = 0;
  uint32_t stemConjFormId_ = 0;
  bool loaded_ = false;
};

}  // namespace eternitype
