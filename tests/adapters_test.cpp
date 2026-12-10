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

// Unit 10 (Phase 3): production adapters (ProductionScorer /
// DictionarySurfaces) + live-model structural smoke. IMPLPLAN-10 §6 is the
// binding case matrix (C1–C12). This unit has NO stock comparison: the lazy
// fixture loads env + dictionary + scorer + vocab map + reading index only
// (no JumanppExec). Every expectation is derived programmatically from the
// live model (§5): no ids, scores, codepoint counts, or ranking pins.
#include <catch.hpp>

#include "eternitype/adapters.h"
#include "eternitype/constraint.h"
#include "eternitype/decoder.h"
#include "eternitype/morphemes.h"
#include "eternitype/normalize.h"
#include "eternitype/reading_index.h"
#include "eternitype/rnn_scorer.h"
#include "eternitype/unknown.h"

#include "core/dic/dictionary.h"
#include "core/dic/field_reader.h"
#include "core/env.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace jime = eternitype;

constexpr float kExpectedOneMoraFactor = 2.0f;  // independent pin of m1591

// Catch2 v2 runs cases sequentially, so this lazy singleton loads the model
// and builds every shared component exactly once. Order mirrors the
// score_compat fixture (IMPLPLAN-10 §2.7) minus the stock JumanppExec.
struct SharedFixture {
  jumanpp::core::JumanppEnv env;
  jime::MorphemeDictionary dict;
  jime::RnnScorer scorer;
  jime::ReadingIndex index;
  jime::RnnVocabStats stats;

  bool envOk = false;
  bool dictOk = false;
  bool scorerOk = false;
  bool vocabOk = false;
  bool indexOk = false;

  bool ok() const {
    return envOk && dictOk && scorerOk && vocabOk && indexOk;
  }

  SharedFixture() {
    const std::string modelPath = ETERNITYPE_TEST_MODEL;
    envOk = env.loadModel(modelPath).isOk();
    if (!envOk) return;
    dictOk = jime::MorphemeDictionary::load(&env, &dict).isOk();
    if (!dictOk) return;
    scorerOk = jime::RnnScorer::load(&env, &scorer).isOk();
    if (!scorerOk) return;
    vocabOk = scorer.buildVocabMap(&dict, &stats).isOk();
    if (!vocabOk) return;
    indexOk = jime::ReadingIndex::build(dict, &index).isOk();
  }
};

const SharedFixture& shared() {
  static const SharedFixture fixture;
  return fixture;
}

constexpr size_t kNoIndex = static_cast<size_t>(-1);

std::string utf8Of(const jumanpp::StringPiece& sp) {
  return std::string(sp.data(), sp.size());
}

std::u32string normalizedReading(const jime::MorphemeDictionary& dic,
                                 size_t idx) {
  return jime::normalize(utf8Of(dic.reading(idx)));
}

uint32_t codepointLength(const jime::MorphemeDictionary& dic, size_t idx) {
  return static_cast<uint32_t>(normalizedReading(dic, idx).size());
}

bool isUnkMapped(const SharedFixture& fx, size_t idx) {
  return fx.dict.at(idx).rnnId == static_cast<uint32_t>(fx.scorer.unkId());
}

size_t firstKnownHit(const SharedFixture& fx) {
  for (size_t idx = 0; idx < fx.dict.size(); ++idx) {
    if (!isUnkMapped(fx, idx)) {
      return idx;
    }
  }
  return kNoIndex;
}

size_t firstKnownMiss(const SharedFixture& fx) {
  for (size_t idx = 0; idx < fx.dict.size(); ++idx) {
    if (isUnkMapped(fx, idx) && !normalizedReading(fx.dict, idx).empty()) {
      return idx;
    }
  }
  return kNoIndex;
}

