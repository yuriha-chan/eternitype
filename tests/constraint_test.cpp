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

// Unit 8 tests: ExactReadingConstraint (design §8).
// 12 behavioral cases (C1–C12) per
// docs/phase3/IMPLPLAN-8-exact-reading-constraint.md §6. Oracle = the LIVE
// ReadingIndex (sorted-list comparisons; order-independent). Shared lazy
// fixture for model-dependent cases; empty-input cases are local.
#include <catch.hpp>

#include "jumanpp_ime/constraint.h"
#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/normalize.h"
#include "jumanpp_ime/reading_index.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/env.h"

namespace {

using jumanpp::ime::ConstraintState;
using jumanpp::ime::ExactReadingConstraint;
using jumanpp::ime::MorphemeId;
using jumanpp::ime::ReadingIndex;
using jumanpp::ime::ReadingMatch;
using jumanpp::ime::Transition;

struct SharedFixture {
  jumanpp::core::JumanppEnv env;
  jumanpp::ime::MorphemeDictionary dict;
  jumanpp::ime::ReadingIndex index;
  bool ok = false;

  SharedFixture() {
    if (!env.loadModel(JUMANPP_IME_TEST_MODEL).isOk()) {
      return;
    }
    if (!jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk()) {
      return;
    }
    ok = jumanpp::ime::ReadingIndex::build(dict, &index).isOk();
  }
};

const SharedFixture& shared() {
  static const SharedFixture fixture;
  return fixture;
}

std::vector<Transition> sortedTransitions(std::vector<Transition> ts) {
  std::sort(ts.begin(), ts.end(), [](const Transition& a, const Transition& b) {
    if (a.morpheme != b.morpheme) {
      return a.morpheme < b.morpheme;
    }
    if (a.next_state.value != b.next_state.value) {
      return a.next_state.value < b.next_state.value;
    }
    return a.penalty < b.penalty;
  });
  return ts;
}

std::vector<Transition> oracleTransitions(const ReadingIndex& index,
                                          const std::u32string& input,
                                          size_t offset) {
  std::vector<Transition> out;
  for (const ReadingMatch& match : index.commonPrefixSearch(input, offset)) {
    const uint64_t next = static_cast<uint64_t>(offset + match.reading.size());
    for (const MorphemeId id : match.morphemes) {
      out.push_back(Transition{id, ConstraintState{next}, 0.0f});
    }
  }
  return out;
}

void checkExpandMatchesOracle(const ReadingIndex& index,
                              const std::u32string& input, size_t offset,
                              const std::vector<Transition>& actual) {
  INFO("input: " << jumanpp::ime::toUtf8(input) << " offset: " << offset);
  const std::vector<Transition> expected =
      sortedTransitions(oracleTransitions(index, input, offset));
  const std::vector<Transition> got = sortedTransitions(actual);
  CHECK(got.size() == expected.size());
  const size_t common = std::min(got.size(), expected.size());
  for (size_t k = 0; k < common; ++k) {
    INFO("sorted transition index: " << k);
    CHECK(got[k].morpheme == expected[k].morpheme);
    CHECK(got[k].next_state.value == expected[k].next_state.value);
    CHECK(got[k].penalty == expected[k].penalty);
  }
}

const std::vector<MorphemeId>* findMorphemesWithReading(
    const std::vector<ReadingMatch>& matches, const std::u32string& reading) {
  for (const ReadingMatch& match : matches) {
    if (match.reading == reading) {
      return &match.morphemes;
    }
  }
  return nullptr;
}

std::vector<MorphemeId> sortedIds(std::vector<MorphemeId> ids) {
  std::sort(ids.begin(), ids.end());
  return ids;
}

}  // namespace

TEST_CASE("Unit8 case 1: initial and accepting positions", "[constraint]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"はし";
  const ExactReadingConstraint constraint(fx.index, input);
  CHECK(constraint.initial().value == 0);
  CHECK_FALSE(constraint.accepting(constraint.initial()));
  CHECK(constraint.accepting(ConstraintState{2}));
  CHECK_FALSE(constraint.accepting(ConstraintState{3}));
  CHECK(constraint.inputLength() == 2);
}

TEST_CASE("Unit8 case 2: empty input is accepting at the initial state",
          "[constraint]") {
  const ReadingIndex emptyIndex;
  const ExactReadingConstraint constraint(emptyIndex, std::u32string());
  CHECK(constraint.accepting(constraint.initial()));
  CHECK(constraint.expand(constraint.initial()).empty());
  CHECK_FALSE(constraint.accepting(ConstraintState{1}));
}

TEST_CASE("Unit8 case 3: expand(0) over はし matches the live index",
          "[constraint]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"はし";
  REQUIRE(input.size() == 2);
  const ExactReadingConstraint constraint(fx.index, input);
  const std::vector<Transition> actual = constraint.expand(ConstraintState{0});
  checkExpandMatchesOracle(fx.index, input, 0, actual);

  const std::vector<ReadingMatch> matches =
      fx.index.commonPrefixSearch(input, 0);
  const std::vector<MorphemeId>* hashi = findMorphemesWithReading(matches, U"はし");
  REQUIRE(hashi != nullptr);
  CHECK(hashi->size() == 7);

  std::vector<MorphemeId> atTwo;
  for (const Transition& tr : actual) {
    if (tr.next_state.value == 2) {
      atTwo.push_back(tr.morpheme);
    }
  }
  CHECK(atTwo.size() == 7);
  CHECK(sortedIds(atTwo) == sortedIds(*hashi));
}

