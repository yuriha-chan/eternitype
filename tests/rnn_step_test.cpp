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

// Unit 6 tests: RnnScorer step / finish / resolveUnknownId (design §9
// mechanics + §11 runtime unknowns). 12 behavioral cases (C1–C12) per
// docs/phase2/IMPLPLAN-6-rnn-step.md §6. Fixture: lazy shared env + one
// default-cfg scorer + one override-cfg scorer (NO dic / vocab map needed —
// vocab ids are pinned directly from the probe5-verified chain). C1 is
// fixture-free (a local default-constructed scorer exercises the unloaded
// contract).
#include <catch.hpp>

#include <cstdint>
#include <string>
#include <vector>

#include "jumanpp_ime/rnn_scorer.h"

#include "core/env.h"

namespace {

namespace jime = jumanpp::ime;
using Catch::Detail::Approx;

// Catch2 v2 runs cases sequentially, so this lazy singleton performs the
// expensive model load exactly once. Two scorers share the same env: the
// default jumandic config and the C8 override {-7.5, -1.25, -0.5}.
struct SharedFixture {
  jumanpp::core::JumanppEnv env;
  jime::RnnScorer scorer;
  jime::RnnScorer overrideScorer;
  bool envOk = false;
  bool loadOk = false;
  bool overrideOk = false;

  SharedFixture() {
    envOk = env.loadModel(JUMANPP_IME_TEST_MODEL).isOk();
    if (!envOk) {
      return;
    }
    loadOk = jime::RnnScorer::load(&env, &scorer).isOk();
    const jime::RnnLoadConfig cfg{-7.5f, -1.25f, -0.5f};
    overrideOk = jime::RnnScorer::load(&env, &overrideScorer, cfg).isOk();
  }
};

SharedFixture& shared() {
  static SharedFixture fixture;
  return fixture;
}

// §5 chain ids: きょう は いしゃ に いく.
const jime::RnnStepInput kChain[5] = {
    {4104, 2}, {5, 1}, {59415, 2}, {4, 1}, {581, 2}};
const float kChainScores[5] = {-5.1157427f, 0.86072397f, -15.420717f,
                               -0.39882088f, -5.0748315f};

jime::RnnState runChain(const jime::RnnScorer& scorer) {
  jime::RnnState state = scorer.initialState();
  for (int i = 0; i < 5; ++i) {
    state = scorer.step(state, kChain[i]).state;
  }
  return state;
}

const jumanpp::StringPiece kUnknownSurfaces[] = {
    "ぴぽぱぺぽをよんだ", "xyz", "𠮷", ""};

}  // namespace

TEST_CASE("Unit6 case 1: unloaded contract", "[rnn_step]") {
  jime::RnnScorer scorer;
  const jime::RnnState bos = scorer.initialState();
  CHECK(bos.hidden.empty());
  CHECK(bos.lastId == 0);

  const jime::RnnStepResult r = scorer.step(bos, {4104, 2});
  CHECK(r.score == 0.0f);
  CHECK(r.state.hidden.empty());
  CHECK(scorer.finish(bos) == 0.0f);
  CHECK(scorer.resolveUnknownId("x") == -1);
}

TEST_CASE("Unit6 case 2: BOS state", "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const jime::RnnState bos = fx.scorer.initialState();
  REQUIRE(bos.hidden.size() == 96);
  CHECK(bos.hidden[0] == Approx(0.191751).epsilon(1e-4));
  CHECK(bos.hidden[1] == Approx(0.151541).epsilon(1e-4));
  CHECK(bos.hidden[2] == Approx(0.295400).epsilon(1e-4));
  CHECK(bos.lastId == 0);
}

TEST_CASE("Unit6 case 3: first step", "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const jime::RnnState bos = fx.scorer.initialState();
  const jime::RnnStepResult r = fx.scorer.step(bos, {4104, 2});
  CHECK(r.score == Approx(-5.1157427).epsilon(1e-4));
  REQUIRE(r.state.hidden.size() == 96);
  CHECK(r.state.lastId == 4104);
}

TEST_CASE("Unit6 case 4: full chain + EOS", "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  jime::RnnState state = fx.scorer.initialState();
  for (int i = 0; i < 5; ++i) {
    const jime::RnnStepResult r = fx.scorer.step(state, kChain[i]);
    CHECK(r.score == Approx(kChainScores[i]).epsilon(1e-4));
    state = r.state;
  }
  CHECK(fx.scorer.finish(state) == Approx(-3.7481403).epsilon(1e-4));
  CHECK(state.lastId == 581);
}

