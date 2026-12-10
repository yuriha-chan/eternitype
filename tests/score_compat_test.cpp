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

// Unit 7 (Phase 2): §17.2 score-compatibility gate.
// BINDING plan: docs/phase2/IMPLPLAN-7-score-compat-gate.md
// For each gate input, the stock analyzer's top-1 morpheme sequence
// (jumandic::JumanppExec = the shipped binary's code path, conf.in flags)
// must rescore identically through OUR public adapter chain
// (RnnScorer::initialState/step/finish), matching nodes by raw entryData
// row equality via our own ReadingIndex lookup path.
// Test-only unit: no production code changes (see plan §2.1).
#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/normalize.h"
#include "jumanpp_ime/reading_index.h"
#include "jumanpp_ime/rnn_scorer.h"

#include "catch.hpp"

#include "core/analysis/analysis_result.h"
#include "core/analysis/analyzer_impl.h"
#include "core/env.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumanpp_args.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace {

namespace jime = jumanpp::ime;
namespace jana = jumanpp::core::analysis;

constexpr float kScoreTol = 1e-4f;

// Catch2 v2 runs cases sequentially, so this lazy singleton loads the model
// and builds every shared component exactly once. Order and config mirror
// probe10 (§2.9): env + dic + scorer.load + buildVocabMap + index.build +
// JumanppExec.init with jumandic.conf.in values verbatim.
struct SharedFixture {
  jumanpp::core::JumanppEnv env;
  jime::MorphemeDictionary dict;
  jime::RnnScorer scorer;
  jime::ReadingIndex index;
  jumanpp::jumandic::JumanppExec exec;
  jime::RnnVocabStats stats;

  bool envOk = false;
  bool dictOk = false;
  bool scorerOk = false;
  bool vocabOk = false;
  bool indexOk = false;
  bool execOk = false;

  bool ok() const {
    return envOk && dictOk && scorerOk && vocabOk && indexOk && execOk;
  }

  SharedFixture() {
    const std::string modelPath = JUMANPP_IME_TEST_MODEL;
    envOk = env.loadModel(modelPath).isOk();
    if (!envOk) return;
    dictOk = jime::MorphemeDictionary::load(&env, &dict).isOk();
    if (!dictOk) return;
    scorerOk = jime::RnnScorer::load(&env, &scorer).isOk();
    if (!scorerOk) return;
    vocabOk = scorer.buildVocabMap(&dict, &stats).isOk();
    if (!vocabOk) return;
    indexOk = jime::ReadingIndex::build(dict, &index).isOk();
    if (!indexOk) return;

    jumanpp::jumandic::JumanppConf conf;
    conf.modelFile = modelPath;
    conf.rnnConfig.nceBias = 5.62844432562f;
    conf.rnnConfig.unkConstantTerm = -3.4748115191f;
    conf.rnnConfig.unkLengthPenalty = -2.92994951022f;
    conf.rnnConfig.perceptronWeight = 1.0f;
    conf.rnnConfig.rnnWeight = 0.0176f;
    execOk = exec.init(conf).isOk();
  }
};

SharedFixture& shared() {
  static SharedFixture fixture;
  return fixture;
}

struct GateNode {
  std::string surface;
  std::string reading;
  bool isDic = false;
  jumanpp::i32 numCodepoints = 0;
  uint32_t rnnId = 0;
  uint32_t matchedId = 0;
  std::string matchedSurface;
  std::string matchedBaseform;
  float ourScore = 0.f;
  float stockScore = 0.f;
};

struct GateResult {
  jumanpp::u32 nbnd = 0;
  int nodeCount = 0;
  int dicCount = 0;
  int unkCount = 0;
  std::vector<GateNode> nodes;
  float eosOurs = 0.f;
  float eosStock = 0.f;
};

