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

// Unit 2 tests: Morpheme struct + dictionary enumeration (§6.1).
// RED phase: TEST_CASEs are added by the RED delegate per
// docs/phase1/IMPLPLAN-2-morphemes.md §6. This file currently holds the
// includes only so the target builds.
#include <catch.hpp>

#include "jumanpp_ime/morphemes.h"

#include <vector>

#include "core/env.h"

TEST_CASE("Unit2 case 1: model and dictionary load succeed", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(env.loadModel(JUMANPP_IME_TEST_MODEL).isOk());
  jumanpp::ime::MorphemeDictionary dict;
  REQUIRE(jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());
}

TEST_CASE("Unit2 case 2: dictionary scale sanity", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(env.loadModel(JUMANPP_IME_TEST_MODEL).isOk());
  jumanpp::ime::MorphemeDictionary dict;
  REQUIRE(jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());
  CHECK(dict.size() > 50000);
}

TEST_CASE("Unit2 case 3: 医者 fields and id equals scan index", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(env.loadModel(JUMANPP_IME_TEST_MODEL).isOk());
  jumanpp::ime::MorphemeDictionary dict;
  REQUIRE(jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());

  bool found = false;
  for (size_t i = 0; i < dict.size(); ++i) {
    if (dict.surface(i) == jumanpp::StringPiece("医者")) {
      found = true;
      CHECK(dict.reading(i) == jumanpp::StringPiece("いしゃ"));
      CHECK(dict.baseform(i) == jumanpp::StringPiece("医者"));
      const auto& m = dict.at(i);
      CHECK(m.pos == 6);
      CHECK(m.subpos == 1);
      CHECK(m.conjType == 0);
      CHECK(m.conjForm == 0);
      CHECK(m.id == i);
      break;
    }
  }
  REQUIRE(found);
}

TEST_CASE("Unit2 case 4: 今日 reading きょう nouns", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(env.loadModel(JUMANPP_IME_TEST_MODEL).isOk());
  jumanpp::ime::MorphemeDictionary dict;
  REQUIRE(jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());

  bool found = false;
  for (size_t i = 0; i < dict.size(); ++i) {
    if (dict.surface(i) != jumanpp::StringPiece("今日")) continue;
    if (dict.reading(i) != jumanpp::StringPiece("きょう")) continue;
    if (dict.baseform(i) != jumanpp::StringPiece("今日")) continue;
    const auto& m = dict.at(i);
    if (m.pos == 6 && m.subpos == 10) {
      found = true;
      break;
    }
  }
  REQUIRE(found);
}

TEST_CASE("Unit2 case 5: 行った reading いった", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(env.loadModel(JUMANPP_IME_TEST_MODEL).isOk());
  jumanpp::ime::MorphemeDictionary dict;
  REQUIRE(jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());

  bool found = false;
  for (size_t i = 0; i < dict.size(); ++i) {
    if (dict.surface(i) != jumanpp::StringPiece("行った")) continue;
    if (dict.reading(i) != jumanpp::StringPiece("いった")) continue;
    if (dict.baseform(i) != jumanpp::StringPiece("行く")) continue;
    const auto& m = dict.at(i);
    if (m.pos == 2 && m.conjType == 3 && m.conjForm == 10) {
      found = true;
      break;
    }
  }
  REQUIRE(found);
}

TEST_CASE("Unit2 case 6: 読んだ reading よんだ", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(env.loadModel(JUMANPP_IME_TEST_MODEL).isOk());
  jumanpp::ime::MorphemeDictionary dict;
  REQUIRE(jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());

  bool found = false;
  for (size_t i = 0; i < dict.size(); ++i) {
    if (dict.surface(i) != jumanpp::StringPiece("読んだ")) continue;
    found = true;
    CHECK(dict.reading(i) == jumanpp::StringPiece("よんだ"));
    CHECK(dict.baseform(i) == jumanpp::StringPiece("読む"));
    const auto& m = dict.at(i);
    CHECK(m.pos == 2);
    CHECK(m.conjType == 9);
    CHECK(m.conjForm == 10);
    break;
  }
  REQUIRE(found);
}