TEST_CASE("Unit8 case 4: expand over きょうはいしゃにいく matches the live index",
          "[constraint]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"きょうはいしゃにいく";
  REQUIRE(input.size() == 10);
  const ExactReadingConstraint constraint(fx.index, input);

  const size_t offsets[] = {0, 3};
  for (const size_t offset : offsets) {
    INFO("offset: " << offset);
    const std::vector<Transition> actual =
        constraint.expand(ConstraintState{offset});
    checkExpandMatchesOracle(fx.index, input, offset, actual);
    for (const Transition& tr : actual) {
      INFO("next_state: " << tr.next_state.value);
      CHECK(tr.next_state.value > offset);
      // Bound is the live-verified max prefix at these offsets:
      // offset 0 -> きょう (len 3); offset 3 -> はいしゃ (len 4, ゃ is a
      // distinct codepoint) => max next_state 7. IMPLPLAN-8 §5 correction.
      CHECK(tr.next_state.value <= 7);
      CHECK(tr.penalty == 0.0f);
    }
  }
}

TEST_CASE("Unit8 case 5: every transition strictly advances within the input",
          "[constraint]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string inputs[] = {U"はし", U"きょうはいしゃにいく",
                                   U"とうきょうだいがく"};
  for (const std::u32string& input : inputs) {
    INFO("input: " << jumanpp::ime::toUtf8(input) << " size: " << input.size());
    const ExactReadingConstraint constraint(fx.index, input);
    for (size_t i = 0; i <= input.size(); ++i) {
      INFO("position: " << i);
      const std::vector<Transition> transitions =
          constraint.expand(ConstraintState{i});
      for (const Transition& tr : transitions) {
        INFO("next_state: " << tr.next_state.value);
        CHECK(i < tr.next_state.value);
        CHECK(tr.next_state.value <= input.size());
      }
    }
  }
}

TEST_CASE("Unit8 case 6: never-leading codepoints yield no expansions",
          "[constraint]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"\u0660\u0660\u0660";
  REQUIRE(input.size() == 3);
  const ExactReadingConstraint constraint(fx.index, input);
  CHECK(constraint.expand(ConstraintState{0}).empty());
  CHECK(constraint.expand(ConstraintState{1}).empty());
  CHECK(constraint.expand(ConstraintState{2}).empty());
  CHECK(constraint.accepting(ConstraintState{3}));
}

TEST_CASE("Unit8 case 7: expanding at the input end yields nothing",
          "[constraint]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"はし";
  const ExactReadingConstraint constraint(fx.index, input);
  CHECK(constraint.expand(ConstraintState{2}).empty());
}

TEST_CASE("Unit8 case 8: out-of-range states are defensive", "[constraint]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"はし";
  const ExactReadingConstraint constraint(fx.index, input);
  CHECK(constraint.expand(ConstraintState{3}).empty());
  CHECK_FALSE(constraint.accepting(ConstraintState{3}));
  CHECK(constraint.expand(ConstraintState{99}).empty());
}

TEST_CASE("Unit8 case 9: all penalties are exactly zero", "[constraint]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"きょうはいしゃにいく";
  const ExactReadingConstraint constraint(fx.index, input);
  for (size_t i = 0; i <= input.size(); ++i) {
    INFO("position: " << i);
    for (const Transition& tr : constraint.expand(ConstraintState{i})) {
      CHECK(tr.penalty == 0.0f);
    }
  }
}

TEST_CASE("Unit8 case 10: unknown-heavy input expands exactly like the index",
          "[constraint]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"ぴぽぱぺぽをよんだ";
  REQUIRE(input.size() == 9);
  const ExactReadingConstraint constraint(fx.index, input);
  for (size_t i = 0; i <= input.size(); ++i) {
    checkExpandMatchesOracle(fx.index, input, i,
                             constraint.expand(ConstraintState{i}));
  }
}

TEST_CASE("Unit8 case 11: いった multiplicity matches the live index",
          "[constraint]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"いった";
  REQUIRE(input.size() == 3);
  const ExactReadingConstraint constraint(fx.index, input);
  const std::vector<Transition> actual = constraint.expand(ConstraintState{0});
  checkExpandMatchesOracle(fx.index, input, 0, actual);

  const std::vector<ReadingMatch> matches =
      fx.index.commonPrefixSearch(input, 0);
  const std::vector<MorphemeId>* itta = findMorphemesWithReading(matches, U"いった");
  REQUIRE(itta != nullptr);
  CHECK(itta->size() == 11);

  std::vector<MorphemeId> atThree;
  for (const Transition& tr : actual) {
    if (tr.next_state.value == 3) {
      atThree.push_back(tr.morpheme);
    }
  }
  CHECK(atThree.size() == 11);
  CHECK(sortedIds(atThree) == sortedIds(*itta));
}

TEST_CASE("Unit8 case 12: zero-length reading transitions never appear",
          "[constraint]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string inputs[] = {U"はし", U"きょうはいしゃにいく",
                                   U"とうきょうだいがく", U"ぴぽぱぺぽをよんだ",
                                   U"いった"};
  for (const std::u32string& input : inputs) {
    INFO("input: " << jumanpp::ime::toUtf8(input));
    const ExactReadingConstraint constraint(fx.index, input);
    for (size_t i = 0; i <= input.size(); ++i) {
      INFO("position: " << i);
      for (const Transition& tr : constraint.expand(ConstraintState{i})) {
        INFO("next_state: " << tr.next_state.value);
        CHECK(tr.next_state.value != i);
      }
    }
  }
}
