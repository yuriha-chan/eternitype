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

// Unit 13 (Phase 4): ConversionEngine public API (design §13) + §17.4
// engine-level conversion tests. BINDING plan:
// docs/phase4/IMPLPLAN-13-conversion-engine.md — §6 case matrix, §5 live
// ground truth (probe_engine_run.log), §2 settled contracts.
// Every case REQUIRES its load first (live gating, score_compat pattern).
// Pins are limited to E-C1's dictionary-size/penalty echo and E-C12's §11
// penalty contract (3 fragments x default 3.0f x 2.0f). Rankings, exact
// surfaces and score magnitudes are never pinned.
#include "eternitype/engine.h"
#include "eternitype/linear_scorer.h"
#include "eternitype/normalize.h"

#include "catch.hpp"

#include "core/env.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace jime = eternitype;

constexpr float kExpectedOneMoraFactor = 2.0f;  // independent pin of m1591

// Catch2 v2 runs cases sequentially, so this lazy singleton loads the engine
// exactly once (memory-only index: cache_path == "").
struct SharedFixture {
  jime::ConversionEngine eng;
  bool loaded = false;

  SharedFixture() {
    const jime::ModelConfig config{ETERNITYPE_TEST_MODEL, "", 3.0f};
    loaded = jime::ConversionEngine::load(config, &eng).isOk();
  }

  const jime::ConversionEngine& engine() const { return eng; }
};

SharedFixture& shared() {
  static SharedFixture fixture;
  return fixture;
}

// §17.4 auto-check (design line 698, 完全一致モードの自動検証) through the
// public API only: ids stay inside the unknown.h id space, normalized readings
// concatenate to the normalized input, surfaces concatenate to the candidate
// surface.
void checkCandidates(const jime::ConversionEngine& eng, std::string_view raw,
                     const std::vector<jime::Candidate>& cands) {
  const std::u32string norm = jime::normalize(raw);
  for (const auto& c : cands) {
    std::u32string readings;
    std::string surfaces;
    for (jime::MorphemeId id : c.morphemes) {
      REQUIRE(id < eng.dictionarySize() + norm.size());
      readings += eng.readingOf(raw, id);
      surfaces += eng.surfaceOf(raw, id);
    }
    REQUIRE(readings == norm);
    REQUIRE(surfaces == c.surface);
  }
}

// Exact field-by-field equality (plain ==, no Approx): two Engine instances
// configured identically must produce bit-identical candidate lists.
void checkSameCandidates(const std::vector<jime::Candidate>& actual,
                         const std::vector<jime::Candidate>& expected) {
  REQUIRE(actual.size() == expected.size());
  for (size_t i = 0; i < actual.size(); ++i) {
    INFO("candidate " << i << " of " << actual.size());
    CHECK(actual[i].surface == expected[i].surface);
    CHECK(actual[i].morphemes == expected[i].morphemes);
    CHECK(actual[i].score == expected[i].score);
    CHECK(actual[i].rnn_score == expected[i].rnn_score);
    CHECK(actual[i].linear_score == expected[i].linear_score);
    CHECK(actual[i].local_score == expected[i].local_score);
  }
}

bool allDictionaryIds(const jime::ConversionEngine& eng,
                      const jime::Candidate& c) {
  if (c.morphemes.empty()) {
    return false;
  }
  for (jime::MorphemeId id : c.morphemes) {
    if (id >= eng.dictionarySize()) {
      return false;
    }
  }
  return true;
}

// Unit 17: the re-rank mixture, left-to-right as IMPLPLAN-17 §2.4. Used to
// compare Candidate.score against the candidate's persisted field values.
float expectedScore(const jime::Candidate& c,
                    const jime::ConversionOptions& options) {
  return options.rnn_weight * c.rnn_score +
         options.linear_weight * c.linear_score +
         options.local_weight * c.local_score;
}

// Unit 17 E-C21: a second, case-local env+dict+LinearScorer so the engine's
// linear relay can be checked against the live scorer on the same ids. Lazy:
// the extra model load is paid only when E-C21 executes.
struct DirectLinearFixture {
  jumanpp::core::JumanppEnv env;
  jime::MorphemeDictionary dict;
  jime::LinearScorer scorer;
  bool ok = false;