TEST_CASE("Unit2 case 7: はし homophones and verbs", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(env.loadModel(JUMANPP_IME_TEST_MODEL).isOk());
  jumanpp::ime::MorphemeDictionary dict;
  REQUIRE(jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());

  size_t homophones = 0;
  bool hasVerb = false;
  for (size_t i = 0; i < dict.size(); ++i) {
    if (dict.reading(i) != jumanpp::StringPiece("はし")) continue;
    const auto s = dict.surface(i);
    if (s == jumanpp::StringPiece("橋") || s == jumanpp::StringPiece("端") ||
        s == jumanpp::StringPiece("箸")) {
      ++homophones;
      const auto& m = dict.at(i);
      CHECK(m.pos == 6);
      CHECK(m.subpos == 1);
      CHECK(m.conjType == 0);
      CHECK(m.conjForm == 0);
    }
    if (dict.at(i).pos == 2) {
      hasVerb = true;
    }
  }
  REQUIRE(homophones >= 3);
  REQUIRE(hasVerb);
}

TEST_CASE("Unit2 case 8: 今日 has multiple readings", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(env.loadModel(JUMANPP_IME_TEST_MODEL).isOk());
  jumanpp::ime::MorphemeDictionary dict;
  REQUIRE(jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());

  std::vector<size_t> indexes;
  bool hasKyou = false;
  bool hasKonnichi = false;
  for (size_t i = 0; i < dict.size(); ++i) {
    if (dict.surface(i) != jumanpp::StringPiece("今日")) continue;
    indexes.push_back(i);
    if (dict.reading(i) == jumanpp::StringPiece("きょう")) hasKyou = true;
    if (dict.reading(i) == jumanpp::StringPiece("こんにち")) hasKonnichi = true;
  }
  REQUIRE(indexes.size() >= 2);
  REQUIRE(hasKyou);
  REQUIRE(hasKonnichi);

  std::vector<bool> seenIds(dict.size(), false);
  size_t duplicateIds = 0;
  for (size_t idx : indexes) {
    const auto id = dict.at(idx).id;
    if (id < seenIds.size() && !seenIds[id]) {
      seenIds[id] = true;
    } else {
      ++duplicateIds;
    }
  }
  CHECK(duplicateIds == 0);
}

TEST_CASE("Unit2 case 9: all surfaces non-empty", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(env.loadModel(JUMANPP_IME_TEST_MODEL).isOk());
  jumanpp::ime::MorphemeDictionary dict;
  REQUIRE(jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());

  REQUIRE(dict.size() > 50000);
  size_t emptySurfaces = 0;
  for (size_t i = 0; i < dict.size(); ++i) {
    if (dict.surface(i).empty()) ++emptySurfaces;
  }
  CHECK(emptySurfaces == 0);
}

TEST_CASE("Unit2 case 10: rnnId and isUnknown sentinels", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(env.loadModel(JUMANPP_IME_TEST_MODEL).isOk());
  jumanpp::ime::MorphemeDictionary dict;
  REQUIRE(jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());

  REQUIRE(dict.size() > 50000);
  size_t violations = 0;
  for (size_t i = 0; i < dict.size(); ++i) {
    const auto& m = dict.at(i);
    if (m.rnnId != 0 || m.isUnknown) ++violations;
  }
  CHECK(violations == 0);
}

TEST_CASE("Unit2 case 11: ids and at() are consistent", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(env.loadModel(JUMANPP_IME_TEST_MODEL).isOk());
  jumanpp::ime::MorphemeDictionary dict;
  REQUIRE(jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());

  REQUIRE(dict.size() > 50000);
  std::vector<bool> seen(dict.size(), false);
  size_t emptySurfaces = 0;
  size_t outOfRange = 0;
  size_t duplicateIds = 0;
  for (size_t i = 0; i < dict.size(); ++i) {
    const auto& m = dict.at(i);
    if (dict.surface(i).empty()) ++emptySurfaces;
    if (m.id >= dict.size()) {
      ++outOfRange;
    } else if (seen[m.id]) {
      ++duplicateIds;
    } else {
      seen[m.id] = true;
    }
  }
  CHECK(emptySurfaces == 0);
  CHECK(outOfRange == 0);
  CHECK(duplicateIds == 0);
}

TEST_CASE("Unit2 case 12: load fails for a bogus model path", "[morphemes]") {
  jumanpp::core::JumanppEnv env;
  REQUIRE(!env.loadModel("/nonexistent/jumanpp_ime_bogus_model.jppmdl").isOk());
  jumanpp::ime::MorphemeDictionary dict;
  CHECK(!jumanpp::ime::MorphemeDictionary::load(&env, &dict).isOk());
}
