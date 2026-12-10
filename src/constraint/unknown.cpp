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

// Unit 11 (Phase 3): §11 unknown-word fallback. UnknownMorphemeGenerator
// holds a per-input 1-cp fragment table (surface = reading = fragment,
// is_unknown); ids are synthetic, in [baseId, baseId + inputLength()).
// ExactReadingWithFallbackConstraint is the §11 composite: dictionary
// transitions first, fallback transitions last (stable order).
#include "jumanpp_ime/unknown.h"

#include "jumanpp_ime/normalize.h"

namespace jumanpp {
namespace ime {

UnknownMorphemeGenerator::UnknownMorphemeGenerator(std::u32string input,
                                                   uint32_t baseId)
    : input_(std::move(input)), baseId_(baseId) {
  fragmentUtf8_.reserve(input_.size());
  for (size_t i = 0; i < input_.size(); ++i) {
    fragmentUtf8_.push_back(toUtf8(input_.substr(i, 1)));
  }
}

size_t UnknownMorphemeGenerator::fragmentCount() const {
  return input_.size();
}

uint32_t UnknownMorphemeGenerator::baseId() const { return baseId_; }

StringPiece UnknownMorphemeGenerator::fragment(size_t idx) const {
  const std::string& bytes = fragmentUtf8_[idx];
  return StringPiece(bytes.data(), bytes.size());
}

uint32_t UnknownMorphemeGenerator::fragmentCodepoints(size_t idx) const {
  (void)idx;
  return 1;
}

size_t UnknownMorphemeGenerator::inputLength() const {
  return input_.size();
}

std::vector<Transition> UnknownMorphemeGenerator::expand(
    const ConstraintState& state) const {
  const uint64_t pos = state.value;
  if (pos >= input_.size()) {
    return {};
  }
  return {Transition{static_cast<MorphemeId>(baseId_ + pos),
                     ConstraintState{pos + 1}, 0.0f}};
}

ExactReadingWithFallbackConstraint::ExactReadingWithFallbackConstraint(
    const ReadingIndex& index, std::u32string input,
    const UnknownMorphemeGenerator& fallback)
    : exact_(index, std::move(input)), fallback_(&fallback) {}

ConstraintState ExactReadingWithFallbackConstraint::initial() const {
  return exact_.initial();
}

std::vector<Transition> ExactReadingWithFallbackConstraint::expand(
    const ConstraintState& state) const {
  // Dictionary transitions first, fallback transitions last: the stable
  // order keeps dedupe/ranking deterministic when both kinds reach the
  // same position with equal totals.
  std::vector<Transition> transitions = exact_.expand(state);
  std::vector<Transition> fallback = fallback_->expand(state);
  transitions.insert(transitions.end(), fallback.begin(), fallback.end());
  return transitions;
}

bool ExactReadingWithFallbackConstraint::accepting(
    const ConstraintState& state) const {
  return exact_.accepting(state);
}

size_t ExactReadingWithFallbackConstraint::inputLength() const {
  return exact_.inputLength();
}

}  // namespace ime
}  // namespace jumanpp
