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

// Unit 11 (Phase 3): §11 unknown-word fallback. IMPLPLAN-11 §3.
// C-4 ruling: composite constraint = sole transition source; the generator
// is the per-input fragment table + 1-cp transition rule (§11 minimum).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "util/string_piece.h"

#include "jumanpp_ime/constraint.h"

namespace jumanpp {
namespace ime {

// Per-input fallback morpheme table. Fragments are 1-codepoint slices of
// the normalized input (§11 minimum): surface = reading = the fragment,
// is_unknown. Id space: [baseId, baseId + fragmentCount()) — the caller
// passes baseId = dictionary size; ids are global MorphemeIds.
// Kana-run multi-cp fragments (§11 optional) are deferred (IMPLPLAN-11
// §2.6); the table already stores per-fragment cp counts for them.
class UnknownMorphemeGenerator {
 public:
  UnknownMorphemeGenerator(std::u32string input, uint32_t baseId);

  size_t fragmentCount() const;             // == input length
  uint32_t baseId() const;                  // id of fragment 0
  StringPiece fragment(size_t idx) const;   // UTF-8 bytes, stable storage
  uint32_t fragmentCodepoints(size_t idx) const;  // 1 (until §2.6 extension)
  size_t inputLength() const;

  // §11: a fallback transition consuming one character from `state`'s
  // position; none at the input end. penalty = 0.0f (the unknown penalty
  // is the adapter's local score, IMPLPLAN-11 §2.2).
  std::vector<Transition> expand(const ConstraintState& state) const;

 private:
  std::u32string input_;
  uint32_t baseId_;
  std::vector<std::string> fragmentUtf8_;  // stable storage for views
};

// §11 input mode: exact dictionary readings ∪ unknown fallback, as ONE
// Constraint (§23: new input modes = new Constraint classes). Dictionary
// transitions first, fallback last (IMPLPLAN-11 §2.7). accepting and
// inputLength delegate to the exact part (end position only).
class ExactReadingWithFallbackConstraint final : public Constraint {
 public:
  ExactReadingWithFallbackConstraint(
      const ReadingIndex& index, std::u32string input,
      const UnknownMorphemeGenerator& fallback);

  ConstraintState initial() const override;
  std::vector<Transition> expand(const ConstraintState& state) const override;
  bool accepting(const ConstraintState& state) const override;
  size_t inputLength() const override;

 private:
  ExactReadingConstraint exact_;  // owned: pure §8 dictionary transitions
  const UnknownMorphemeGenerator* fallback_;
};

}  // namespace ime
}  // namespace jumanpp
