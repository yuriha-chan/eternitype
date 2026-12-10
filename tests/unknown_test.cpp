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

// Unit 11 (Phase 3): §11 unknown-word fallback tests. IMPLPLAN-11 §6 is the
// binding case matrix (U-C1–U-C12). Live model, structure only: every input
// class is verified through the model before use, and fragment readings come
// from the generator table (synthetic ids never touch MorphemeDictionary).
#include <catch.hpp>

#include "eternitype/adapters.h"
#include "eternitype/constraint.h"
#include "eternitype/decoder.h"
#include "eternitype/morphemes.h"
#include "eternitype/normalize.h"
#include "eternitype/reading_index.h"
#include "eternitype/rnn_scorer.h"
#include "eternitype/unknown.h"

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
  if (sp.empty()) {
    return std::string();
  }
  return std::string(sp.data(), sp.size());
}

std::u32string normalizedReading(const jime::MorphemeDictionary& dic,
                                 size_t idx) {
  return jime::normalize(utf8Of(dic.reading(idx)));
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

std::u32string unknownOnlyInput() {
  return jime::normalize(jime::toUtf8(U"\u0660\u0660\u0660"));
}

std::u32string coveredPrefixInput() {
  return jime::normalize("はし");
}

std::u32string unknownSuffixInput() {
  return jime::normalize(jime::toUtf8(U"\u0660\u0660"));
}

std::vector<jime::Candidate> pureDecode(const SharedFixture& fx,
                                        const std::u32string& input) {
  const jime::ExactReadingConstraint constraint(fx.index, input);
  const jime::ProductionScorer production(fx.scorer, fx.dict);
  const jime::DictionarySurfaces surfaces(fx.dict);
  const jime::BeamDecoder decoder(production, surfaces);
  return decoder.decode(constraint, jime::ConversionOptions{});
}

bool isDictionaryFree(const SharedFixture& fx, const std::u32string& input) {
  for (size_t offset = 0; offset < input.size(); ++offset) {
    if (!fx.index.commonPrefixSearch(input, offset).empty()) {
      return false;
    }
  }
  return true;
}

// Synthetic ids branch to the generator table only; dictionary ids keep the
// Unit-10 reading/surface derivation.
std::u32string readingFor(const jime::MorphemeDictionary& dic,
                          const jime::UnknownMorphemeGenerator& gen,
                          jime::MorphemeId id) {
  if (id < dic.size()) {
    return normalizedReading(dic, id);
  }
  return jime::normalize(utf8Of(gen.fragment(id - dic.size())));
}

std::string surfaceFor(const jime::MorphemeDictionary& dic,
                       const jime::UnknownMorphemeGenerator& gen,
                       jime::MorphemeId id) {
  if (id < dic.size()) {
    return utf8Of(dic.surface(id));
  }
  return utf8Of(gen.fragment(id - dic.size()));
}

void checkCandidateTrace(const jime::Candidate& candidate,
                         const std::u32string& input,
                         const SharedFixture& fx,
                         const jime::UnknownMorphemeGenerator& gen) {
  std::u32string readingConcat;
  std::string surfaceConcat;
  for (const jime::MorphemeId id : candidate.morphemes) {
    readingConcat += readingFor(fx.dict, gen, id);
    surfaceConcat += surfaceFor(fx.dict, gen, id);
  }
  CHECK(readingConcat == input);
  CHECK(candidate.surface == surfaceConcat);
  CHECK(std::isfinite(candidate.score));
  CHECK(std::isfinite(candidate.rnn_score));
}

void checkDistinctSurfaces(const std::vector<jime::Candidate>& result) {
  for (size_t i = 0; i < result.size(); ++i) {
    for (size_t j = i + 1; j < result.size(); ++j) {
      CHECK(result[i].surface != result[j].surface);
    }
  }
}

}  // namespace

TEST_CASE("Unit11 case U-C1: generator table mirrors the unknown input",
          "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = unknownOnlyInput();
  REQUIRE(!input.empty());
  REQUIRE(isDictionaryFree(fx, input));
  REQUIRE(pureDecode(fx, input).empty());

  const jime::UnknownMorphemeGenerator gen(
      input, static_cast<uint32_t>(fx.dict.size()));

  REQUIRE(gen.baseId() == fx.dict.size());
  REQUIRE(gen.inputLength() == input.size());
  REQUIRE(gen.fragmentCount() == input.size());
  for (size_t i = 0; i < gen.fragmentCount(); ++i) {
    INFO("fragment " << i);
    CHECK(gen.fragmentCodepoints(i) == 1);
    CHECK(!gen.fragment(i).empty());
  }
}

