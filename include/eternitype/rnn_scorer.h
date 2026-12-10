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

// Unit 5 (Phase 2): RNN adapter — load + vocab map. IMPLPLAN-5 §3.
// Design refs: §6.1 (Morpheme.rnn_id), §6.3 (rnnMappingFailed metric),
// §9 (RnnScorer component), §17.2 (score compatibility data foundation).
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "util/status.hpp"
#include "util/string_piece.h"

#include "eternitype/morphemes.h"

namespace jumanpp {
namespace core {
class JumanppEnv;
}  // namespace core
}  // namespace jumanpp

namespace eternitype {

// jumandic.conf.in values — the shipped invocation's effective configuration.
struct RnnLoadConfig {
  float nceBias = 5.62844432562f;
  float unkConstantTerm = -3.4748115191f;
  float unkLengthPenalty = -2.92994951022f;
};

struct RnnVocabStats {
  uint64_t total = 0;         // == dic->size() after buildVocabMap
  uint64_t knownHits = 0;     // key found in the known-index trie
  uint64_t knownMisses = 0;  // key missed -> mapped to unkId (stock behavior)
};

// §9 scoring state: POD-ish, cheap to copy for beam branching and memcmp-
// comparable for §9 sharing / §15 session carry-over.
struct RnnState {
  std::vector<float> hidden;  // layerSize floats (96 for this model)
  int32_t lastId = 0;        // vocab id of the last consumed morpheme (BOS: 0)
};

// Input to one scoring step. rnnId = Morpheme::rnnId (dic) or
// resolveUnknownId() result (§11 runtime unknowns). numCodepoints = length of
// the consumed surface in codepoints (used only when rnnId == unkId).
struct RnnStepInput {
  uint32_t rnnId = 0;
  uint32_t numCodepoints = 0;
};

struct RnnStepResult {
  float score = 0.0f;
  RnnState state;
  // §11 wiring (IMPLPLAN-11 §2.2): per-morpheme S_local. The unknown
  // penalty is reported here (negative); the dictionary path keeps 0.0f.
  // The decoder scales it by gamma (options.local_weight) into the fixed
  // §2.3 op-order slot and accumulates it into Candidate.local_score.
  float local_score = 0.0f;
};

// Unit 12 (§9 batching): one batched scoring request — score and advance
// from states[stateIdx] consuming `input`.
struct RnnBatchItem {
  uint32_t stateIdx = 0;
  RnnStepInput input;
};

class RnnScorer {
 public:
  // `env` must have successfully loadModel()'d the jumandic model; the env
  // must outlive this scorer (zero-copy views into its mmap).
  static jumanpp::Status load(const jumanpp::core::JumanppEnv* env, RnnScorer* result,
                     const RnnLoadConfig& cfg = RnnLoadConfig{});

  // Fills Morpheme::rnnId for every record of `dic` (§6.1), via
  // MorphemeDictionary::setRnnId. `dic` must originate from the same env.
  // Re-runnable. Stats (optional out) describe this run.
  jumanpp::Status buildVocabMap(MorphemeDictionary* dic, RnnVocabStats* stats = nullptr);

  // ---- Unit 6 implements these (§9); stubs are honest-empty ----
  RnnState initialState() const;  // BOS state; empty when not loaded
  // Non-destructive: `from` is never modified; result.state is the state
  // after consuming the morpheme. Aliasing-free by value semantics.
  RnnStepResult step(const RnnState& from, const RnnStepInput& in) const;
  // EOS score from `from`'s state (vocab id 0).
  float finish(const RnnState& from) const;

  // Unit 12 (§9 batching): batched equivalent of step(). results[i] is
  // BITWISE-IDENTICAL to step(*states[items[i].stateIdx], items[i].input)
  // — probe_batch-verified (Eigen GEMV==GEMM for this model at N=2..1000,
  // incl. shared-state batches). rnnId==unkId items take the exception
  // score (never the Eigen score rows) and still advance state through
  // the batched transition. `states` entries may repeat (decoder:
  // survivor x transitions). Empty items -> {}; out-of-range stateIdx ->
  // {}; unloaded -> {}. State pointers must remain valid for the
  // duration of the call.
  std::vector<RnnStepResult> stepBatch(
      const std::vector<const RnnState*>& states,
      const std::vector<RnnBatchItem>& items) const;

  // §11 runtime unknowns: resolve a surface (raw bytes, NOT normalized) via
  // the unk-index trie; miss -> unkId(). Precondition: loaded.
  int32_t resolveUnknownId(jumanpp::StringPiece surface) const;

  // ---- observability (header + effective config; 0/"" when not loaded) ----
  int32_t layerSize() const;        // 96
  int32_t vocabSize() const;        // 156741
  int32_t maxentOrder() const;       // 3
  int32_t unkId() const;            // 11
  float nceConstant() const;        // effective C == cfg.nceBias
  float nceBias() const;            // cfg echo
  float unkConstantTerm() const;    // cfg echo
  float unkLengthPenalty() const;   // cfg echo
  const std::string& eosSymbol() const;   // "</s>"
  const std::string& unkSymbol() const;   // "<unk>"
  const std::vector<std::string>& rnnFieldNames() const;  // {"baseform","pos"}

  RnnScorer();
  ~RnnScorer();
  RnnScorer(const RnnScorer&) = delete;
  RnnScorer& operator=(const RnnScorer&) = delete;

 private:
  struct RnnData;
  std::unique_ptr<RnnData> data_;
};

}  // namespace eternitype