// First known-miss record whose normalized reading and surface differ in
// codepoint count — the substitution-proof input for case 4 (a
// surface-length-wired adapter would score it differently through the
// unk-exception penalty). Live probe: 252,860 such records exist
// (docs/phase3/probes/probe_misslen.cpp; first is 強じんだ/きょうじんだ).
size_t firstDivergentMiss(const SharedFixture& fx) {
  for (size_t idx = 0; idx < fx.dict.size(); ++idx) {
    if (!isUnkMapped(fx, idx)) {
      continue;
    }
    const std::u32string rd = normalizedReading(fx.dict, idx);
    if (rd.empty()) {
      continue;
    }
    const std::u32string sf =
        jime::normalize(utf8Of(fx.dict.surface(idx)));
    if (rd.size() != sf.size()) {
      return idx;
    }
  }
  return kNoIndex;
}

// §6 structural contract for one live candidate: morphemes trace the input
// exactly (normalized readings concatenate to the input), the surface is the
// concatenation of the dictionary surface bytes, and both scores are finite.
void checkCandidateStructure(const jime::Candidate& candidate,
                             const std::u32string& input,
                             const jime::MorphemeDictionary& dic) {
  if (!input.empty()) {
    CHECK(!candidate.morphemes.empty());
  }
  std::u32string readingConcat;
  std::string surfaceConcat;
  for (const jime::MorphemeId id : candidate.morphemes) {
    readingConcat += normalizedReading(dic, id);
    surfaceConcat += utf8Of(dic.surface(id));
  }
  CHECK(readingConcat == input);
  CHECK(candidate.surface == surfaceConcat);
  CHECK(std::isfinite(candidate.score));
  CHECK(std::isfinite(candidate.rnn_score));
}

// §6/§10.3: every candidate is structurally valid and surfaces are distinct
// within one decode result (keep-best-per-surface).
void checkDecodeStructure(const std::vector<jime::Candidate>& result,
                          const std::u32string& input,
                          const jime::MorphemeDictionary& dic) {
  REQUIRE(!result.empty());
  for (size_t i = 0; i < result.size(); ++i) {
    INFO("candidate " << i << " of " << result.size());
    checkCandidateStructure(result[i], input, dic);
  }
  for (size_t i = 0; i < result.size(); ++i) {
    for (size_t j = i + 1; j < result.size(); ++j) {
      INFO("surfaces at " << i << " and " << j);
      CHECK(result[i].surface != result[j].surface);
    }
  }
}

// Unit 12 (A-C14): a test-local scorer that deliberately omits a stepBatch
// override, so the decoder must take the DecoderScorer default (per-item
// step()). Decode results must match the batched ProductionScorer path.
struct PerStepOnlyScorer final : jime::DecoderScorer {
  explicit PerStepOnlyScorer(const jime::DecoderScorer& inner) : inner_(&inner) {}

  jime::RnnState initialState() const override {
    return inner_->initialState();
  }

  jime::RnnStepResult step(const jime::RnnState& from,
                           jime::MorphemeId morpheme) const override {
    return inner_->step(from, morpheme);
  }

  float finish(const jime::RnnState& from) const override {
    return inner_->finish(from);
  }

 private:
  const jime::DecoderScorer* inner_;
};

}  // namespace

TEST_CASE("Unit10 case 1: live fixture integrity", "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());
  REQUIRE(fx.stats.total == fx.dict.size());
  REQUIRE(fx.stats.knownHits > 0);
  REQUIRE(fx.stats.knownMisses > 0);
}

TEST_CASE("Unit10 case 2: initialState delegates to the scorer", "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const jime::ProductionScorer adapter(fx.scorer, fx.dict);
  const jime::RnnState expected = fx.scorer.initialState();
  const jime::RnnState actual = adapter.initialState();

  REQUIRE(!expected.hidden.empty());
  REQUIRE(actual.hidden == expected.hidden);
  CHECK(actual.lastId == expected.lastId);
}