TEST_CASE("Unit11 case U-C2: generator expands one 1-cp fallback per position",
          "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = unknownOnlyInput();
  REQUIRE(!input.empty());
  REQUIRE(isDictionaryFree(fx, input));

  const jime::UnknownMorphemeGenerator gen(
      input, static_cast<uint32_t>(fx.dict.size()));

  for (size_t i = 0; i < input.size(); ++i) {
    INFO("position " << i);
    const std::vector<jime::Transition> transitions =
        gen.expand(jime::ConstraintState{i});
    REQUIRE(transitions.size() == 1);
    CHECK(transitions[0].morpheme == gen.baseId() + i);
    CHECK(transitions[0].next_state.value == i + 1);
    CHECK(transitions[0].penalty == 0.0f);
  }
  CHECK(gen.expand(jime::ConstraintState{input.size()}).empty());
}

TEST_CASE("Unit11 case U-C3: composite appends the fallback to the union",
          "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string covered = coveredPrefixInput();
  REQUIRE(!covered.empty());
  REQUIRE(!pureDecode(fx, covered).empty());

  const jime::UnknownMorphemeGenerator coveredGen(
      covered, static_cast<uint32_t>(fx.dict.size()));
  const jime::ExactReadingConstraint exact(fx.index, covered);
  const jime::ExactReadingWithFallbackConstraint composite(fx.index, covered,
                                                           coveredGen);

  const std::vector<jime::Transition> dictionaryTransitions =
      exact.expand(exact.initial());
  REQUIRE(!dictionaryTransitions.empty());
  const std::vector<jime::Transition> unionTransitions =
      composite.expand(composite.initial());

  REQUIRE(unionTransitions.size() == dictionaryTransitions.size() + 1);
  for (size_t i = 0; i < dictionaryTransitions.size(); ++i) {
    INFO("dictionary transition " << i);
    CHECK(unionTransitions[i].morpheme == dictionaryTransitions[i].morpheme);
    CHECK(unionTransitions[i].next_state.value ==
          dictionaryTransitions[i].next_state.value);
    CHECK(unionTransitions[i].penalty == dictionaryTransitions[i].penalty);
  }
  const jime::Transition& fallback = unionTransitions.back();
  CHECK(fallback.morpheme == coveredGen.baseId());
  CHECK(fallback.next_state.value == 1);
  CHECK(fallback.penalty == 0.0f);

  CHECK(composite.inputLength() == covered.size());
  CHECK(composite.accepting(jime::ConstraintState{covered.size()}));
  CHECK(!composite.accepting(jime::ConstraintState{0}));

  const std::u32string uncovered = unknownOnlyInput();
  REQUIRE(!uncovered.empty());
  REQUIRE(isDictionaryFree(fx, uncovered));
  REQUIRE(pureDecode(fx, uncovered).empty());

  const jime::UnknownMorphemeGenerator uncoveredGen(
      uncovered, static_cast<uint32_t>(fx.dict.size()));
  const jime::ExactReadingConstraint exactUncovered(fx.index, uncovered);
  const jime::ExactReadingWithFallbackConstraint compositeUncovered(
      fx.index, uncovered, uncoveredGen);

  CHECK(exactUncovered.expand(exactUncovered.initial()).empty());
  const std::vector<jime::Transition> uncoveredTransitions =
      compositeUncovered.expand(compositeUncovered.initial());
  REQUIRE(uncoveredTransitions.size() == 1);
  CHECK(uncoveredTransitions[0].morpheme == uncoveredGen.baseId());
  CHECK(uncoveredTransitions[0].next_state.value == 1);
  CHECK(uncoveredTransitions[0].penalty == 0.0f);
}

TEST_CASE("Unit11 case U-C4: scorer adapter delegates unknown ids to the LM",
          "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = unknownOnlyInput();
  REQUIRE(!input.empty());
  REQUIRE(isDictionaryFree(fx, input));

  const float penalty = 2.5f;
  const jime::UnknownMorphemeGenerator gen(
      input, static_cast<uint32_t>(fx.dict.size()));
  const jime::ProductionScorer adapter(fx.scorer, fx.dict, &gen, penalty);

  const jime::RnnState bos = fx.scorer.initialState();
  REQUIRE(!bos.hidden.empty());
  for (size_t i = 0; i < input.size(); ++i) {
    INFO("unknown fragment " << i);
    const jime::MorphemeId id = gen.baseId() + static_cast<jime::MorphemeId>(i);
    const jumanpp::StringPiece fragment = gen.fragment(i);
    jime::RnnStepInput expectedInput;
    expectedInput.rnnId =
        static_cast<uint32_t>(fx.scorer.resolveUnknownId(fragment));
    expectedInput.numCodepoints = gen.fragmentCodepoints(i);
    const jime::RnnStepResult expected = fx.scorer.step(bos, expectedInput);
    const jime::RnnStepResult actual = adapter.step(bos, id);

    REQUIRE(actual.state.hidden == expected.state.hidden);
    CHECK(actual.state.lastId == expected.state.lastId);
    CHECK(actual.score == expected.score);
    CHECK(actual.local_score == -penalty * kExpectedOneMoraFactor);
  }

  const size_t hit = firstKnownHit(fx);
  REQUIRE(hit != kNoIndex);
  const jime::RnnStepResult dictionaryResult =
      adapter.step(bos, static_cast<jime::MorphemeId>(hit));
  CHECK(dictionaryResult.local_score == 0.0f);
}

