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

// Unit 5 tests: RnnScorer::load + buildVocabMap (design §9 data foundation,
// §6.1 rnn_id). 12 behavioral cases (C1–C12) per
// docs/phase2/IMPLPLAN-5-rnn-adapter.md §6. Shared lazy fixture (env + dic +
// scorer + one vocab map); morpheme lookups are scans over
// surface/reading/baseform + at() fields, never id-order assumptions.
#include <catch.hpp>

#include <string>
#include <vector>

#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/rnn_scorer.h"

#include "core/env.h"

namespace {

namespace jime = jumanpp::ime;

// Catch2 v2 runs cases sequentially, so this lazy singleton performs the
// expensive model load + enumeration + vocab map exactly once. The map Status
// is stored but not required: each case asserts its own §6 preconditions, so
// the stub's honest map failure surfaces inside the failing case, not here.
struct SharedFixture {
  jumanpp::core::JumanppEnv env;
  jime::MorphemeDictionary dict;
  jime::RnnScorer scorer;
  jime::RnnVocabStats stats;
  bool envOk = false;
  bool dicOk = false;
  bool loadOk = false;
  jumanpp::Status mapStatus = jumanpp::Status::Ok();

  SharedFixture() {
    envOk = env.loadModel(JUMANPP_IME_TEST_MODEL).isOk();
    if (!envOk) {
      return;
    }
    dicOk = jime::MorphemeDictionary::load(&env, &dict).isOk();
    if (!dicOk) {
      return;
    }
    loadOk = jime::RnnScorer::load(&env, &scorer).isOk();
    if (!loadOk) {
      return;
    }
    mapStatus = scorer.buildVocabMap(&dict, &stats);
  }
};

SharedFixture& shared() {
  static SharedFixture fixture;
  return fixture;
}

bool isSurface(const jime::MorphemeDictionary& dict, size_t i,
               jumanpp::StringPiece text) {
  return dict.surface(i) == text;
}

bool isReading(const jime::MorphemeDictionary& dict, size_t i,
               jumanpp::StringPiece text) {
  return dict.reading(i) == text;
}

bool isBaseform(const jime::MorphemeDictionary& dict, size_t i,
                jumanpp::StringPiece text) {
  return dict.baseform(i) == text;
}

}  // namespace

TEST_CASE("Unit5 case 1: load rejects a null env", "[rnn_scorer]") {
  jime::RnnScorer scorer;
  CHECK_FALSE(jime::RnnScorer::load(nullptr, &scorer).isOk());
}

TEST_CASE("Unit5 case 2: load rejects a default-constructed env",
          "[rnn_scorer]") {
  jumanpp::core::JumanppEnv env;
  jime::RnnScorer scorer;
  CHECK_FALSE(jime::RnnScorer::load(&env, &scorer).isOk());
}

TEST_CASE("Unit5 case 3: header observability", "[rnn_scorer]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);
  CHECK(fx.scorer.layerSize() == 96);
  CHECK(fx.scorer.vocabSize() == 156741);
  CHECK(fx.scorer.maxentOrder() == 3);
  CHECK(fx.scorer.unkId() == 11);
}

TEST_CASE("Unit5 case 4: config observability", "[rnn_scorer]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);
  CHECK(fx.scorer.nceConstant() ==
        Catch::Detail::Approx(5.62844432562).epsilon(1e-5));
  CHECK(fx.scorer.nceBias() ==
        Catch::Detail::Approx(5.62844432562).epsilon(1e-5));
  CHECK(fx.scorer.unkConstantTerm() ==
        Catch::Detail::Approx(-3.4748115191).epsilon(1e-5));
  CHECK(fx.scorer.unkLengthPenalty() ==
        Catch::Detail::Approx(-2.92994951022).epsilon(1e-5));
  CHECK(fx.scorer.eosSymbol() == "</s>");
  CHECK(fx.scorer.unkSymbol() == "<unk>");
  CHECK(fx.scorer.rnnFieldNames() ==
        std::vector<std::string>{"baseform", "pos"});
}

TEST_CASE("Unit5 case 5: unloaded scorer reports zero size", "[rnn_scorer]") {
  jime::RnnScorer scorer;
  CHECK(scorer.layerSize() == 0);
}

TEST_CASE("Unit5 case 6: buildVocabMap rejects bad inputs", "[rnn_scorer]") {
  auto& fx = shared();
  REQUIRE(fx.dicOk);

  jime::RnnScorer unloaded;
  CHECK_FALSE(unloaded.buildVocabMap(&fx.dict).isOk());

  REQUIRE(fx.loadOk);
  CHECK_FALSE(fx.scorer.buildVocabMap(nullptr).isOk());
}