TEST_CASE("Unit6 case 5: determinism + non-destructiveness", "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  jime::RnnState s0 = fx.scorer.initialState();
  const jime::RnnStepResult r1 = fx.scorer.step(s0, {4104, 2});
  const jime::RnnStepResult r2 = fx.scorer.step(s0, {4104, 2});
  CHECK(r1.score == Approx(-5.1157427).epsilon(1e-4));
  CHECK(r2.score == Approx(-5.1157427).epsilon(1e-4));
  CHECK(r1.state.hidden == r2.state.hidden);
  CHECK(s0.hidden == fx.scorer.initialState().hidden);
  CHECK(s0.lastId == 0);
}

TEST_CASE("Unit6 case 6: numCodepoints ignored for known ids", "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const jime::RnnState bos = fx.scorer.initialState();
  const jime::RnnStepResult shortCps = fx.scorer.step(bos, {4104, 2});
  const jime::RnnStepResult longCps = fx.scorer.step(bos, {4104, 9});
  CHECK(shortCps.score == Approx(-5.1157427).epsilon(1e-4));
  CHECK(longCps.score == shortCps.score);
  CHECK(longCps.state.lastId == 4104);
}

TEST_CASE("Unit6 case 7: unk exception default cfg", "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const jime::RnnState bos = fx.scorer.initialState();
  const jime::RnnStepResult r = fx.scorer.step(bos, {11, 9});
  CHECK(r.score == Approx(-29.844357).epsilon(1e-4));
  REQUIRE(r.state.hidden.size() == 96);
  CHECK(r.state.lastId == 11);
  CHECK(fx.scorer.finish(r.state) == Approx(-2.6697848).epsilon(1e-4));
}

TEST_CASE("Unit6 case 8: override cfg exact", "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.overrideOk);

  CHECK(fx.overrideScorer.nceConstant() == -7.5f);
  const jime::RnnState bos = fx.overrideScorer.initialState();
  const jime::RnnStepResult r = fx.overrideScorer.step(bos, {11, 4});
  CHECK(r.score == -3.25f);
  REQUIRE(r.state.hidden.size() == 96);
}

TEST_CASE("Unit6 case 9: resolveUnknownId misses -> 11", "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  for (const jumanpp::StringPiece& surface : kUnknownSurfaces) {
    CHECK(fx.scorer.resolveUnknownId(surface) == 11);
  }
}

TEST_CASE("Unit6 case 10: consistency + unkId agreement", "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const int32_t expected = fx.scorer.unkId();
  for (const jumanpp::StringPiece& surface : kUnknownSurfaces) {
    const int32_t first = fx.scorer.resolveUnknownId(surface);
    const int32_t second = fx.scorer.resolveUnknownId(surface);
    CHECK(first == expected);
    CHECK(first == second);
  }
}

TEST_CASE("Unit6 case 11: initialState reproducible", "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const jime::RnnState first = fx.scorer.initialState();
  const jime::RnnState second = fx.scorer.initialState();
  CHECK(first.hidden == second.hidden);
  REQUIRE(first.hidden.size() == 96);
  CHECK(first.lastId == 0);
  CHECK(second.lastId == 0);
}

TEST_CASE("Unit6 case 12: finish deterministic + non-destructive",
          "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  jime::RnnState state = runChain(fx.scorer);
  const jime::RnnState before = state;
  const float f1 = fx.scorer.finish(state);
  const float f2 = fx.scorer.finish(state);
  CHECK(f1 == Approx(-3.7481403).epsilon(1e-4));
  CHECK(f2 == f1);
  CHECK(state.hidden == before.hidden);
  CHECK(state.lastId == 581);
}