TEST_CASE("Unit11 case U-C5: surfaces view synthetic fragments and keep "
          "dictionary bytes", "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = unknownOnlyInput();
  REQUIRE(!input.empty());
  REQUIRE(isDictionaryFree(fx, input));

  const jime::UnknownMorphemeGenerator gen(
      input, static_cast<uint32_t>(fx.dict.size()));
  const jime::DictionarySurfaces surfaces(fx.dict, &gen);

  for (size_t i = 0; i < input.size(); ++i) {
    INFO("fragment " << i);
    const jumanpp::StringPiece fragment = gen.fragment(i);
    const std::string expected = jime::toUtf8(std::u32string(1, input[i]));
    CHECK(utf8Of(fragment) == expected);
    REQUIRE(!fragment.empty());
    CHECK(utf8Of(fragment) ==
          std::string(surfaces.surface(gen.baseId() +
                                       static_cast<jime::MorphemeId>(i))));
  }

  const size_t hit = firstKnownHit(fx);
  REQUIRE(hit != kNoIndex);
  CHECK(std::string(surfaces.surface(static_cast<jime::MorphemeId>(hit))) ==
        utf8Of(fx.dict.surface(hit)));
}

TEST_CASE("Unit11 case U-C6: unknown-only input converts via the fallback",
          "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = unknownOnlyInput();
  REQUIRE(!input.empty());
  REQUIRE(isDictionaryFree(fx, input));
  REQUIRE(pureDecode(fx, input).empty());

  const float penalty = 2.5f;
  const jime::UnknownMorphemeGenerator gen(
      input, static_cast<uint32_t>(fx.dict.size()));
  const jime::ExactReadingWithFallbackConstraint constraint(fx.index, input,
                                                            gen);
  const jime::ProductionScorer production(fx.scorer, fx.dict, &gen, penalty);
  const jime::DictionarySurfaces surfaces(fx.dict, &gen);
  const jime::BeamDecoder decoder(production, surfaces);
  const std::vector<jime::Candidate> result =
      decoder.decode(constraint, jime::ConversionOptions{});

  REQUIRE(!result.empty());
  for (size_t i = 0; i < result.size(); ++i) {
    INFO("candidate " << i << " of " << result.size());
    const jime::Candidate& candidate = result[i];
    CHECK(candidate.morphemes.size() == input.size());
    for (const jime::MorphemeId id : candidate.morphemes) {
      CHECK(id >= gen.baseId());
    }
    checkCandidateTrace(candidate, input, fx, gen);
    CHECK(candidate.surface == jime::toUtf8(input));
    CHECK(candidate.local_score ==
          -penalty * kExpectedOneMoraFactor * static_cast<float>(input.size()));
  }
  checkDistinctSurfaces(result);
}

TEST_CASE("Unit11 case U-C7: mixed covered-prefix plus unknown suffix converts",
          "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string prefix = coveredPrefixInput();
  const std::u32string suffix = unknownSuffixInput();
  REQUIRE(!prefix.empty());
  REQUIRE(!suffix.empty());
  REQUIRE(!pureDecode(fx, prefix).empty());
  REQUIRE(isDictionaryFree(fx, suffix));
  REQUIRE(pureDecode(fx, suffix).empty());

  const std::u32string input = prefix + suffix;
  REQUIRE(pureDecode(fx, input).empty());

  const float penalty = 2.5f;
  const jime::UnknownMorphemeGenerator gen(
      input, static_cast<uint32_t>(fx.dict.size()));
  const jime::ExactReadingWithFallbackConstraint constraint(fx.index, input,
                                                            gen);
  const jime::ProductionScorer production(fx.scorer, fx.dict, &gen, penalty);
  const jime::DictionarySurfaces surfaces(fx.dict, &gen);
  const jime::BeamDecoder decoder(production, surfaces);
  const std::vector<jime::Candidate> result =
      decoder.decode(constraint, jime::ConversionOptions{});

  REQUIRE(!result.empty());
  for (size_t i = 0; i < result.size(); ++i) {
    INFO("candidate " << i << " of " << result.size());
    checkCandidateTrace(result[i], input, fx, gen);
  }
  checkDistinctSurfaces(result);
}

