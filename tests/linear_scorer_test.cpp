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

// Unit 15 (Phase 5): LinearScorer §17.2-style live gate.
// BINDING plan: docs/phase5/IMPLPLAN-15-linear-scorer.md §6 (L-C1..L-C10).
// For each gate input, the stock analyzer's top-1 morpheme sequence must be
// rescored through LinearScorer::scoreSequence within score_compat's 1e-4
// per-step tolerance. Path nodes are matched to OUR records by the raw
// EntryPtr value captured at dictionary enumeration (entryPtrRaw); stock
// values are relayed live and never pinned.
#include "eternitype/linear_scorer.h"
#include "eternitype/morphemes.h"

#include "catch.hpp"

#include "core/analysis/analysis_result.h"
#include "core/analysis/analyzer_impl.h"
#include "core/core_types.h"
#include "core/env.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumanpp_args.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace jime = eternitype;
namespace jana = jumanpp::core::analysis;

constexpr float kScoreTol = 1e-4f;
constexpr float kTotalTol = 1e-3f;

// Catch2 v2 runs cases sequentially: one lazy model load for every shared
// component. The raw env is NOT pre-initialized by JumanppExec, so
// LinearScorer::load must self-initialize the static features (plan §4.2).
struct SharedFixture {
  jumanpp::core::JumanppEnv env;
  jime::MorphemeDictionary dict;
  jime::LinearScorer scorer;
  jumanpp::jumandic::JumanppExec exec;

  std::vector<std::pair<jumanpp::i32, jime::MorphemeId>> rawIndex;

  bool envOk = false;
  bool dictOk = false;
  bool scorerOk = false;
  bool execOk = false;

  bool ok() const { return envOk && dictOk && scorerOk && execOk; }

  SharedFixture() {
    const std::string modelPath = ETERNITYPE_TEST_MODEL;
    envOk = env.loadModel(modelPath).isOk();
    if (!envOk) return;
    dictOk = jime::MorphemeDictionary::load(&env, &dict).isOk();
    if (!dictOk) return;
    scorerOk = jime::LinearScorer::load(&env, &dict, &scorer).isOk();
    if (!scorerOk) return;

    rawIndex.reserve(dict.size());
    for (size_t i = 0; i < dict.size(); ++i) {
      rawIndex.emplace_back(dict.at(i).entryPtrRaw,
                            static_cast<jime::MorphemeId>(i));
    }
    std::sort(rawIndex.begin(), rawIndex.end(),
              [](const std::pair<jumanpp::i32, jime::MorphemeId>& a,
                 const std::pair<jumanpp::i32, jime::MorphemeId>& b) {
                return a.first < b.first;
              });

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

const jime::MorphemeId* findIdByRaw(const SharedFixture& fx,
                                    jumanpp::i32 raw) {
  auto it = std::lower_bound(
      fx.rawIndex.begin(), fx.rawIndex.end(), raw,
      [](const std::pair<jumanpp::i32, jime::MorphemeId>& e, jumanpp::i32 v) {
        return e.first < v;
      });
  if (it == fx.rawIndex.end() || it->first != raw) return nullptr;
  return &it->second;
}

bool findSurfaceId(const SharedFixture& fx, const std::string& surface,
                   jime::MorphemeId* out) {
  const jumanpp::StringPiece needle{surface};
  for (size_t i = 0; i < fx.dict.size(); ++i) {
    if (fx.dict.surface(i) == needle) {
      *out = static_cast<jime::MorphemeId>(i);
      return true;
    }
  }
  return false;
}

struct GateNode {
  jumanpp::i32 entryPtrRaw = 0;
  std::string surface;
  jime::MorphemeId id = 0;
  float stockScore = 0.f;
};

struct GateInput {
  std::string input;
  std::vector<GateNode> nodes;
  std::vector<jime::MorphemeId> ids;
  std::vector<float> stockSteps;  // [morpheme 1 .. morpheme k, EOS]
  float eosStock = 0.f;
  float stockTotal = 0.f;
};

// Stock side (probe_linear1 shape): analyze -> fillTop1 walk -> per-node
// linear ats(0) -> EOS from the final boundary's beamData().at(0).ptr.
GateInput collect(SharedFixture& fx, const std::string& input) {
  GateInput out;
  out.input = input;

  REQUIRE(fx.exec.analyze(input).isOk());
  auto* analyzer = fx.exec.analyzerPtr();
  const auto* lat = analyzer->impl()->lattice();
  const jumanpp::u32 nbnd = lat->createdBoundaryCount();
  REQUIRE(nbnd > 3);

  jana::AnalysisResult ar;
  REQUIRE(ar.reset(*analyzer));
  jana::AnalysisPath path;
  REQUIRE(ar.fillTop1(&path));

  std::set<jime::MorphemeId> seen;
  jana::ConnectionPtr c;
  while (path.nextBoundary()) {
    while (path.nextNode(&c)) {
      auto* bnd = lat->boundary(c.boundary);
      jumanpp::core::NodeInfo info =
          bnd->starts()->nodeInfo().at(size_t(c.right));

      GateNode n;
      n.entryPtrRaw = info.entryPtr().rawValue();
      n.stockScore = bnd->scores()->forPtr(c).at(0);

      const jime::MorphemeId* matched = findIdByRaw(fx, n.entryPtrRaw);
      REQUIRE(matched != nullptr);
      REQUIRE(seen.insert(*matched).second);
      n.id = *matched;
      n.surface = fx.dict.surface(n.id).str();

      out.ids.push_back(n.id);
      out.stockSteps.push_back(n.stockScore);
      out.nodes.push_back(std::move(n));
    }
  }

  jana::ConnectionPtr eosPtr =
      lat->boundary(nbnd - 1)->starts()->beamData().at(0).ptr;
  out.eosStock =
      lat->boundary(eosPtr.boundary)->scores()->forPtr(eosPtr).at(0);
  out.stockSteps.push_back(out.eosStock);

  out.stockTotal = 0.f;
  for (float s : out.stockSteps) out.stockTotal += s;
  return out;
}

void checkGate(SharedFixture& fx, const GateInput& g) {
  jime::LinearScores r;
  REQUIRE(fx.scorer.scoreSequence(g.input, g.ids, &r));
  REQUIRE(r.steps.size() == g.stockSteps.size());
  for (size_t i = 0; i < g.stockSteps.size(); ++i) {
    CHECK(std::fabs(r.steps[i] - g.stockSteps[i]) < kScoreTol);
  }
  CHECK(std::fabs(r.total - g.stockTotal) < kTotalTol);
}

GateInput runGate(SharedFixture& fx, const std::string& input) {
  GateInput g = collect(fx, input);
  checkGate(fx, g);
  return g;
}

}  // namespace

TEST_CASE("Unit15 case 1: 今日は医者に行く linear gate", "[linear]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateInput g = runGate(fx, "今日は医者に行く");
  REQUIRE(g.nodes.size() == 5);

  std::string concat;
  for (const auto& n : g.nodes) concat += n.surface;
  CHECK(concat == "今日は医者に行く");
  for (const auto& n : g.nodes) CHECK(n.entryPtrRaw > 0);
}

TEST_CASE("Unit15 case 2: 本を読んだ linear gate", "[linear]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateInput g = runGate(fx, "本を読んだ");
  REQUIRE(g.nodes.size() == 3);
  REQUIRE(g.nodes.back().surface == "読んだ");
}

TEST_CASE("Unit15 case 3: 東京大学 linear gate", "[linear]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateInput g = runGate(fx, "東京大学");
  REQUIRE(g.nodes.size() == 2);
}

TEST_CASE("Unit15 case 4: コンピューター linear gate", "[linear]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateInput g = runGate(fx, "コンピューター");
  REQUIRE(g.nodes.size() == 1);
}

TEST_CASE("Unit15 case 5: buffer reuse determinism", "[linear]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateInput a = collect(fx, "本を読んだ");
  const GateInput b = collect(fx, "東京大学");

  jime::LinearScores r1;
  REQUIRE(fx.scorer.scoreSequence(a.input, a.ids, &r1));
  jime::LinearScores rB;
  REQUIRE(fx.scorer.scoreSequence(b.input, b.ids, &rB));
  jime::LinearScores r2;
  REQUIRE(fx.scorer.scoreSequence(a.input, a.ids, &r2));

  REQUIRE(r1.steps.size() == a.ids.size() + 1);
  REQUIRE(rB.steps.size() == b.ids.size() + 1);
  REQUIRE(r1.steps.size() == r2.steps.size());
  for (size_t i = 0; i < r1.steps.size(); ++i) {
    REQUIRE(r1.steps[i] == r2.steps[i]);
  }
  REQUIRE(r1.total == r2.total);
}

TEST_CASE("Unit15 case 6: synthetic id rejected", "[linear]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  std::vector<jime::MorphemeId> ids{
      0, static_cast<jime::MorphemeId>(fx.dict.size())};
  const std::string surface = fx.dict.surface(0).str();
  jime::LinearScores r;
  REQUIRE_FALSE(fx.scorer.scoreSequence(surface, ids, &r));
}

