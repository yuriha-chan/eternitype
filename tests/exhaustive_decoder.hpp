// Unit 9 (Phase 3): §17.3 reference decoder — test-only oracle.
// IMPLPLAN-9 §4 (algorithm), §2.3 (scoring order), §2.10 (ordering/dedup).
// Header-only, same formula/order/dedup as the beam decoder's completion
// stage. Precondition: acyclic constraint states (§8 DAG).
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "jumanpp_ime/decoder.h"

namespace jumanpp {
namespace ime {
namespace test {

namespace exhaustive_detail {

struct RankedSequence {
  std::vector<MorphemeId> morphemes;
  std::string surface;
  float total = 0.0f;
  float rnnScore = 0.0f;
};

inline std::string concatSurface(const SurfaceLookup& surfaces,
                                 const std::vector<MorphemeId>& chain) {
  std::string out;
  for (const MorphemeId id : chain) {
    out += surfaces.surface(id);
  }
  return out;
}

inline void dfs(const Constraint& constraint, const DecoderScorer& scorer,
                const SurfaceLookup& surfaces, float alpha,
                const ConstraintState& state, const RnnState& rnn, float total,
                float rnnScore, std::vector<MorphemeId>& chain,
                std::vector<RankedSequence>& all) {
  if (constraint.accepting(state)) {
    all.push_back(RankedSequence{chain, concatSurface(surfaces, chain),
                                 total + alpha * scorer.finish(rnn), rnnScore});
  }
  for (const Transition& tr : constraint.expand(state)) {
    const RnnStepResult res = scorer.step(rnn, tr.morpheme);
    chain.push_back(tr.morpheme);
    dfs(constraint, scorer, surfaces, alpha, tr.next_state, res.state,
        (total + alpha * res.score) - tr.penalty, rnnScore + res.score, chain,
        all);
    chain.pop_back();
  }
}

}  // namespace exhaustive_detail

inline std::vector<Candidate> exhaustiveDecode(
    const Constraint& constraint, const DecoderScorer& scorer,
    const SurfaceLookup& surfaces, const ConversionOptions& options) {
  using exhaustive_detail::RankedSequence;
  std::vector<RankedSequence> all;
  std::vector<MorphemeId> chain;
  exhaustive_detail::dfs(constraint, scorer, surfaces, options.rnn_weight,
                         constraint.initial(), scorer.initialState(), 0.0f, 0.0f,
                         chain, all);

  std::sort(all.begin(), all.end(),
            [](const RankedSequence& a, const RankedSequence& b) {
              if (a.total != b.total) {
                return a.total > b.total;
              }
              return a.morphemes < b.morphemes;
            });

  std::vector<Candidate> kept;
  for (const RankedSequence& ranked : all) {
    if (kept.size() >= options.nbest) {
      break;
    }
    bool duplicate = false;
    for (const Candidate& candidate : kept) {
      if (candidate.surface == ranked.surface) {
        duplicate = true;
        break;
      }
    }
    if (duplicate) {
      continue;
    }
    Candidate candidate;
    candidate.surface = ranked.surface;
    candidate.morphemes = ranked.morphemes;
    candidate.score = ranked.total;
    candidate.rnn_score = ranked.rnnScore;
    candidate.linear_score = 0.0f;
    candidate.local_score = 0.0f;
    kept.push_back(std::move(candidate));
  }
  return kept;
}

}  // namespace test
}  // namespace ime
}  // namespace jumanpp