TEST_CASE("Unit10 case 3: step delegates for a known-hit record",
          "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const size_t hit = firstKnownHit(fx);
  REQUIRE(hit != kNoIndex);
  const jime::Morpheme& m = fx.dict.at(hit);
  const uint32_t len = codepointLength(fx.dict, hit);
  const jime::RnnState bos = fx.scorer.initialState();
  const jime::RnnStepResult expected =
      fx.scorer.step(bos, jime::RnnStepInput{m.rnnId, len});

  const jime::ProductionScorer adapter(fx.scorer, fx.dict);
  const jime::RnnStepResult actual =
      adapter.step(bos, static_cast<jime::MorphemeId>(hit));

  REQUIRE(actual.state.hidden == expected.state.hidden);
  CHECK(actual.state.lastId == expected.state.lastId);
  CHECK(actual.score == expected.score);
}

TEST_CASE("Unit10 case 4: step delegates for a known-miss (unk) record",
          "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  // Lead-audit strengthening (IMPLPLAN-10 §9 record 4): the record's
  // reading and surface differ in codepoint count, so an adapter wrongly
  // wired to SURFACE length would score it differently through the
  // unk-exception penalty. firstDivergentMiss selects it programmatically.
  const size_t miss = firstDivergentMiss(fx);
  REQUIRE(miss != kNoIndex);
  const jime::Morpheme& m = fx.dict.at(miss);
  const uint32_t len = codepointLength(fx.dict, miss);
  REQUIRE(m.rnnId == static_cast<uint32_t>(fx.scorer.unkId()));
  REQUIRE(len > 0);
  const uint32_t surfaceLen = static_cast<uint32_t>(
      jime::normalize(utf8Of(fx.dict.surface(miss))).size());
  REQUIRE(len != surfaceLen);

  const jime::RnnState bos = fx.scorer.initialState();
  const jime::RnnStepResult expected =
      fx.scorer.step(bos, jime::RnnStepInput{m.rnnId, len});

  const jime::ProductionScorer adapter(fx.scorer, fx.dict);
  const jime::RnnStepResult actual =
      adapter.step(bos, static_cast<jime::MorphemeId>(miss));

  REQUIRE(actual.state.hidden == expected.state.hidden);
  CHECK(actual.state.lastId == expected.state.lastId);
  CHECK(actual.score == expected.score);
}

TEST_CASE("Unit10 case 5: step delegates from a mid-chain state",
          "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const size_t hit = firstKnownHit(fx);
  const size_t miss = firstKnownMiss(fx);
  REQUIRE(hit != kNoIndex);
  REQUIRE(miss != kNoIndex);
  const jime::Morpheme& hitM = fx.dict.at(hit);
  const jime::Morpheme& missM = fx.dict.at(miss);

  const jime::RnnState bos = fx.scorer.initialState();
  const jime::RnnState from2 =
      fx.scorer
          .step(bos, jime::RnnStepInput{hitM.rnnId,
                                        codepointLength(fx.dict, hit)})
          .state;
  REQUIRE(from2.lastId != 0);

  const jime::RnnStepResult expected =
      fx.scorer.step(from2, jime::RnnStepInput{missM.rnnId,
                                              codepointLength(fx.dict, miss)});

  const jime::ProductionScorer adapter(fx.scorer, fx.dict);
  const jime::RnnStepResult actual =
      adapter.step(from2, static_cast<jime::MorphemeId>(miss));

  REQUIRE(actual.state.hidden == expected.state.hidden);
  CHECK(actual.state.lastId == expected.state.lastId);
  CHECK(actual.score == expected.score);
}

TEST_CASE("Unit10 case 6: finish delegates to the scorer", "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const size_t hit = firstKnownHit(fx);
  REQUIRE(hit != kNoIndex);
  const jime::Morpheme& m = fx.dict.at(hit);
  const jime::RnnState bos = fx.scorer.initialState();
  const jime::RnnState mid =
      fx.scorer
          .step(bos, jime::RnnStepInput{m.rnnId, codepointLength(fx.dict, hit)})
          .state;

  const jime::ProductionScorer adapter(fx.scorer, fx.dict);
  REQUIRE(adapter.finish(bos) == fx.scorer.finish(bos));
  CHECK(adapter.finish(mid) == fx.scorer.finish(mid));
}