TEST_CASE("Unit15 case 7: not-loaded scorer rejected", "[linear]") {
  jime::LinearScorer scorer;
  jime::LinearScores r;
  REQUIRE_FALSE(scorer.scoreSequence("あ", {0}, &r));
}

TEST_CASE("Unit15 case 8: empty sequence is BOS to EOS", "[linear]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  jime::LinearScores r;
  REQUIRE(fx.scorer.scoreSequence("", {}, &r));
  // BOS->EOS only. Stock-unverifiable by design: the empty input produces
  // nbnd == 3, whose beamData(0) is not written (score_compat case 13).
  REQUIRE(r.steps.size() == 1);
  CHECK(r.total == r.steps[0]);
  CHECK(std::isfinite(r.steps[0]));
  CHECK(std::isfinite(r.total));
}

TEST_CASE("Unit15 case 9: capacity guard precedes alignment guard", "[linear]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  jime::MorphemeId todayId = 0;
  REQUIRE(findSurfaceId(fx, "今日", &todayId));
  const std::string surface = fx.dict.surface(todayId).str();
  std::vector<jime::MorphemeId> ids(jime::LinearScorer::kMaxMorphemes + 1,
                                    todayId);
  jime::LinearScores r;
  REQUIRE_FALSE(fx.scorer.scoreSequence(surface, ids, &r));
}

TEST_CASE("Unit15 case 10: misaligned surface rejected", "[linear]") {
  auto& fx = shared();
  REQUIRE(fx.ok());

  const GateInput g = collect(fx, "今日は医者に行く");
  REQUIRE(g.ids.size() >= 2);
  std::vector<jime::MorphemeId> ids{g.ids[0], g.ids[1]};
  jime::LinearScores r;
  REQUIRE_FALSE(fx.scorer.scoreSequence("今日は医者に行く", ids, &r));
}
