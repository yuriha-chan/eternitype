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

// Unit 9 (Phase 3): §10.2 beam decoder over input positions.
// IMPLPLAN-9 §4 is the algorithm reference: per-position beams indexed by
// the constraint STATE value (input consumption position), sized
// inputLength()+1, with backpointer reconstruction and widen-on-starvation.

#include "eternitype/decoder.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace eternitype {
namespace {

constexpr uint32_t kNone = 0xFFFFFFFFu;

struct Hypothesis {
  ConstraintState state;
  uint32_t rnnHandle = 0;
  uint32_t id = kNone;
  uint32_t parent = kNone;
  MorphemeId last = kNone;
  float total = 0.0f;
  float rnn = 0.0f;
  float linear = 0.0f;
  float local = 0.0f;
};

// Min-heap on running total: the root is the WORST hypothesis (lowest
// total; among equal totals the larger id) and is evicted past the width.
// The id tie-break makes a bounded cut deterministic: the earlier-inserted
// hypothesis survives an equal-total pruning tie.
bool worseFirst(const Hypothesis& a, const Hypothesis& b) {
  if (a.total != b.total) {
    return a.total > b.total;
  }
  return a.id < b.id;
}

struct BoundedBeam {
  explicit BoundedBeam(size_t beamWidth) : width(beamWidth) {}

  void push(const Hypothesis& hypothesis) {
    heap.push_back(hypothesis);
    std::push_heap(heap.begin(), heap.end(), worseFirst);
    if (heap.size() > width) {
      std::pop_heap(heap.begin(), heap.end(), worseFirst);
      heap.pop_back();
    }
  }

  std::vector<Hypothesis> heap;
  size_t width;
};

struct SearchResult {
  std::vector<Candidate> top;
  size_t unique = 0;
};

std::vector<MorphemeId> reconstructChain(const std::vector<Hypothesis>& hyps,
                                         uint32_t leaf) {
  std::vector<MorphemeId> chain;
  uint32_t current = leaf;
  while (current != kNone && hyps[current].parent != kNone) {
    chain.push_back(hyps[current].last);
    current = hyps[current].parent;
  }
  std::reverse(chain.begin(), chain.end());
  return chain;
}

SearchResult runSearch(const Constraint& constraint,
                       const DecoderScorer& scorer,
                       const SurfaceLookup& surfaces,
                       const ConversionOptions& options, size_t inputLength,
                       size_t width) {
  const float alpha = options.rnn_weight;
  const float beta = options.linear_weight;
  const float gamma = options.local_weight;

  std::vector<BoundedBeam> beams;
  beams.reserve(inputLength + 1);
  for (size_t i = 0; i <= inputLength; ++i) {
    beams.emplace_back(width);
  }

  std::vector<Hypothesis> hyps;
  std::vector<RnnState> states;

  Hypothesis initial;
  initial.state = constraint.initial();
  states.push_back(scorer.initialState());
  initial.rnnHandle = 0;
  initial.id = static_cast<uint32_t>(hyps.size());
  hyps.push_back(initial);
  beams[initial.state.value].push(initial);

  for (size_t pos = 0; pos < inputLength; ++pos) {
    if (beams[pos].heap.empty()) {
      continue;
    }
    const ConstraintState state = beams[pos].heap.front().state;
    const std::vector<Transition> transitions = constraint.expand(state);
    if (transitions.empty()) {
      continue;
    }
    std::vector<Hypothesis> drain = std::move(beams[pos].heap);
    beams[pos].heap.clear();
    // Unit 12 (§9 batching): one scorer call per position. Survivor state
    // pointers stay valid only until the first states.push_back in the
    // consume loop below, so they are never touched after stepBatch.
    std::vector<const RnnState*> survStates;
    survStates.reserve(drain.size());
    std::vector<BatchRequest> requests;
    requests.reserve(drain.size() * transitions.size());
    for (size_t d = 0; d < drain.size(); ++d) {
      survStates.push_back(&states[drain[d].rnnHandle]);
      for (const Transition& tr : transitions) {
        requests.push_back({static_cast<uint32_t>(d), tr.morpheme});
      }
    }
    const std::vector<RnnStepResult> results =
        scorer.stepBatch(survStates, requests);
    size_t resultIndex = 0;
    for (const Hypothesis& hyp : drain) {
      for (const Transition& tr : transitions) {
        const RnnStepResult& res = results[resultIndex++];
        const float linear = 0.0f;
        const float local = res.local_score;
        const float total = (((hyp.total + alpha * res.score) + beta * linear) +
                             gamma * local) -
                            tr.penalty;
        if (tr.next_state.value == 0 || tr.next_state.value > inputLength) {
          continue;
        }
        Hypothesis next;
        next.state = tr.next_state;
        next.rnnHandle = static_cast<uint32_t>(states.size());
        states.push_back(res.state);
        next.total = total;
        next.rnn = hyp.rnn + res.score;
        next.linear = hyp.linear + linear;
        next.local = hyp.local + res.local_score;
        next.parent = hyp.id;
        next.last = tr.morpheme;
        next.id = static_cast<uint32_t>(hyps.size());
        hyps.push_back(next);
        beams[tr.next_state.value].push(next);
      }
    }
  }

  std::vector<Candidate> completed;
  for (const Hypothesis& hyp : beams[inputLength].heap) {
    if (!constraint.accepting(hyp.state)) {
      continue;
    }
    Candidate candidate;
    candidate.morphemes = reconstructChain(hyps, hyp.id);
    for (const MorphemeId morpheme : candidate.morphemes) {
      candidate.surface += surfaces.surface(morpheme);
    }
    // Conversion segments are not sentence-split (design §10 ranking overridden
    // for conversion): end-position ranking uses the accumulated search total.
    candidate.score = hyp.total;
    candidate.rnn_score = hyp.rnn;
    candidate.linear_score = 0.0f;
    candidate.local_score = hyp.local;
    completed.push_back(std::move(candidate));
  }

  std::sort(completed.begin(), completed.end(),
            [](const Candidate& a, const Candidate& b) {
              if (a.score != b.score) {
                return a.score > b.score;
              }
              return a.morphemes < b.morphemes;
            });

  SearchResult result;
  for (Candidate& candidate : completed) {
    if (result.top.size() >= options.nbest) {
      break;
    }
    bool duplicate = false;
    for (const Candidate& kept : result.top) {
      if (kept.surface == candidate.surface) {
        duplicate = true;
        break;
      }
    }
    if (duplicate) {
      continue;
    }
    result.top.push_back(std::move(candidate));
  }
  result.unique = result.top.size();
  return result;
}

}  // namespace

