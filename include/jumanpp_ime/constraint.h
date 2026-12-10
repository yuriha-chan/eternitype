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

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "jumanpp_ime/reading_index.h"

namespace jumanpp {
namespace ime {

// §8 constraint state. Opaque per-constraint encoding; each constraint
// class documents its own layout. ExactReadingConstraint stores the input
// consumption position (codepoint index into the normalized input).
struct ConstraintState {
  uint64_t value = 0;
};

inline bool operator==(const ConstraintState& a, const ConstraintState& b) {
  return a.value == b.value;
}
inline bool operator!=(const ConstraintState& a, const ConstraintState& b) {
  return !(a == b);
}

// §8 design-verbatim field order: morpheme, next_state, penalty.
// ExactReadingConstraint sets penalty = 0.0f for every transition (per-
// transition penalties belong to future constraints, §16).
struct Transition {
  MorphemeId morpheme;
  ConstraintState next_state;
  float penalty;
};

// §8: generation constraints are an interface INDEPENDENT of the decoder
// (design §23 invariant). New input modes = new Constraint subclasses.
class Constraint {
 public:
  virtual ~Constraint() = default;

  virtual ConstraintState initial() const = 0;

  virtual std::vector<Transition> expand(
      const ConstraintState& state) const = 0;

  virtual bool accepting(const ConstraintState& state) const = 0;

  // Size of the constraint's position domain (decoder beam sizing, §10.2
  // `create_beams(len(input)+1)`). Exact: normalized input length in
  // codepoints. §16 constraints document their own semantics here.
  virtual size_t inputLength() const = 0;
};

// §8 initial implementation: exact reading match.
//   state      = input consumption position i (codepoints)
//   expand(i)  = every dictionary morpheme whose (normalized) reading is a
//                prefix of input[i..]; next_state = i + reading length
//   accepting  = ONLY the input-end position
//   empty-reading generation is FORBIDDEN (guaranteed structurally: the
//   ReadingIndex never inserts empty readings; expand() also skips them
//   defensively so the monotone DAG property can never break)
// The search space is a directed acyclic graph (positions strictly
// increase along every transition).
//
// `input` MUST already be normalized (§7 one-normalizer rule: the CALLER
// normalizes; this class never re-normalizes). Owns a copy of the input.
class ExactReadingConstraint final : public Constraint {
 public:
  ExactReadingConstraint(const ReadingIndex& index, std::u32string input);

  ConstraintState initial() const override;

  std::vector<Transition> expand(
      const ConstraintState& state) const override;

  bool accepting(const ConstraintState& state) const override;

  // Normalized input length in codepoints (decoder sizing + tests).
  size_t inputLength() const override;

 private:
  const ReadingIndex* index_;
  std::u32string input_;
};

}  // namespace ime
}  // namespace jumanpp