TEST_CASE("Unit10 case 7: surface views match the dictionary bytes",
          "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const size_t hit = firstKnownHit(fx);
  const size_t miss = firstKnownMiss(fx);
  REQUIRE(hit != kNoIndex);
  REQUIRE(miss != kNoIndex);

  const jime::DictionarySurfaces surfaces(fx.dict);
  for (const size_t idx : {hit, miss}) {
    INFO("morpheme index: " << idx);
    const jime::MorphemeId id = static_cast<jime::MorphemeId>(idx);
    const std::string expected = utf8Of(fx.dict.surface(idx));
    const std::string_view actual = surfaces.surface(id);
    REQUIRE(actual == std::string_view(expected));
    CHECK(!actual.empty());
  }
}

TEST_CASE("Unit10 case 8: empty input converts to one empty candidate",
          "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = jime::normalize("");
  REQUIRE(input.empty());

  const jime::ExactReadingConstraint constraint(fx.index, input);
  const jime::ProductionScorer production(fx.scorer, fx.dict);
  const jime::DictionarySurfaces surfaces(fx.dict);
  const jime::BeamDecoder decoder(production, surfaces);
  const std::vector<jime::Candidate> result =
      decoder.decode(constraint, jime::ConversionOptions{});

  REQUIRE(result.size() == 1);
  CHECK(result[0].surface.empty());
  CHECK(result[0].morphemes.empty());
  checkCandidateStructure(result[0], input, fx.dict);
}

TEST_CASE("Unit10 case 9: live smoke over きょうはいしゃにいく",
          "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = jime::normalize("きょうはいしゃにいく");
  REQUIRE(!input.empty());

  const jime::ExactReadingConstraint constraint(fx.index, input);
  const jime::ProductionScorer production(fx.scorer, fx.dict);
  const jime::DictionarySurfaces surfaces(fx.dict);
  const jime::BeamDecoder decoder(production, surfaces);
  const std::vector<jime::Candidate> result =
      decoder.decode(constraint, jime::ConversionOptions{});

  REQUIRE(result.size() >= 1);
  checkDecodeStructure(result, input, fx.dict);
}

TEST_CASE("Unit10 case 10: live smoke over はし", "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = jime::normalize("はし");
  REQUIRE(!input.empty());

  const jime::ExactReadingConstraint constraint(fx.index, input);
  const jime::ProductionScorer production(fx.scorer, fx.dict);
  const jime::DictionarySurfaces surfaces(fx.dict);
  const jime::BeamDecoder decoder(production, surfaces);
  const std::vector<jime::Candidate> result =
      decoder.decode(constraint, jime::ConversionOptions{});

  REQUIRE(result.size() >= 1);
  CHECK(result.size() <= 10);
  checkDecodeStructure(result, input, fx.dict);
}

TEST_CASE("Unit10 case 11: live smoke over ほんをよんだ", "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = jime::normalize("ほんをよんだ");
  REQUIRE(!input.empty());

  const jime::ExactReadingConstraint constraint(fx.index, input);
  const jime::ProductionScorer production(fx.scorer, fx.dict);
  const jime::DictionarySurfaces surfaces(fx.dict);
  const jime::BeamDecoder decoder(production, surfaces);
  const std::vector<jime::Candidate> result =
      decoder.decode(constraint, jime::ConversionOptions{});

  REQUIRE(result.size() >= 1);
  checkDecodeStructure(result, input, fx.dict);
}

TEST_CASE("Unit10 case 12: no-match input yields no candidates", "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input =
      jime::normalize(jime::toUtf8(U"\u0660\u0660\u0660"));
  REQUIRE(fx.index.commonPrefixSearch(input, 0).empty());

  const jime::ExactReadingConstraint constraint(fx.index, input);
  const jime::ProductionScorer production(fx.scorer, fx.dict);
  const jime::DictionarySurfaces surfaces(fx.dict);
  const jime::BeamDecoder decoder(production, surfaces);
  const std::vector<jime::Candidate> result =
      decoder.decode(constraint, jime::ConversionOptions{});

  CHECK(result.empty());
}