  DirectLinearFixture() {
    ok = env.loadModel(ETERNITYPE_TEST_MODEL).isOk() &&
         jime::MorphemeDictionary::load(&env, &dict).isOk() &&
         jime::LinearScorer::load(&env, &dict, &scorer).isOk();
  }
};

DirectLinearFixture& directLinear() {
  static DirectLinearFixture fixture;
  return fixture;
}

}  // namespace

TEST_CASE("Unit13 case 1: live fixture integrity", "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  CHECK(eng.dictionarySize() == 1778692u);
  CHECK(eng.unknownPenalty() == 3.0f);
}

TEST_CASE("Unit13 case 2: nonexistent model path is a non-Ok load",
          "[engine]") {
  jime::ConversionEngine eng;
  jime::ModelConfig config;
  config.model_path = "/nonexistent.jppmdl";

  const jumanpp::Status status = jime::ConversionEngine::load(config, &eng);
  REQUIRE_FALSE(status.isOk());
}

TEST_CASE("Unit13 case 3: empty model path is a non-Ok load", "[engine]") {
  jime::ConversionEngine eng;
  jime::ModelConfig config;
  config.model_path = "";

  const jumanpp::Status status = jime::ConversionEngine::load(config, &eng);
  REQUIRE_FALSE(status.isOk());
}

TEST_CASE("Unit13 case 4: cache round-trip rebuilds once and then hits",
          "[engine]") {
  const std::string cachePath = "/tmp/opencode/jppime_engine_test_cache.ridx";
  std::filesystem::create_directories(
      std::filesystem::path(cachePath).parent_path());
  std::error_code ignored;
  std::filesystem::remove(cachePath, ignored);

  const jime::ModelConfig config{ETERNITYPE_TEST_MODEL, cachePath, 3.0f};

  jime::ConversionEngine a;
  REQUIRE(jime::ConversionEngine::load(config, &a).isOk());
  REQUIRE(std::filesystem::exists(cachePath));

  const std::filesystem::file_time_type builtAt =
      std::filesystem::last_write_time(cachePath);

  jime::ConversionEngine b;
  REQUIRE(jime::ConversionEngine::load(config, &b).isOk());
  // A cache HIT must serve the file without rebuilding/rewriting it.
  REQUIRE(std::filesystem::last_write_time(cachePath) == builtAt);

  const jime::ConversionOptions options;
  const std::vector<jime::Candidate> fromA =
      a.convert("きょうはいしゃにいく", options);
  const std::vector<jime::Candidate> fromB =
      b.convert("きょうはいしゃにいく", options);
  REQUIRE(!fromA.empty());
  checkSameCandidates(fromA, fromB);
  CHECK(b.unknownPenalty() == 3.0f);
}

TEST_CASE("Unit13 case 5: はし yields distinct-surface candidates", "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const jime::ConversionOptions options;
  const std::vector<jime::Candidate> cands = eng.convert("はし", options);

  REQUIRE(cands.size() >= 1);
  CHECK(cands.size() <= options.nbest);
  checkCandidates(eng, "はし", cands);
  for (size_t i = 0; i < cands.size(); ++i) {
    for (size_t j = i + 1; j < cands.size(); ++j) {
      INFO("surfaces at " << i << " and " << j);
      CHECK(cands[i].surface != cands[j].surface);
    }
  }
}

TEST_CASE("Unit13 case 6: きょうはいしゃにいく has a dictionary-only parse",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const jime::ConversionOptions options;
  const std::vector<jime::Candidate> cands =
      eng.convert("きょうはいしゃにいく", options);

  REQUIRE(cands.size() >= 1);
  checkCandidates(eng, "きょうはいしゃにいく", cands);

  bool found = false;
  for (const auto& c : cands) {
    found = found || allDictionaryIds(eng, c);
  }
  CHECK(found);
}

TEST_CASE("Unit13 case 7: ほんをよんだ converts", "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const jime::ConversionOptions options;
  const std::vector<jime::Candidate> cands = eng.convert("ほんをよんだ", options);

  REQUIRE(cands.size() >= 1);
  checkCandidates(eng, "ほんをよんだ", cands);
}

TEST_CASE("Unit13 case 8: にわにはにわにわとりがいる converts", "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const jime::ConversionOptions options;
  const std::vector<jime::Candidate> cands =
      eng.convert("にわにはにわにわとりがいる", options);

  REQUIRE(cands.size() >= 1);
  CHECK(cands.size() <= options.nbest);
  checkCandidates(eng, "にわにはにわにわとりがいる", cands);
}