// §4 protocol: analyze -> forward walk -> match each node through OUR index
// -> rescore with OUR adapter chain against live stock values.
GateResult runGate(SharedFixture& fx, const std::string& input) {
  GateResult out;

  REQUIRE(fx.exec.analyze(input).isOk());
  auto* analyzer = fx.exec.analyzerPtr();
  const auto* lat = analyzer->impl()->lattice();
  out.nbnd = lat->createdBoundaryCount();

  // Non-empty gate inputs must have a valid stock EOS reference; nbnd==3 is
  // the empty/1-cp shape whose beamData(0) is not written (§2.6) and is
  // asserted structurally by C13 instead.
  REQUIRE(out.nbnd > 3);

  jana::ConnectionPtr eosPtr =
      lat->boundary(out.nbnd - 1)->starts()->beamData().at(0).ptr;

  jana::AnalysisResult ar;
  REQUIRE(ar.reset(*analyzer));
  jana::AnalysisPath path;
  REQUIRE(ar.fillTop1(&path));

  const auto& om = analyzer->output();
  jana::StringField surfF;
  jana::StringField readF;
  REQUIRE(om.stringField("surface", &surfF));
  REQUIRE(om.stringField("reading", &readF));

  jime::RnnState state = fx.scorer.initialState();

  jana::ConnectionPtr c;
  while (path.nextBoundary()) {
    while (path.nextNode(&c)) {
      GateNode n;
      jana::NodeWalker walker;
      REQUIRE(om.locate(c.latticeNodePtr(), &walker));
      REQUIRE(walker.isSuccess());
      n.surface = surfF[walker].str();
      n.reading = readF[walker].str();

      auto* bnd = lat->boundary(c.boundary);
      auto* starts = bnd->starts();
      auto& ninfo = starts->nodeInfo().at(size_t(c.right));
      n.isDic = ninfo.entryPtr().isDic();
      n.numCodepoints = ninfo.numCodepoints();
      n.stockScore = bnd->scores()->forPtr(c).at(1);

      std::vector<jumanpp::i32> feats;
      {
        auto values = starts->entryData().row(size_t(c.right));
        feats.assign(values.begin(), values.end());
      }

      if (n.isDic) {
        out.dicCount++;
        REQUIRE(feats.size() >= 7);
        // Raw-row equality through the engine's own lookup path: the row must
        // match exactly one dictionary record (§2.3).
        auto cands = fx.index.exactSearch(jime::normalize(n.reading));
        int found = 0;
        for (auto cand : cands) {
          const auto& m = fx.dict.at(cand);
          if (feats.at(0) == m.surfacePtr && feats.at(1) == m.posPtr &&
              feats.at(2) == m.subposPtr && feats.at(3) == m.conjFormPtr &&
              feats.at(4) == m.conjTypePtr && feats.at(5) == m.baseformPtr &&
              feats.at(6) == m.readingPtr) {
            ++found;
            n.matchedId = cand;
            n.matchedSurface = fx.dict.surface(cand).str();
            n.matchedBaseform = fx.dict.baseform(cand).str();
          }
        }
        REQUIRE(found == 1);
        n.rnnId = fx.dict.at(n.matchedId).rnnId;
      } else {
        out.unkCount++;
        n.rnnId = uint32_t(
            fx.scorer.resolveUnknownId(jumanpp::StringPiece(n.surface)));
      }

      jime::RnnStepInput in;
      in.rnnId = n.rnnId;
      in.numCodepoints =
          n.numCodepoints > 0 ? uint32_t(n.numCodepoints) : 0u;
      jime::RnnStepResult res = fx.scorer.step(state, in);
      n.ourScore = res.score;
      state = res.state;

      out.nodeCount++;
      CHECK(std::fabs(n.ourScore - n.stockScore) < kScoreTol);
      out.nodes.push_back(std::move(n));
    }
  }

  out.eosOurs = fx.scorer.finish(state);
  out.eosStock =
      lat->boundary(eosPtr.boundary)->scores()->forPtr(eosPtr).at(1);
  CHECK(std::fabs(out.eosOurs - out.eosStock) < kScoreTol);
  return out;
}

}  // namespace

TEST_CASE("Unit7 case 1: fixture integrity", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  REQUIRE(fx.stats.total == 1778692u);
  REQUIRE(fx.stats.knownHits == 447214u);
  REQUIRE(fx.stats.knownMisses == 1331478u);
  REQUIRE(fx.index.numReadings() == 1151411u);
}

TEST_CASE("Unit7 case 2: きょうはいしゃにいく", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateResult r = runGate(fx, "きょうはいしゃにいく");
  REQUIRE(r.nodeCount == 5);
  REQUIRE(r.dicCount == 5);
  REQUIRE(r.unkCount == 0);
}

TEST_CASE("Unit7 case 3: はし", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateResult r = runGate(fx, "はし");
  REQUIRE(r.nodeCount == 1);
  REQUIRE(r.dicCount == 1);
  REQUIRE(r.unkCount == 0);
}

