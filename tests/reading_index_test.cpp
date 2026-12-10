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

// Unit 3 tests: ReadingIndex trie + commonPrefixSearch (§6.2, §6.3).
// 12 behavioral cases (C1–C12) per
// docs/phase1/IMPLPLAN-3-reading-index.md §6. Oracle = MorphemeDictionary +
// normalize; no assertion depends on match order. Shared lazy fixture for
// model-dependent cases; C1/C12 are local.
#include <catch.hpp>

#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/normalize.h"
#include "jumanpp_ime/reading_index.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/env.h"

namespace {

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

std::u32string normalizeReading(jumanpp::StringPiece reading) {
  return jumanpp::ime::normalize(
      std::string_view{reading.data(), reading.size()});
}

}  // namespace

TEST_CASE("Unit3 case 1: empty dictionary yields an empty index",
          "[reading_index]") {
  jumanpp::ime::ReadingIndex idx;
  REQUIRE(jumanpp::ime::ReadingIndex::build(jumanpp::ime::MorphemeDictionary{},
                                            &idx)
              .isOk());
  CHECK(idx.empty());
  CHECK(idx.numReadings() == 0);
  const auto& m = idx.metrics();
  CHECK(m.totalEntries == 0);
  CHECK(m.missingReading == 0);
  CHECK(m.emptyReading == 0);
  CHECK(m.unnormalizableReading == 0);
  CHECK(m.rnnMappingFailed == 0);
  CHECK(m.duplicateReadingSurface == 0);
  CHECK(m.distinctReadings == 0);
  CHECK(idx.commonPrefixSearch(U"あ", 0).empty());
}

TEST_CASE("Unit3 case 2: real build populates the index", "[reading_index]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  CHECK_FALSE(fx.index.empty());
  CHECK(fx.index.numReadings() > 10000);
  CHECK(fx.index.metrics().totalEntries == 1778692u);
  CHECK(fx.index.metrics().totalEntries ==
        static_cast<uint32_t>(fx.dict.size()));
}

TEST_CASE("Unit3 case 3: はし homophones resolve through the dictionary",
          "[reading_index]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::vector<jumanpp::ime::MorphemeId> ids =
      fx.index.exactSearch(U"はし");
  CHECK(ids.size() >= 3);
  for (const auto id : ids) {
    INFO("morpheme id: " << id);
    CHECK(id < fx.dict.size());
    if (id < fx.dict.size()) {
      CHECK(normalizeReading(fx.dict.reading(id)) == U"はし");
    }
  }
}

TEST_CASE("Unit3 case 4: absent readings and never-leading codepoints miss",
          "[reading_index]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  CHECK(fx.index.exactSearch(U"ねこぱらぱら").empty());
  const std::u32string neverLeading = U"\u0660\u0660\u0660";
  CHECK(fx.index.commonPrefixSearch(neverLeading, 0).empty());
}

TEST_CASE("Unit3 case 5: commonPrefixSearch over a full reading",
          "[reading_index]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"はし";
  const auto matches = fx.index.commonPrefixSearch(input, 0);
  bool foundHashi = false;
  for (const auto& match : matches) {
    if (match.reading == U"はし") {
      foundHashi = true;
      CHECK(match.morphemes.size() >= 3);
    }
    CHECK(input.compare(0, match.reading.size(), match.reading) == 0);
  }
  REQUIRE(foundHashi);
}

TEST_CASE("Unit3 case 6: commonPrefixSearch from a mid-string offset",
          "[reading_index]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"きょうはし";
  REQUIRE(input.size() == 5);
  const auto matches = fx.index.commonPrefixSearch(input, 3);
  bool foundHashi = false;
  for (const auto& match : matches) {
    if (match.reading == U"はし") {
      foundHashi = true;
      CHECK(match.morphemes.size() >= 3);
    }
    CHECK(input.compare(3, match.reading.size(), match.reading) == 0);
  }
  REQUIRE(foundHashi);
}

TEST_CASE("Unit3 case 7: partial-reading tail", "[reading_index]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"はしっこ";
  const auto matches = fx.index.commonPrefixSearch(input, 0);
  CHECK_FALSE(matches.empty());
  bool foundHashi = false;
  for (const auto& match : matches) {
    CHECK(match.reading.size() <= input.size());
    if (match.reading == U"はし") {
      foundHashi = true;
      CHECK(match.morphemes.size() >= 3);
    }
  }
  CHECK(foundHashi);
}

TEST_CASE("Unit3 case 8: boundary offsets yield empty results",
          "[reading_index]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string input = U"はし";
  CHECK(fx.index.commonPrefixSearch(input, input.size()).empty());
  CHECK(fx.index.commonPrefixSearch(input, input.size() + 1).empty());
  CHECK(fx.index.commonPrefixSearch(U"", 0).empty());
}

TEST_CASE("Unit3 case 9: conjugated reading resolves to 行った",
          "[reading_index]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::vector<jumanpp::ime::MorphemeId> ids =
      fx.index.exactSearch(U"いった");
  REQUIRE_FALSE(ids.empty());
  bool foundItta = false;
  for (const auto id : ids) {
    if (id >= fx.dict.size()) {
      CHECK(id < fx.dict.size());
      continue;
    }
    if (fx.dict.surface(id).str() == jumanpp::ime::toUtf8(U"行った")) {
      foundItta = true;
    }
  }
  CHECK(foundItta);
}

TEST_CASE("Unit3 case 10: build metrics are internally consistent",
          "[reading_index]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const auto& m = fx.index.metrics();
  CHECK(m.duplicateReadingSurface >= 2);
  CHECK(m.rnnMappingFailed == 0);
  CHECK(m.missingReading <= m.totalEntries);
  CHECK(m.emptyReading <= m.totalEntries);
  CHECK(m.unnormalizableReading <= m.totalEntries);
  CHECK(m.rnnMappingFailed <= m.totalEntries);
  CHECK(m.duplicateReadingSurface <= m.totalEntries);
  CHECK(m.distinctReadings <= m.totalEntries);
}

TEST_CASE("Unit3 case 11: exactSearch is consistent with dictionary readings",
          "[reading_index]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::u32string probes[] = {U"はし", U"きょう", U"いった"};
  for (const auto& probe : probes) {
    INFO("probe: " << jumanpp::ime::toUtf8(probe));
    const std::vector<jumanpp::ime::MorphemeId> ids =
        fx.index.exactSearch(probe);
    CHECK_FALSE(ids.empty());
    for (const auto id : ids) {
      if (id >= fx.dict.size()) {
        CHECK(id < fx.dict.size());
        continue;
      }
      CHECK(normalizeReading(fx.dict.reading(id)) == probe);
    }
  }
}

TEST_CASE("Unit3 case 12: null out-parameter is rejected", "[reading_index]") {
  jumanpp::ime::MorphemeDictionary dic;
  CHECK_FALSE(jumanpp::ime::ReadingIndex::build(dic, nullptr).isOk());
}