TEST_CASE("Unit13 case 9: とうきょうだいがく converts", "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const jime::ConversionOptions options;
  const std::vector<jime::Candidate> cands =
      eng.convert("とうきょうだいがく", options);

  REQUIRE(cands.size() >= 1);
  checkCandidates(eng, "とうきょうだいがく", cands);
}

TEST_CASE("Unit13 case 10: raw katakana is normalized internally", "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const jime::ConversionOptions options;
  const std::vector<jime::Candidate> cands =
      eng.convert("コンピューター", options);

  REQUIRE(cands.size() >= 1);
  checkCandidates(eng, "コンピューター", cands);

  bool found = false;
  for (const auto& c : cands) {
    found = found || allDictionaryIds(eng, c);
  }
  CHECK(found);
}

TEST_CASE("Unit13 case 11: てすとようみとうろくご is dictionary covered",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const jime::ConversionOptions options;
  const std::vector<jime::Candidate> cands =
      eng.convert("てすとようみとうろくご", options);

  REQUIRE(cands.size() >= 1);
  checkCandidates(eng, "てすとようみとうろくご", cands);
}

TEST_CASE("Unit13 case 12: no-match input falls back to one synthetic candidate",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const std::string raw = "\xdb\xb0\xdb\xb0\xdb\xb0";
  const jime::ConversionOptions options;
  const std::vector<jime::Candidate> cands = eng.convert(raw, options);

  REQUIRE(cands.size() == 1);
  const jime::Candidate& c = cands[0];
  REQUIRE(c.morphemes.size() == 3);
  for (jime::MorphemeId id : c.morphemes) {
    CHECK(id >= eng.dictionarySize());
  }
  CHECK(c.surface == jime::toUtf8(jime::normalize(raw)));
  // §11 penalty contract at the default ModelConfig value: 3 fragments x 3.0f x 2.0f.
  CHECK(c.local_score == -18.0f);
}

TEST_CASE("Unit13 case 13: empty input yields one empty candidate", "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const jime::ConversionOptions options;
  const std::vector<jime::Candidate> cands = eng.convert("", options);

  REQUIRE(cands.size() == 1);
  CHECK(cands[0].surface.empty());
  CHECK(cands[0].morphemes.empty());
}

TEST_CASE("Unit13 case 14: conversions are independent and repeatable",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const jime::ConversionOptions options;

  const std::vector<jime::Candidate> first =
      eng.convert("きょうはいしゃにいく", options);
  REQUIRE(!first.empty());
  const std::vector<jime::Candidate> between = eng.convert("はし", options);
  CHECK(!between.empty());
  const std::vector<jime::Candidate> second =
      eng.convert("きょうはいしゃにいく", options);

  checkSameCandidates(first, second);
}

TEST_CASE("Unit13 case 15: options govern candidate count", "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();

  jime::ConversionOptions three;
  three.nbest = 3;
  const std::vector<jime::Candidate> threeCands = eng.convert("はし", three);
  CHECK(threeCands.size() >= 1);
  CHECK(threeCands.size() <= 3);

  jime::ConversionOptions single;
  single.nbest = 1;
  single.beam_width = 1;
  CHECK(eng.convert("はし", single).size() == 1);

  jime::ConversionOptions noNbest;
  noNbest.nbest = 0;
  CHECK(eng.convert("はし", noNbest).empty());

  jime::ConversionOptions noBeam;
  noBeam.beam_width = 0;
  CHECK(eng.convert("はし", noBeam).empty());
}

TEST_CASE("Unit13 case 16: invalid UTF-8 is a total function", "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const std::string raw = "\xff\xfe\x80";
  const jime::ConversionOptions options;
  const std::vector<jime::Candidate> cands = eng.convert(raw, options);

  REQUIRE(cands.size() == 1);
  checkCandidates(eng, raw, cands);
}

TEST_CASE("Unit13 case 17: id-resolution defensive contract", "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const std::string raw = "はし";
  const size_t past = eng.dictionarySize() + jime::normalize(raw).size();
  const jime::MorphemeId pastId = static_cast<jime::MorphemeId>(past);

  CHECK(eng.surfaceOf(raw, pastId).empty());
  CHECK(eng.readingOf(raw, pastId).empty());
  // Dictionary ids ignore rawReading entirely.
  CHECK_FALSE(eng.surfaceOf("", 0).empty());
}