TEST_CASE("Unit12 case A-C13: ProductionScorer::stepBatch matches per-item "
          "step() over a live きょう expansion",
          "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = jime::normalize("きょう");
  REQUIRE(input.size() == 3);
  const jime::ExactReadingConstraint exact(fx.index, input);
  const std::vector<jime::Transition> dictionaryTransitions =
      exact.expand(exact.initial());
  REQUIRE(!dictionaryTransitions.empty());

  const float penalty = 2.5f;
  const jime::UnknownMorphemeGenerator gen(
      input, static_cast<uint32_t>(fx.dict.size()));
  const jime::ProductionScorer production(fx.scorer, fx.dict, &gen, penalty);
  const jime::RnnState bos = production.initialState();
  REQUIRE(bos.hidden.size() == 96);

  // A second from-state (a live step off BOS) plus a repeated state index:
  // the batch must handle both shared and distinct survivor states.
  const jime::RnnState mid =
      production.step(bos, dictionaryTransitions.front().morpheme).state;
  std::vector<jime::RnnState> stateStore;
  stateStore.push_back(bos);
  stateStore.push_back(mid);
  std::vector<const jime::RnnState*> states;
  for (const jime::RnnState& state : stateStore) {
    states.push_back(&state);
  }

  const jime::MorphemeId synthetic = gen.baseId();
  REQUIRE(synthetic == fx.dict.size());
  std::vector<jime::BatchRequest> requests;
  requests.reserve(dictionaryTransitions.size() + 3);
  for (const jime::Transition& transition : dictionaryTransitions) {
    requests.push_back({0u, transition.morpheme});
  }
  requests.push_back({0u, synthetic});
  requests.push_back({1u, synthetic});
  requests.push_back({1u, dictionaryTransitions.front().morpheme});

  const std::vector<jime::RnnStepResult> batch =
      production.stepBatch(states, requests);
  REQUIRE(batch.size() == requests.size());

  for (size_t i = 0; i < requests.size(); ++i) {
    INFO("request " << i << " morpheme " << requests[i].morpheme);
    const jime::RnnStepResult expected = production.step(
        *states[requests[i].stateIdx], requests[i].morpheme);
    CHECK(batch[i].score == expected.score);
    CHECK(batch[i].local_score == expected.local_score);
    CHECK(batch[i].state.lastId == expected.state.lastId);
    REQUIRE(batch[i].state.hidden.size() == expected.state.hidden.size());
    CHECK(batch[i].state.hidden == expected.state.hidden);
    const bool isSynthetic = requests[i].morpheme >= fx.dict.size();
    CHECK(batch[i].local_score ==
          (isSynthetic ? -penalty * kExpectedOneMoraFactor : 0.0f));
  }
}

TEST_CASE("Unit12 case A-C14: batched decode equals the per-step default path",
          "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const jime::ProductionScorer production(fx.scorer, fx.dict);
  const PerStepOnlyScorer perStep(production);
  const jime::DictionarySurfaces surfaces(fx.dict);

  const char* const inputs[] = {"きょうはいしゃにいく", "はし"};
  for (const char* raw : inputs) {
    INFO("input " << raw);
    const std::u32string input = jime::normalize(raw);
    REQUIRE(!input.empty());

    const jime::ExactReadingConstraint constraint(fx.index, input);
    const jime::BeamDecoder batched(production, surfaces);
    const jime::BeamDecoder defaulted(perStep, surfaces);
    const jime::ConversionOptions options;

    const std::vector<jime::Candidate> batchResult =
        batched.decode(constraint, options);
    const std::vector<jime::Candidate> defaultResult =
        defaulted.decode(constraint, options);

    REQUIRE(!batchResult.empty());
    REQUIRE(batchResult.size() == defaultResult.size());
    for (size_t i = 0; i < batchResult.size(); ++i) {
      INFO("rank " << i);
      CHECK(batchResult[i].surface == defaultResult[i].surface);
      CHECK(batchResult[i].morphemes == defaultResult[i].morphemes);
      CHECK(batchResult[i].score == defaultResult[i].score);
      CHECK(batchResult[i].rnn_score == defaultResult[i].rnn_score);
      CHECK(batchResult[i].linear_score == defaultResult[i].linear_score);
      CHECK(batchResult[i].local_score == defaultResult[i].local_score);
    }
  }
}