namespace {

// Unit 12 (§9 batching): the oracle for B-C1..B-C8. A batched result must
// match the per-item step() result field by field (96 hidden floats included).
void checkBitwiseEqual(const jime::RnnStepResult& expected,
                       const jime::RnnStepResult& actual) {
  CHECK(actual.score == expected.score);
  CHECK(actual.local_score == expected.local_score);
  CHECK(actual.state.lastId == expected.state.lastId);
  REQUIRE(actual.state.hidden.size() == expected.state.hidden.size());
  CHECK(actual.state.hidden == expected.state.hidden);
}

// `count` linked live states: entry i is the state after i chain steps.
std::vector<jime::RnnState> chainStates(const jime::RnnScorer& scorer,
                                        size_t count) {
  std::vector<jime::RnnState> out;
  out.reserve(count);
  out.push_back(scorer.initialState());
  for (size_t i = 1; i < count; ++i) {
    out.push_back(scorer.step(out.back(), kChain[(i - 1) % 5]).state);
  }
  return out;
}

std::vector<const jime::RnnState*> statePointers(
    const std::vector<jime::RnnState>& store) {
  std::vector<const jime::RnnState*> out;
  out.reserve(store.size());
  for (const jime::RnnState& state : store) {
    out.push_back(&state);
  }
  return out;
}

}  // namespace

TEST_CASE("Unit12 case B-C1: known-only batch N=7 equals per-item step()",
          "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const jime::RnnStepInput inputs[7] = {
      {4104, 2}, {5, 1}, {59415, 2}, {4, 1}, {581, 2}, {4104, 2}, {59415, 2}};
  const std::vector<jime::RnnState> store = chainStates(fx.scorer, 7);
  const std::vector<const jime::RnnState*> states = statePointers(store);

  std::vector<jime::RnnBatchItem> items;
  items.reserve(7);
  for (size_t i = 0; i < 7; ++i) {
    items.push_back({static_cast<uint32_t>(i), inputs[i]});
  }

  const std::vector<jime::RnnStepResult> batch =
      fx.scorer.stepBatch(states, items);
  REQUIRE(batch.size() == items.size());
  for (size_t i = 0; i < items.size(); ++i) {
    INFO("item " << i);
    checkBitwiseEqual(fx.scorer.step(*states[items[i].stateIdx],
                                     items[i].input),
                      batch[i]);
  }
}

TEST_CASE("Unit12 case B-C2: mixed known/unk batch N=6 equals per-item step()",
          "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const jime::RnnStepInput inputs[6] = {
      {4104, 2}, {11, 3}, {59415, 2}, {11, 1}, {5, 1}, {11, 9}};
  const std::vector<jime::RnnState> store = chainStates(fx.scorer, 6);
  const std::vector<const jime::RnnState*> states = statePointers(store);

  std::vector<jime::RnnBatchItem> items;
  items.reserve(6);
  for (size_t i = 0; i < 6; ++i) {
    items.push_back({static_cast<uint32_t>(i), inputs[i]});
  }

  const std::vector<jime::RnnStepResult> batch =
      fx.scorer.stepBatch(states, items);
  REQUIRE(batch.size() == items.size());
  for (size_t i = 0; i < items.size(); ++i) {
    INFO("item " << i << " rnnId " << items[i].input.rnnId);
    const jime::RnnStepResult expected =
        fx.scorer.step(*states[items[i].stateIdx], items[i].input);
    checkBitwiseEqual(expected, batch[i]);
    if (items[i].input.rnnId == static_cast<uint32_t>(fx.scorer.unkId())) {
      REQUIRE(batch[i].state.hidden.size() == 96);
      CHECK(batch[i].state.lastId ==
            static_cast<int32_t>(items[i].input.rnnId));
    }
  }
}

TEST_CASE("Unit12 case B-C3: shared-state batch (1 state x 8) equals "
          "per-item step()",
          "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const jime::RnnState bos = fx.scorer.initialState();
  REQUIRE(bos.hidden.size() == 96);
  const std::vector<const jime::RnnState*> states{&bos};

  const jime::RnnStepInput inputs[8] = {
      {4104, 2}, {5, 1}, {59415, 2}, {4, 1},
      {581, 2},  {4104, 2}, {5, 1}, {59415, 2}};
  std::vector<jime::RnnBatchItem> items;
  items.reserve(8);
  for (const jime::RnnStepInput& input : inputs) {
    items.push_back({0u, input});
  }

  const std::vector<jime::RnnStepResult> batch =
      fx.scorer.stepBatch(states, items);
  REQUIRE(batch.size() == items.size());
  for (size_t i = 0; i < items.size(); ++i) {
    INFO("item " << i);
    checkBitwiseEqual(fx.scorer.step(bos, items[i].input), batch[i]);
  }
}