TEST_CASE("Unit16 case E-Q1: the engine echoes the default stem penalty",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  CHECK(eng.stemPenalty() == 3.0f);
  CHECK(eng.unknownPenalty() == 3.0f);
}

TEST_CASE("Unit16 case E-Q2: a dictionary stem candidate carries the stem "
          "penalty",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::ConversionOptions options;
  options.nbest = 1000;
  const std::vector<jime::Candidate> cands = eng.convert("はし", options);
  REQUIRE(!cands.empty());

  bool foundStemPenalty = false;
  for (const jime::Candidate& c : cands) {
    if (!allDictionaryIds(eng, c)) {
      continue;
    }
    if (c.local_score == -eng.stemPenalty()) {
      foundStemPenalty = true;
    }
  }
  CHECK(foundStemPenalty);

  for (const jime::Candidate& c : cands) {
    CHECK(c.local_score <= 0.0f);
  }
}

// Unit 20 (IMPLPLAN-20 §1): the production defaults are now the measured
// C-stock mixture; the "A configuration" (alpha 1, beta 0) stays reachable and
// beta 0 still skips the re-rank entirely.
TEST_CASE("Unit17 case E-C18: beta 0 skips the re-rank; defaults are C-stock",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  const jime::ConversionOptions defaultOptions;
  const jime::ConversionOptions explicitCStock{64, 10, jime::kStockRnnWeight,
                                               1.0f, 1.0f};
  const jime::ConversionOptions explicitBetaZero{64, 10, 1.0f, 0.0f, 1.0f};

  const char* inputs[] = {"きょうはいしゃにいく", "はし"};
  for (const char* input : inputs) {
    INFO("input " << input);
    const std::vector<jime::Candidate> defaults =
        eng.convert(input, defaultOptions);
    const std::vector<jime::Candidate> cStock =
        eng.convert(input, explicitCStock);
    const std::vector<jime::Candidate> explicitZero =
        eng.convert(input, explicitBetaZero);

    REQUIRE(!defaults.empty());
    REQUIRE(!explicitZero.empty());
    // The defaults are the C-stock mixture (IMPLPLAN-20 §1).
    checkSameCandidates(defaults, cStock);
    // beta 0 leaves the linear term out of score and out of the fields.
    for (const jime::Candidate& c : explicitZero) {
      CHECK(c.linear_score == 0.0f);
      CHECK(c.score == expectedScore(c, explicitBetaZero));
    }
  }
}

TEST_CASE("Unit17 case E-C19: beta re-rank folds the linear score into score",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::ConversionOptions options;
  options.linear_weight = 0.5f;
  const std::vector<jime::Candidate> cands =
      eng.convert("きょうはいしゃにいく", options);
  REQUIRE(!cands.empty());

  for (size_t i = 0; i < cands.size(); ++i) {
    INFO("candidate " << i);
    const jime::Candidate& c = cands[i];
    CHECK(std::isfinite(c.score));
    CHECK(std::isfinite(c.rnn_score));
    CHECK(std::isfinite(c.linear_score));
    CHECK(std::isfinite(c.local_score));
    CHECK(c.score ==
          Catch::Detail::Approx(expectedScore(c, options)).epsilon(1e-4f));
  }

  bool anyAllDictionary = false;
  for (const jime::Candidate& c : cands) {
    if (!allDictionaryIds(eng, c)) {
      continue;
    }
    anyAllDictionary = true;
    INFO("surface " << c.surface);
    REQUIRE(c.linear_score != 0.0f);
  }
  CHECK(anyAllDictionary);
}

TEST_CASE("Unit17 case E-C20: beta re-rank output is score-descending",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::ConversionOptions options;
  options.linear_weight = 0.5f;

  const char* inputs[] = {"きょうはいしゃにいく", "はし"};
  for (const char* input : inputs) {
    INFO("input " << input);
    const std::vector<jime::Candidate> cands = eng.convert(input, options);
    REQUIRE(!cands.empty());
    for (size_t i = 0; i + 1 < cands.size(); ++i) {
      INFO("adjacent pair " << i);
      CHECK(cands[i].score >= cands[i + 1].score);
    }
  }
}