namespace {

// Unit 16 Stage B (§6.2): live-only record selection. The non-verb stem id is
// resolved the same way resolveStemRule resolves the verb signature, never as
// a literal.
uint32_t resolvePosIdByName(const SharedFixture& fx, const char* name) {
  const jumanpp::core::dic::DictionaryHolder& holder =
      fx.env.coreHolder()->dic();
  const jumanpp::core::dic::DictionaryField* field =
      holder.fieldByName(jumanpp::StringPiece("pos"));
  if (field == nullptr) {
    return 0;
  }
  jumanpp::core::dic::impl::StringStorageTraversal trav{field->strings};
  jumanpp::StringPiece sp;
  while (trav.next(&sp)) {
    if (std::string(sp.begin(), sp.end()) != name) {
      continue;
    }
    const int32_t raw = trav.position();
    for (size_t i = 0; i < fx.dict.size(); ++i) {
      if (fx.dict.at(i).posPtr == raw) {
        return fx.dict.at(i).pos;
      }
    }
    return 0;
  }
  return 0;
}

size_t firstVerbRecord(const SharedFixture& fx, const jime::StemRule& rule,
                       bool stem) {
  for (size_t i = 0; i < fx.dict.size(); ++i) {
    const jime::Morpheme& m = fx.dict.at(i);
    if (m.pos != rule.posId) {
      continue;
    }
    if ((m.conjForm == rule.conjFormId) == stem) {
      return i;
    }
  }
  return kNoIndex;
}

size_t firstAdjectiveStem(const SharedFixture& fx, uint32_t adjectivePosId,
                          const jime::StemRule& rule) {
  for (size_t i = 0; i < fx.dict.size(); ++i) {
    const jime::Morpheme& m = fx.dict.at(i);
    if (m.pos == adjectivePosId && m.conjForm == rule.conjFormId) {
      return i;
    }
  }
  return kNoIndex;
}

}  // namespace

TEST_CASE("Unit16 case A-C15: a verb stem carries the resolved stem penalty",
          "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  jime::StemRule rule;
  REQUIRE(jime::resolveStemRule(fx.env, fx.dict, 2.5f, &rule).isOk());
  const size_t stem = firstVerbRecord(fx, rule, true);
  const size_t nonStem = firstVerbRecord(fx, rule, false);
  REQUIRE(stem != kNoIndex);
  REQUIRE(nonStem != kNoIndex);

  const jime::RnnState bos = fx.scorer.initialState();
  const jime::ProductionScorer adapter(fx.scorer, fx.dict, nullptr, 3.0f,
                                       rule);

  const jime::RnnStepResult stemResult =
      adapter.step(bos, static_cast<jime::MorphemeId>(stem));
  const jime::Morpheme& stemM = fx.dict.at(stem);
  const jime::RnnStepResult stemDirect =
      fx.scorer.step(bos, jime::RnnStepInput{
                              stemM.rnnId, codepointLength(fx.dict, stem)});
  CHECK(stemResult.score == stemDirect.score);
  CHECK(stemResult.state.lastId == stemDirect.state.lastId);
  CHECK(stemResult.state.hidden == stemDirect.state.hidden);
  CHECK(stemResult.local_score == -2.5f);

  const jime::RnnStepResult nonStemResult =
      adapter.step(bos, static_cast<jime::MorphemeId>(nonStem));
  CHECK(nonStemResult.local_score == 0.0f);

  const jime::ProductionScorer defaultAdapter(fx.scorer, fx.dict);
  CHECK(defaultAdapter.stemPenalty() == 0.0f);
  CHECK(defaultAdapter.step(bos, static_cast<jime::MorphemeId>(stem))
            .local_score == 0.0f);
}