TEST_CASE("Unit12 case B-C4: 10 items as one batch equal a 7+3 split",
          "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const jime::RnnStepInput inputs[10] = {
      {4104, 2}, {5, 1}, {59415, 2}, {4, 1},  {581, 2},
      {4104, 2}, {5, 1}, {59415, 2}, {4, 1}, {581, 2}};
  const std::vector<jime::RnnState> store = chainStates(fx.scorer, 10);
  const std::vector<const jime::RnnState*> states = statePointers(store);

  std::vector<jime::RnnBatchItem> all;
  all.reserve(10);
  for (size_t i = 0; i < 10; ++i) {
    all.push_back({static_cast<uint32_t>(i), inputs[i]});
  }
  const std::vector<jime::RnnStepResult> oneBatch =
      fx.scorer.stepBatch(states, all);
  REQUIRE(oneBatch.size() == all.size());

  const std::vector<jime::RnnBatchItem> firstHalf(all.begin(), all.begin() + 7);
  const std::vector<jime::RnnBatchItem> secondHalf(all.begin() + 7, all.end());
  const std::vector<jime::RnnStepResult> splitFirst =
      fx.scorer.stepBatch(states, firstHalf);
  const std::vector<jime::RnnStepResult> splitSecond =
      fx.scorer.stepBatch(states, secondHalf);
  REQUIRE(splitFirst.size() == firstHalf.size());
  REQUIRE(splitSecond.size() == secondHalf.size());

  for (size_t i = 0; i < 7; ++i) {
    INFO("split item " << i);
    checkBitwiseEqual(splitFirst[i], oneBatch[i]);
  }
  for (size_t i = 0; i < 3; ++i) {
    INFO("split item " << (i + 7));
    checkBitwiseEqual(splitSecond[i], oneBatch[i + 7]);
  }
}

TEST_CASE("Unit12 case B-C5: N=1 batch equals step(); empty batch is empty",
          "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const jime::RnnState bos = fx.scorer.initialState();
  const std::vector<const jime::RnnState*> states{&bos};
  const std::vector<jime::RnnBatchItem> items{{0u, {4104, 2}}};

  const std::vector<jime::RnnStepResult> batch =
      fx.scorer.stepBatch(states, items);
  REQUIRE(batch.size() == 1);
  checkBitwiseEqual(fx.scorer.step(bos, {4104, 2}), batch[0]);

  const std::vector<jime::RnnBatchItem> none;
  CHECK(fx.scorer.stepBatch(states, none).empty());
}

TEST_CASE("Unit12 case B-C6: out-of-range stateIdx and empty states yield {}",
          "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const jime::RnnState bos = fx.scorer.initialState();
  const std::vector<const jime::RnnState*> oneState{&bos};
  const std::vector<jime::RnnBatchItem> outOfRange{{1u, {4104, 2}}};
  CHECK(fx.scorer.stepBatch(oneState, outOfRange).empty());

  const std::vector<const jime::RnnState*> noStates;
  const std::vector<jime::RnnBatchItem> items{{0u, {4104, 2}}};
  CHECK(fx.scorer.stepBatch(noStates, items).empty());
}

TEST_CASE("Unit12 case B-C7: an unloaded scorer yields {}", "[rnn_step]") {
  jime::RnnScorer unloaded;
  const jime::RnnState bos = unloaded.initialState();
  const std::vector<const jime::RnnState*> states{&bos};
  const std::vector<jime::RnnBatchItem> items{{0u, {4104, 2}}};
  CHECK(unloaded.stepBatch(states, items).empty());
}

TEST_CASE("Unit12 case B-C8: N=300 known batch equals per-item step()",
          "[rnn_step]") {
  auto& fx = shared();
  REQUIRE(fx.loadOk);

  const std::vector<jime::RnnState> store = chainStates(fx.scorer, 8);
  const std::vector<const jime::RnnState*> states = statePointers(store);

  std::vector<jime::RnnBatchItem> items;
  items.reserve(300);
  for (size_t i = 0; i < 300; ++i) {
    items.push_back({static_cast<uint32_t>(i % store.size()), kChain[i % 5]});
  }

  const std::vector<jime::RnnStepResult> batch =
      fx.scorer.stepBatch(states, items);
  REQUIRE(batch.size() == items.size());
  for (size_t i = 0; i < items.size(); ++i) {
    INFO("item " << i);
    checkBitwiseEqual(fx.scorer.step(*states[items[i].stateIdx],
                                     items[i].input),
                      batch[i]);
  }
}