TEST_CASE("Unit5 case 7: same key shares one RNN vocab id", "[rnn_scorer]") {
  auto& fx = shared();
  REQUIRE(fx.dicOk);
  REQUIRE(fx.loadOk);

  // All 今日-surface records (readings きょう ×2 + こんにち ×1) share one
  // baseform+pos key → one id. Provenance (probe8, bit-exact vs stock on
  // kanji input): the vocab word 今日 (baseform 今日) is id 109; the kana
  // word きょう is a DIFFERENT vocab entry (id 4104) reached only by records
  // whose baseform is きょう.
  size_t hits = 0;
  for (size_t i = 0; i < fx.dict.size(); ++i) {
    if (!isBaseform(fx.dict, i, "今日")) continue;
    ++hits;
    CHECK(fx.dict.at(i).rnnId == 109);
  }
  REQUIRE(hits >= 3);
}

TEST_CASE("Unit5 case 8: known morphemes map to their vocab ids",
          "[rnn_scorer]") {
  auto& fx = shared();
  REQUIRE(fx.dicOk);
  REQUIRE(fx.loadOk);

  bool foundIku = false;
  for (size_t i = 0; i < fx.dict.size(); ++i) {
    if (!isSurface(fx.dict, i, "行く")) continue;
    if (!isReading(fx.dict, i, "いく")) continue;
    foundIku = true;
    // probe8: the kanji entry 行く (baseform 行く) is vocab id 78; the kana
    // entry いく (baseform いく) is the different word id 581.
    CHECK(fx.dict.at(i).rnnId == 78);
  }
  REQUIRE(foundIku);

  bool foundIsha = false;
  for (size_t i = 0; i < fx.dict.size(); ++i) {
    if (!isSurface(fx.dict, i, "医者")) continue;
    if (!isReading(fx.dict, i, "いしゃ")) continue;
    foundIsha = true;
    // probe8: 医者 (baseform 医者) is id 2389; the kana word いしゃ is 59415.
    CHECK(fx.dict.at(i).rnnId == 2389);
  }
  REQUIRE(foundIsha);

  bool foundHa = false;
  for (size_t i = 0; i < fx.dict.size(); ++i) {
    if (!isSurface(fx.dict, i, "は")) continue;
    if (!isReading(fx.dict, i, "は")) continue;
    if (fx.dict.at(i).pos != 9) continue;
    foundHa = true;
    CHECK(fx.dict.at(i).rnnId == 5);
  }
  REQUIRE(foundHa);

  bool foundNi = false;
  for (size_t i = 0; i < fx.dict.size(); ++i) {
    if (!isSurface(fx.dict, i, "に")) continue;
    if (!isReading(fx.dict, i, "に")) continue;
    if (fx.dict.at(i).pos != 9) continue;
    foundNi = true;
    CHECK(fx.dict.at(i).rnnId == 4);
  }
  REQUIRE(foundNi);
}

TEST_CASE("Unit5 case 9: vocab stats are internally consistent",
          "[rnn_scorer]") {
  auto& fx = shared();
  REQUIRE(fx.dicOk);
  REQUIRE(fx.loadOk);

  CHECK(fx.stats.total == fx.dict.size());
  CHECK(fx.stats.knownHits + fx.stats.knownMisses == fx.stats.total);
}

TEST_CASE("Unit5 case 10: buildVocabMap is idempotent", "[rnn_scorer]") {
  auto& fx = shared();
  REQUIRE(fx.dicOk);
  REQUIRE(fx.loadOk);

  jime::RnnVocabStats again;
  const auto second = fx.scorer.buildVocabMap(&fx.dict, &again);
  CHECK(second.isOk());

  bool foundIku = false;
  for (size_t i = 0; i < fx.dict.size(); ++i) {
    if (!isSurface(fx.dict, i, "行く")) continue;
    if (!isReading(fx.dict, i, "いく")) continue;
    foundIku = true;
    CHECK(fx.dict.at(i).rnnId == 78);
  }
  REQUIRE(foundIku);

  CHECK(again.total == fx.stats.total);
  CHECK(again.knownHits == fx.stats.knownHits);
  CHECK(again.knownMisses == fx.stats.knownMisses);
}

TEST_CASE("Unit5 case 11: every record is mapped", "[rnn_scorer]") {
  auto& fx = shared();
  REQUIRE(fx.dicOk);
  REQUIRE(fx.loadOk);

  size_t unmapped = 0;
  for (size_t i = 0; i < fx.dict.size(); ++i) {
    if (fx.dict.at(i).rnnId == 0) {
      ++unmapped;
    }
  }
  REQUIRE(unmapped == 0);
}

TEST_CASE("Unit5 case 12: load honors config overrides", "[rnn_scorer]") {
  auto& fx = shared();
  REQUIRE(fx.envOk);

  jime::RnnScorer overrideScorer;
  const jime::RnnLoadConfig cfg{-7.5f, -1.25f, -0.5f};
  REQUIRE(jime::RnnScorer::load(&fx.env, &overrideScorer, cfg).isOk());
  CHECK(overrideScorer.nceConstant() == -7.5f);
  CHECK(overrideScorer.unkConstantTerm() == -1.25f);
  CHECK(overrideScorer.unkLengthPenalty() == -0.5f);
}
