#include "jumanpp_ime/constraint.h"

namespace jumanpp {
namespace ime {

ExactReadingConstraint::ExactReadingConstraint(const ReadingIndex& index,
                                                std::u32string input)
    : index_(&index), input_(std::move(input)) {}

// Exact-reading expansion (IMPLPLAN-8 §4): from position i, every dictionary
// reading that is a prefix of input[i..] yields one transition per morpheme
// carrying that reading, advancing to i + reading length. Only the input-end
// position is accepting; zero-length readings are skipped defensively.

ConstraintState ExactReadingConstraint::initial() const {
  return ConstraintState{0};
}

std::vector<Transition> ExactReadingConstraint::expand(
    const ConstraintState& state) const {
  const uint64_t i = state.value;
  if (i > input_.size()) {
    return {};
  }
  std::vector<Transition> out;
  for (const ReadingMatch& match : index_->commonPrefixSearch(input_, i)) {
    const uint64_t len = match.reading.size();
    if (len == 0) {
      continue;
    }
    for (const MorphemeId id : match.morphemes) {
      out.push_back(Transition{id, ConstraintState{i + len}, 0.0f});
    }
  }
  return out;
}

bool ExactReadingConstraint::accepting(const ConstraintState& state) const {
  return state.value == input_.size();
}

size_t ExactReadingConstraint::inputLength() const { return input_.size(); }

}  // namespace ime
}  // namespace jumanpp