TEST_CASE("Unit7 case 4: ほんをよんだ", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateResult r = runGate(fx, "ほんをよんだ");
  REQUIRE(r.nodeCount == 3);
  REQUIRE(r.nodes.size() >= 3);
  REQUIRE(r.nodes[2].isDic);
  REQUIRE(r.nodes[2].matchedBaseform == "よぶ");
  REQUIRE(r.nodes[2].rnnId == 7793u);
}

TEST_CASE("Unit7 case 5: にわにはにわにわとりがいる", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateResult r = runGate(fx, "にわにはにわにわとりがいる");
  REQUIRE(r.nodeCount == 7);
  REQUIRE(r.unkCount == 1);
  REQUIRE(r.dicCount == 6);
  REQUIRE(r.nodes.size() == 7);

  int unkPos = -1;
  for (size_t i = 0; i < r.nodes.size(); ++i) {
    if (!r.nodes[i].isDic) unkPos = static_cast<int>(i);
  }
  REQUIRE(unkPos == 3);
  REQUIRE(r.nodes[3].surface == "にわにわ");
  REQUIRE(r.nodes[3].rnnId == 11u);
}

TEST_CASE("Unit7 case 6: とうきょうだいがく", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateResult r = runGate(fx, "とうきょうだいがく");
  REQUIRE(r.nodeCount == 2);
  REQUIRE(r.dicCount == 2);
  REQUIRE(r.unkCount == 0);
}

TEST_CASE("Unit7 case 7: コンピューター", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateResult r = runGate(fx, "コンピューター");
  REQUIRE(r.nodeCount == 1);
  REQUIRE(r.dicCount == 1);
  REQUIRE(r.unkCount == 0);
}

TEST_CASE("Unit7 case 8: てすとようみとうろくご", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateResult r = runGate(fx, "てすとようみとうろくご");
  REQUIRE(r.nodeCount == 6);
  REQUIRE(r.dicCount == 6);
  REQUIRE(r.unkCount == 0);
}

TEST_CASE("Unit7 case 9: 医者に行った", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateResult r = runGate(fx, "医者に行った");
  REQUIRE(r.nodeCount == 3);

  bool found = false;
  for (const auto& n : r.nodes) {
    if (n.isDic && n.matchedSurface == "行った" &&
        n.matchedBaseform == "行く" && n.rnnId == 78u) {
      found = true;
    }
  }
  REQUIRE(found);
}

TEST_CASE("Unit7 case 10: 本を読んだ", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateResult r = runGate(fx, "本を読んだ");
  REQUIRE(r.nodeCount == 3);

  bool found = false;
  for (const auto& n : r.nodes) {
    if (n.isDic && n.matchedSurface == "読んだ" &&
        n.matchedBaseform == "読む" && n.rnnId == 204u) {
      found = true;
    }
  }
  REQUIRE(found);
}

TEST_CASE("Unit7 case 11: 今日は医者に行く", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateResult r = runGate(fx, "今日は医者に行く");
  REQUIRE(r.nodeCount == 5);
  REQUIRE(r.nodes.size() >= 1);
  REQUIRE(r.nodes[0].isDic);
  REQUIRE(r.nodes[0].rnnId == 109u);
}

TEST_CASE("Unit7 case 12: ぴぽぱぺぽをよんだ", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateResult r = runGate(fx, "ぴぽぱぺぽをよんだ");
  REQUIRE(r.nodeCount == 1);
  REQUIRE(r.unkCount == 1);
  REQUIRE(r.nodes.size() == 1);
  REQUIRE(!r.nodes[0].isDic);
  REQUIRE(r.nodes[0].rnnId == 11u);
  REQUIRE(r.nodes[0].numCodepoints == 9);
}

TEST_CASE("Unit7 case 13: empty input shape", "[score_compat]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  REQUIRE(fx.exec.analyze("").isOk());
  auto* analyzer = fx.exec.analyzerPtr();
  const auto* lat = analyzer->impl()->lattice();
  REQUIRE(lat->createdBoundaryCount() == 3);

  jana::AnalysisResult ar;
  REQUIRE(ar.reset(*analyzer));
  jana::AnalysisPath path;
  REQUIRE(ar.fillTop1(&path));
  REQUIRE(path.totalNodes() == 0);
}