TEST_CASE("Unit11 case U-C8: extreme penalty selects a dictionary-only top-1",
          "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = coveredPrefixInput();
  REQUIRE(!input.empty());
  REQUIRE(!pureDecode(fx, input).empty());

  const float penalty = 1.0e6f;
  const jime::UnknownMorphemeGenerator gen(
      input, static_cast<uint32_t>(fx.dict.size()));
  const jime::ExactReadingWithFallbackConstraint constraint(fx.index, input,
                                                            gen);
  const jime::ProductionScorer production(fx.scorer, fx.dict, &gen, penalty);
  const jime::DictionarySurfaces surfaces(fx.dict, &gen);
  const jime::BeamDecoder decoder(production, surfaces);

  bool fallbackAvailable = false;
  for (const jime::Transition& transition :
       constraint.expand(constraint.initial())) {
    if (transition.morpheme >= gen.baseId()) {
      fallbackAvailable = true;
    }
  }
  REQUIRE(fallbackAvailable);

  const std::vector<jime::Candidate> result =
      decoder.decode(constraint, jime::ConversionOptions{});

  REQUIRE(!result.empty());
  for (const jime::MorphemeId id : result.front().morphemes) {
    CHECK(id < fx.dict.size());
  }
}

TEST_CASE("Unit11 case U-C9: zero penalty still converts and keeps structure",
          "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = coveredPrefixInput();
  REQUIRE(!input.empty());
  REQUIRE(!pureDecode(fx, input).empty());

  const float penalty = 0.0f;
  const jime::UnknownMorphemeGenerator gen(
      input, static_cast<uint32_t>(fx.dict.size()));
  const jime::ExactReadingWithFallbackConstraint constraint(fx.index, input,
                                                            gen);
  const jime::ProductionScorer production(fx.scorer, fx.dict, &gen, penalty);
  const jime::DictionarySurfaces surfaces(fx.dict, &gen);
  const jime::BeamDecoder decoder(production, surfaces);
  const std::vector<jime::Candidate> result =
      decoder.decode(constraint, jime::ConversionOptions{});

  REQUIRE(!result.empty());
  for (size_t i = 0; i < result.size(); ++i) {
    INFO("candidate " << i << " of " << result.size());
    checkCandidateTrace(result[i], input, fx, gen);
    CHECK(result[i].local_score == 0.0f);
  }
}

TEST_CASE("Unit11 case U-C10: scorer exposes the default unknown penalty",
          "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const jime::ProductionScorer defaulted(fx.scorer, fx.dict);
  CHECK(defaulted.unknownPenalty() == 3.0f);

  const jime::ProductionScorer explicitNull(fx.scorer, fx.dict, nullptr);
  CHECK(explicitNull.unknownPenalty() == 3.0f);
}

TEST_CASE("Unit11 case U-C11: empty input via the composite is one empty "
          "candidate", "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input;
  const jime::UnknownMorphemeGenerator gen(
      input, static_cast<uint32_t>(fx.dict.size()));
  const jime::ExactReadingWithFallbackConstraint constraint(fx.index, input,
                                                            gen);
  const jime::ProductionScorer production(fx.scorer, fx.dict, &gen, 2.5f);
  const jime::DictionarySurfaces surfaces(fx.dict, &gen);
  const jime::BeamDecoder decoder(production, surfaces);
  const std::vector<jime::Candidate> result =
      decoder.decode(constraint, jime::ConversionOptions{});

  REQUIRE(result.size() == 1);
  CHECK(result[0].surface.empty());
  CHECK(result[0].morphemes.empty());
  CHECK(result[0].local_score == 0.0f);
}

TEST_CASE("Unit11 case U-C12: dictionary-only adapters stay intact",
          "[unknown]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.ok());

  const std::u32string input = coveredPrefixInput();
  REQUIRE(!input.empty());
  REQUIRE(!pureDecode(fx, input).empty());

  const jime::ExactReadingConstraint constraint(fx.index, input);
  const jime::ProductionScorer production(fx.scorer, fx.dict);
  const jime::DictionarySurfaces surfaces(fx.dict);
  const jime::BeamDecoder decoder(production, surfaces);
  const std::vector<jime::Candidate> result =
      decoder.decode(constraint, jime::ConversionOptions{});

  REQUIRE(!result.empty());
  for (size_t i = 0; i < result.size(); ++i) {
    INFO("candidate " << i << " of " << result.size());
    std::u32string readingConcat;
    std::string surfaceConcat;
    for (const jime::MorphemeId id : result[i].morphemes) {
      CHECK(id < fx.dict.size());
      readingConcat += normalizedReading(fx.dict, id);
      surfaceConcat += utf8Of(fx.dict.surface(id));
    }
    CHECK(readingConcat == input);
    CHECK(result[i].surface == surfaceConcat);
    CHECK(std::isfinite(result[i].score));
    CHECK(result[i].local_score == 0.0f);
  }
}