TEST_CASE("Unit16 case A-C16: adjective stems are outside the verb stem rule",
          "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  jime::StemRule rule;
  REQUIRE(jime::resolveStemRule(fx.env, fx.dict, 2.5f, &rule).isOk());
  const uint32_t adjectivePosId = resolvePosIdByName(fx, "形容詞");
  REQUIRE(adjectivePosId != 0);
  const size_t adjectiveStem =
      firstAdjectiveStem(fx, adjectivePosId, rule);
  const size_t verbNonStem = firstVerbRecord(fx, rule, false);
  REQUIRE(adjectiveStem != kNoIndex);
  REQUIRE(verbNonStem != kNoIndex);

  const jime::RnnState bos = fx.scorer.initialState();
  const jime::ProductionScorer adapter(fx.scorer, fx.dict, nullptr, 3.0f,
                                       rule);
  CHECK(adapter.step(bos, static_cast<jime::MorphemeId>(adjectiveStem))
            .local_score == 0.0f);
  CHECK(adapter.step(bos, static_cast<jime::MorphemeId>(verbNonStem))
            .local_score == 0.0f);
}

TEST_CASE("Unit16 case A-C17: batched stem scoring matches per-item step()",
          "[adapters]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  jime::StemRule rule;
  REQUIRE(jime::resolveStemRule(fx.env, fx.dict, 2.5f, &rule).isOk());
  const uint32_t adjectivePosId = resolvePosIdByName(fx, "形容詞");
  REQUIRE(adjectivePosId != 0);
  const size_t stem = firstVerbRecord(fx, rule, true);
  const size_t nonStem = firstVerbRecord(fx, rule, false);
  const size_t adjectiveStem = firstAdjectiveStem(fx, adjectivePosId, rule);
  REQUIRE(stem != kNoIndex);
  REQUIRE(nonStem != kNoIndex);
  REQUIRE(adjectiveStem != kNoIndex);

  const std::u32string input = jime::normalize("あ");
  REQUIRE(!input.empty());
  const jime::UnknownMorphemeGenerator gen(
      input, static_cast<uint32_t>(fx.dict.size()));
  const jime::ProductionScorer production(fx.scorer, fx.dict, &gen, 3.0f,
                                          rule);
  const jime::RnnState bos = production.initialState();

  const jime::MorphemeId synthetic = gen.baseId();
  REQUIRE(synthetic == fx.dict.size());
  const std::vector<jime::MorphemeId> ids{
      static_cast<jime::MorphemeId>(stem),
      static_cast<jime::MorphemeId>(nonStem),
      static_cast<jime::MorphemeId>(adjectiveStem), synthetic};
  const std::vector<const jime::RnnState*> states{&bos};
  std::vector<jime::BatchRequest> requests;
  for (const jime::MorphemeId id : ids) {
    requests.push_back({0u, id});
  }

  const std::vector<jime::RnnStepResult> batch =
      production.stepBatch(states, requests);
  REQUIRE(batch.size() == requests.size());
  for (size_t i = 0; i < requests.size(); ++i) {
    INFO("request " << i << " morpheme " << requests[i].morpheme);
    const jime::RnnStepResult expected =
        production.step(bos, requests[i].morpheme);
    CHECK(batch[i].score == expected.score);
    CHECK(batch[i].local_score == expected.local_score);
    CHECK(batch[i].state.lastId == expected.state.lastId);
    REQUIRE(batch[i].state.hidden.size() == expected.state.hidden.size());
    CHECK(batch[i].state.hidden == expected.state.hidden);
  }
  CHECK(batch[0].local_score == -2.5f);
  CHECK(batch[1].local_score == 0.0f);
  CHECK(batch[2].local_score == 0.0f);
  CHECK(batch[3].local_score == -6.0f);
}
