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
#include <unordered_map>
#include <utility>
#include <vector>

namespace eternitype {
namespace {

constexpr uint32_t kNone = 0xFFFFFFFFu;

// Unit 20 (IMPLPLAN-20 §2): FNV-1a rollups used ONLY for the diversity caps —
// never for candidate identity (completion compares real surfaces).
constexpr uint64_t kFnv64OffsetBasis = 1469598103934665603ull;
constexpr uint64_t kFnv64Prime = 1099511628211ull;

uint64_t fnvContinue(uint64_t hash, std::string_view bytes) {
  for (const char ch : bytes) {
    hash ^= static_cast<unsigned char>(ch);
    hash *= kFnv64Prime;
  }
  return hash;
}

uint64_t fnvContinueNumber(uint64_t hash, uint64_t value) {
  for (int shift = 0; shift < 64; shift += 8) {
    hash ^= (value >> shift) & 0xFFu;
    hash *= kFnv64Prime;
  }
  return hash;
}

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
  uint64_t surfaceHash = kFnv64OffsetBasis;
  uint64_t segHash = kFnv64OffsetBasis;
};

// Best-first: higher running total wins; among equal totals the earlier
// inserted hypothesis (smaller id) wins, matching the pre-Unit-20 cut.
bool betterFirst(const Hypothesis& a, const Hypothesis& b) {
  if (a.total != b.total) {
    return a.total > b.total;
  }
  return a.id < b.id;
}

// Unit 20 (IMPLPLAN-20 §5): survivor selection. The incoming pool for one
// position is sorted best-first and accepted greedily while both diversity
// counters stay under their caps, until the beam width is reached. Post-hoc
// trimming of a bounded cut cannot restore a hypothesis evicted by a
// saturated family, so the caps act DURING selection.
std::vector<Hypothesis> selectSurvivors(std::vector<Hypothesis> incoming,
                                        size_t width) {
  std::sort(incoming.begin(), incoming.end(), betterFirst);
  if (incoming.size() <= width) {
    // Not saturated: every candidate fits, so the caps are moot. This keeps
    // the §17.3 exhaustive-equivalence gate intact at large widths.
    return incoming;
  }
  std::vector<Hypothesis> survivors;
  survivors.reserve(width);
  std::vector<bool> accepted(incoming.size(), false);
  std::unordered_map<uint64_t, size_t> surfaceCounts;
  std::unordered_map<uint64_t, size_t> segCounts;
  for (size_t i = 0; i < incoming.size() && survivors.size() < width; ++i) {
    const Hypothesis& hyp = incoming[i];
    size_t& surfaceCount = surfaceCounts[hyp.surfaceHash];
    if (surfaceCount >= kSurfaceDiversityCap) {
      continue;
    }
    size_t& segCount = segCounts[hyp.segHash];
    if (segCount >= kSegmentationDiversityCap) {
      continue;
    }
    ++surfaceCount;
    ++segCount;
    accepted[i] = true;
    survivors.push_back(std::move(incoming[i]));
  }
  // The caps prioritize diversity among the survivors; they never shrink the
  // beam. Remaining slots are filled best-first from the capped-out tail.
  for (size_t i = 0; i < incoming.size() && survivors.size() < width; ++i) {
    if (!accepted[i]) {
      survivors.push_back(std::move(incoming[i]));
    }
  }
  std::sort(survivors.begin(), survivors.end(), betterFirst);
  return survivors;
}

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
                       size_t width, const FormLegality* formLegality,
                       const MorphemeCellLookup* cells) {
  const float alpha = options.rnn_weight;
  const float beta = options.linear_weight;
  const float gamma = options.local_weight;
  const bool formEnabled = (formLegality != nullptr && cells != nullptr);

  std::vector<std::vector<Hypothesis>> beams;
  beams.resize(inputLength + 1);

  std::vector<Hypothesis> hyps;
  std::vector<RnnState> states;

  Hypothesis initial;
  initial.state = constraint.initial();
  states.push_back(scorer.initialState());
  initial.rnnHandle = 0;
  initial.id = static_cast<uint32_t>(hyps.size());
  hyps.push_back(initial);
  beams[initial.state.value].push_back(initial);

  for (size_t pos = 0; pos < inputLength; ++pos) {
    if (beams[pos].empty()) {
      continue;
    }
    // Unit 20 (IMPLPLAN-20 §5): truncate and diversify when the position is
    // complete — every predecessor of `pos` has a smaller index.
    const std::vector<Hypothesis> survivors =
        selectSurvivors(std::move(beams[pos]), width);
    beams[pos].clear();
    if (survivors.empty()) {
      continue;
    }
    const ConstraintState state = survivors.front().state;
    const std::vector<Transition> transitions = constraint.expand(state);
    if (transitions.empty()) {
      continue;
    }
    // Unit 12 (§9 batching): one scorer call per position. Survivor state
    // pointers stay valid only until the first states.push_back in the
    // consume loop below, so they are never touched after stepBatch.
    std::vector<const RnnState*> survStates;
    survStates.reserve(survivors.size());
    std::vector<BatchRequest> requests;
    requests.reserve(survivors.size() * transitions.size());
    for (size_t d = 0; d < survivors.size(); ++d) {
      survStates.push_back(&states[survivors[d].rnnHandle]);
      for (const Transition& tr : transitions) {
        requests.push_back({static_cast<uint32_t>(d), tr.morpheme});
      }
    }
    const std::vector<RnnStepResult> results =
        scorer.stepBatch(survStates, requests);
    size_t resultIndex = 0;
    for (const Hypothesis& hyp : survivors) {
      for (const Transition& tr : transitions) {
        const RnnStepResult& res = results[resultIndex++];
        const float linear = 0.0f;

        const bool hasPrev = (hyp.last != kNone);
        float transitionLocal = 0.0f;
        const std::string_view candSurface = surfaces.surface(tr.morpheme);
        FormRecordView cand;
        if (formEnabled) {
          cand = formLegality->record(tr.morpheme);
          if (cand.licenceCount == 0) {
            transitionLocal -= classPenalty(cand.verdict);
          }
        }
        if (formEnabled && cand.hostRow != kNoHostRow && hasPrev) {
          const MorphemeCell prevCell = cells->cell(hyp.last);
          const std::string_view prevSurface = surfaces.surface(hyp.last);
          if (!formLegality->hostMatches(cand.hostRow, prevCell, prevSurface)) {
            transitionLocal -=
                classPenalty(formLegality->hostRow(cand.hostRow).verdict);
          }
        }
        if (formEnabled && hasPrev) {
          const FormRecordView prev = formLegality->record(hyp.last);
          if (prev.licenceCount > 0) {
            FormVerdict charged = prev.verdict;
            for (std::uint32_t i = 0; i < prev.licenceCount; ++i) {
              if (prev.licences[i].surface == candSurface) {
                charged = prev.licences[i].verdict;
                break;
              }
            }
            transitionLocal -= classPenalty(charged);
          }
        }

        const float local = res.local_score + transitionLocal;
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
        next.local = hyp.local + local;
        next.parent = hyp.id;
        next.last = tr.morpheme;
        next.surfaceHash = fnvContinue(hyp.surfaceHash, candSurface);
        next.segHash = fnvContinueNumber(
            fnvContinueNumber(hyp.segHash, static_cast<uint64_t>(pos)),
            tr.next_state.value);
        next.id = static_cast<uint32_t>(hyps.size());
        hyps.push_back(next);
        beams[tr.next_state.value].push_back(next);
      }
    }
  }

  std::vector<Candidate> completed;
  const std::vector<Hypothesis> finalSurvivors =
      selectSurvivors(std::move(beams[inputLength]), width);
  for (const Hypothesis& hyp : finalSurvivors) {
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
    if (formEnabled && !candidate.morphemes.empty()) {
      const FormRecordView last =
          formLegality->record(candidate.morphemes.back());
      if (last.licenceCount > 0) {
        const float finalLocal = -classPenalty(last.verdict);
        candidate.local_score += finalLocal;
        candidate.score += gamma * finalLocal;
      }
    }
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
                         const SurfaceLookup& surfaces,
                         const FormLegality* formLegality,
                         const MorphemeCellLookup* cells)
    : scorer_(&scorer),
      surfaces_(&surfaces),
      formLegality_(formLegality),
      cells_(cells) {}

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
                                    inputLength, width, formLegality_, cells_);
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