TEST_CASE("Unit17 case E-C21: engine linear scores relay the live scorer",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::ConversionOptions options;
  options.linear_weight = 0.5f;
  const std::vector<jime::Candidate> cands =
      eng.convert("きょうはいしゃにいく", options);
  REQUIRE(!cands.empty());

  DirectLinearFixture& direct = directLinear();
  REQUIRE(direct.ok);

  size_t scorable = 0;
  for (const jime::Candidate& c : cands) {
    INFO("candidate surface " << c.surface);
    jime::LinearScores linear;
    const jumanpp::StringPiece surface{c.surface.data(), c.surface.size()};
    if (direct.scorer.scoreSequence(surface, c.morphemes, &linear)) {
      ++scorable;
      REQUIRE(c.linear_score ==
              Catch::Detail::Approx(linear.total).epsilon(1e-5f));
    } else {
      REQUIRE(c.linear_score == 0.0f);
    }
  }
  CHECK(scorable >= 1);
}

TEST_CASE("Unit17 case E-C22: a synthetic candidate stays un-scorable",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::ConversionOptions options;
  options.linear_weight = 0.5f;
  const std::string raw = "\xdb\xb0\xdb\xb0\xdb\xb0";
  const std::vector<jime::Candidate> cands = eng.convert(raw, options);

  REQUIRE(cands.size() == 1);
  const jime::Candidate& c = cands[0];
  CHECK(c.linear_score == 0.0f);
  CHECK(std::isfinite(c.score));
  CHECK(c.score ==
        Catch::Detail::Approx(options.rnn_weight * c.rnn_score +
                              options.local_weight * c.local_score)
            .epsilon(1e-4f));
}

TEST_CASE("Unit17 case E-C23: re-rank preserves the auto-check invariants",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::ConversionOptions options;
  options.linear_weight = 0.5f;

  const char* inputs[] = {"きょうはいしゃにいく", "コンピューター"};
  for (const char* input : inputs) {
    INFO("input " << input);
    const std::vector<jime::Candidate> cands = eng.convert(input, options);
    REQUIRE(!cands.empty());
    checkCandidates(eng, input, cands);
  }
}

TEST_CASE("Unit17 case E-C24: empty input and degenerate guards survive",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::ConversionOptions options;
  options.linear_weight = 0.5f;

  const std::vector<jime::Candidate> empty = eng.convert("", options);
  REQUIRE(empty.size() == 1);
  CHECK(empty[0].surface.empty());
  CHECK(empty[0].morphemes.empty());
  CHECK(std::isfinite(empty[0].score));
  CHECK(std::isfinite(empty[0].linear_score));

  jime::ConversionOptions noBeam = options;
  noBeam.beam_width = 0;
  CHECK(eng.convert("はし", noBeam).empty());

  jime::ConversionOptions noNbest = options;
  noNbest.nbest = 0;
  CHECK(eng.convert("はし", noNbest).empty());
}

TEST_CASE("Unit17 case E-C25: re-rank is deterministic; ties keep decode order",
          "[engine]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::ConversionOptions beta;
  beta.linear_weight = 0.5f;
  const jime::ConversionOptions betaZero;

  const std::vector<jime::Candidate> first = eng.convert("はし", beta);
  const std::vector<jime::Candidate> second = eng.convert("はし", beta);
  const std::vector<jime::Candidate> plain = eng.convert("はし", betaZero);

  REQUIRE(!first.empty());
  REQUIRE(!plain.empty());
  checkSameCandidates(first, second);

  std::vector<std::string> betaSurfaces;
  for (const jime::Candidate& c : first) {
    betaSurfaces.push_back(c.surface);
  }
  std::vector<std::string> plainSurfaces;
  for (const jime::Candidate& c : plain) {
    plainSurfaces.push_back(c.surface);
  }
  std::sort(betaSurfaces.begin(), betaSurfaces.end());
  std::sort(plainSurfaces.begin(), plainSurfaces.end());
  CHECK(betaSurfaces == plainSurfaces);

  auto decodeRank = [&plain](const std::string& surface) -> size_t {
    for (size_t i = 0; i < plain.size(); ++i) {
      if (plain[i].surface == surface) {
        return i;
      }
    }
    return plain.size();
  };

  for (size_t i = 0; i + 1 < first.size(); ++i) {
    if (first[i].score != first[i + 1].score) {
      continue;
    }
    INFO("tied adjacent pair " << i);
    CHECK(decodeRank(first[i].surface) < decodeRank(first[i + 1].surface));
  }
}
