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

#include "eternitype/bad_reading.h"
#include "eternitype/morphemes.h"
#include "eternitype/normalize.h"
#include "eternitype/reading_index.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "core/env.h"

namespace {

struct SharedFixture {
  jumanpp::core::JumanppEnv env;
  eternitype::MorphemeDictionary dict;
  eternitype::ReadingIndex index;
  bool ok = false;

  SharedFixture() {
    if (!env.loadModel(ETERNITYPE_TEST_MODEL).isOk()) {
      return;
    }
    if (!eternitype::MorphemeDictionary::load(&env, &dict).isOk()) {
      return;
    }
    ok = eternitype::ReadingIndex::build(dict, &index).isOk();
  }
};

const SharedFixture& shared() {
  static const SharedFixture fixture;
  return fixture;
}

std::u32string normalizeReading(jumanpp::StringPiece reading) {
  return eternitype::normalize(
      std::string_view{reading.data(), reading.size()});
}

bool pieceEquals(jumanpp::StringPiece view, std::string_view text) {
  return view.size() == text.size() &&
         (text.empty() ||
          std::memcmp(view.data(), text.data(), text.size()) == 0);
}

jumanpp::StringPiece piece(std::string_view text) {
  return jumanpp::StringPiece{text.data(), text.size()};
}

std::vector<eternitype::MorphemeId> liveIds(const SharedFixture& fx,
                                            std::string_view surface,
                                            std::string_view reading) {
  std::vector<eternitype::MorphemeId> ids;
  for (size_t i = 0; i < fx.dict.size(); ++i) {
    if (!pieceEquals(fx.dict.surface(i), surface)) {
      continue;
    }
    if (!pieceEquals(fx.dict.reading(i), reading)) {
      continue;
    }
    ids.push_back(static_cast<eternitype::MorphemeId>(i));
  }
  return ids;
}

bool isBadRecord(const SharedFixture& fx,
                 const eternitype::BadReadingFilter& filter,
                 eternitype::MorphemeId id) {
  return filter.isBad(fx.dict.surface(id), fx.dict.reading(id),
                      fx.dict.autogenMarkerOf(id));
}

struct Pair {
  const char* surface;
  const char* reading;
};

// The complete base-union enumeration of probe_badreading2_run.log (8 ids),
// selected live by (surface, reading) rather than by pinned id.
const Pair kBaseUnionPairs[] = {
    {"豆油", "ご"},
    {"凛！", "りん"},
    {"目翳", "ひ"},
    {"２−３木", "き"},
    {"桜（もも）ｍｉｎｔ’ｓ", "ももミンツ"},
    {"操−ｍｉｓａｏ", "みさお"},
    {"Ｚ薬", "やく"},
    {"輝−Ａｋｉｒａ−", "アキラ"},
};

}  // namespace

TEST_CASE("Unit3 case 1: empty dictionary yields an empty index",
          "[reading_index]") {
  eternitype::ReadingIndex idx;
  REQUIRE(eternitype::ReadingIndex::build(eternitype::MorphemeDictionary{},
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
  const std::vector<eternitype::MorphemeId> ids =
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
  const std::vector<eternitype::MorphemeId> ids =
      fx.index.exactSearch(U"いった");
  REQUIRE_FALSE(ids.empty());
  bool foundItta = false;
  for (const auto id : ids) {
    if (id >= fx.dict.size()) {
      CHECK(id < fx.dict.size());
      continue;
    }
    if (fx.dict.surface(id).str() == eternitype::toUtf8(U"行った")) {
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
    INFO("probe: " << eternitype::toUtf8(probe));
    const std::vector<eternitype::MorphemeId> ids =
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
  eternitype::MorphemeDictionary dic;
  CHECK_FALSE(eternitype::ReadingIndex::build(dic, nullptr).isOk());
}

TEST_CASE("R-B1 union-flagged records are bad readings",
          "[reading_index][bad_reading]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  eternitype::BadReadingFilter filter;
  REQUIRE(eternitype::BadReadingFilter::build(fx.dict, &filter).isOk());

  const Pair flaggedPairs[] = {
      {"豆油", "ご"},
      {"凛！", "りん"},
      {"目翳", "ひ"},
      {"２−３木", "き"},
      {"桜（もも）ｍｉｎｔ’ｓ", "ももミンツ"},
      {"操−ｍｉｓａｏ", "みさお"},
      {"Ｚ薬", "やく"},
      {"輝−Ａｋｉｒａ−", "アキラ"},
      {"ＥＬＬＥ", "エル"},
      {"Ｓ", "しょうわ"},
      {"ＡＫＩＲＡ", "あきら"},
      {"Ｐｉ", "ぴ"},
  };
  for (const Pair& pair : flaggedPairs) {
    INFO("pair: " << pair.surface << ":" << pair.reading);
    const auto ids = liveIds(fx, pair.surface, pair.reading);
    REQUIRE_FALSE(ids.empty());
    bool allFlagged = true;
    for (const auto id : ids) {
      allFlagged = allFlagged && isBadRecord(fx, filter, id);
    }
    CHECK(allFlagged);
  }
}

TEST_CASE("R-B2 legitimately read records are not bad readings",
          "[reading_index][bad_reading]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  eternitype::BadReadingFilter filter;
  REQUIRE(eternitype::BadReadingFilter::build(fx.dict, &filter).isOk());

  const Pair keptPairs[] = {
      {"山毛欅", "ぶな"},
      {"飯匙倩", "はぶ"},
      {"蝦虎魚", "はぜ"},
      {"胡頽子", "ぐみ"},
      {"木", "き"},
      {"東京大学", "とうきょうだいがく"},
      {"ASEAN", "あせあん"},
      {"NAFTA", "なふた"},
      {"ｋＨｚ", "きろへるつ"},
      {"Ｔｈｅ．．．", "ザ"},
  };
  for (const Pair& pair : keptPairs) {
    INFO("pair: " << pair.surface << ":" << pair.reading);
    const auto ids = liveIds(fx, pair.surface, pair.reading);
    bool kept = true;
    if (ids.empty()) {
      kept = !filter.isBad(piece(pair.surface), piece(pair.reading), false);
    } else {
      for (const auto id : ids) {
        kept = kept && !isBadRecord(fx, filter, id);
      }
    }
    CHECK(kept);
  }
}

TEST_CASE("R-B3 build reports the Stage-C exclusion counts",
          "[reading_index][bad_reading]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const auto& metrics = fx.index.metrics();
  CHECK(metrics.badReadingFiltered == 84735u);
  CHECK(metrics.distinctReadings == 1068847u);
  CHECK(metrics.totalEntries == 1778692u);
}

TEST_CASE("R-B4 flagged records never enter the reading trie",
          "[reading_index][bad_reading]") {
  const auto& fx = shared();
  REQUIRE(fx.ok);

  std::vector<eternitype::MorphemeId> flaggedIds;
  for (const Pair& pair : kBaseUnionPairs) {
    INFO("pair: " << pair.surface << ":" << pair.reading);
    const auto ids = liveIds(fx, pair.surface, pair.reading);
    REQUIRE_FALSE(ids.empty());
    flaggedIds.insert(flaggedIds.end(), ids.begin(), ids.end());
  }
  REQUIRE(flaggedIds.size() == 8u);

  for (const auto id : flaggedIds) {
    INFO("flagged id: " << id);
    REQUIRE(id < fx.dict.size());
    const std::u32string reading = normalizeReading(fx.dict.reading(id));
    const auto hits = fx.index.exactSearch(reading);
    CHECK(std::find(hits.begin(), hits.end(), id) == hits.end());
  }
}