// Unit 12 (§9 batching, IMPLPLAN-12 §4.1): the DecoderScorer default —
// loop step(). Artificial components (§17.3) keep working unchanged;
// ProductionScorer overrides with RnnScorer::stepBatch delegation.
std::vector<RnnStepResult> DecoderScorer::stepBatch(
    const std::vector<const RnnState*>& states,
    const std::vector<BatchRequest>& requests) const {
  std::vector<RnnStepResult> out;
  out.reserve(requests.size());
  for (const BatchRequest& r : requests) {
    out.push_back(states[r.stateIdx] == nullptr
                      ? RnnStepResult{}
                      : step(*states[r.stateIdx], r.morpheme));
  }
  return out;
}

BeamDecoder::BeamDecoder(const DecoderScorer& scorer,
                         const SurfaceLookup& surfaces)
    : scorer_(&scorer), surfaces_(&surfaces) {}

std::vector<Candidate> BeamDecoder::decode(
    const Constraint& constraint,
    const ConversionOptions& options) const {
  const size_t inputLength = constraint.inputLength();
  size_t width = options.beam_width;
  const size_t cap = 8 * width;
  size_t uniquePrev = 0;
  bool first = true;
  for (;;) {
    SearchResult result = runSearch(constraint, *scorer_, *surfaces_, options,
                                    inputLength, width);
    if (result.unique >= options.nbest || width >= cap) {
      return std::move(result.top);
    }
    // §10.3 only mandates ATTEMPTING to widen: a rerun whose unique count did
    // not grow cannot help further, while a satisfying rerun still wins first.
    if (!first && result.unique <= uniquePrev) {
      return std::move(result.top);
    }
    uniquePrev = result.unique;
    first = false;
    width *= 2;
  }
}

}  // namespace eternitype
