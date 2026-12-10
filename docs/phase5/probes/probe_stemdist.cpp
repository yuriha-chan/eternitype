// probe_stemdist: fact-finding for the Stage-B stem penalty (IMPLPLAN-16
// §4.6). Decodes the lead-amended sweep {はし, おも, み, ね, き, い} with the
// production adapter chain and penalty 0, classifies every candidate as
// stem / noun / other, and derives the S_local magnitude needed to rank verb
// stems below noun parses. No assertions: this is a probe, not a test.
//
// Build (from repo root; adapter-test source set + jpp link group):
//   g++ -std=c++17 -O2 -ffast-math -Iinclude -Ithird_party/jumanpp/libs \
//     -Ithird_party/jumanpp/src -Ibuild/eternitype/jpp/src/core/cfg \
//     -Ibuild/eternitype/jpp/src/util/cfg \
//     -Ithird_party/jumanpp/libs/pathie-cpp/include -Ithird_party/utf8proc \
//     -o /tmp/opencode/probe_stemdist probe_stemdist.cpp \
//     src/decoder/adapters.cpp src/decoder/beam_decoder.cpp \
//     src/constraint/constraint.cpp src/constraint/unknown.cpp \
//     src/scorer/rnn_scorer.cpp src/dictionary/reading_index.cpp \
//     src/dictionary/morphemes.cpp src/util/normalize.cpp \
//     -Wl,--start-group build/eternitype/jpp/src/core/libjpp_core.a \
//     build/eternitype/jpp/src/jumandic/libjpp_jumandic.a \
//     build/eternitype/jpp/src/rnn/libjpp_rnn.a \
//     build/eternitype/jpp/src/util/libjpp_util.a \
//     build/eternitype/jpp/libs/pathie-cpp/libpathie.a \
//     build/eternitype/libutf8proc_static.a -Wl,--end-group -lpthread

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/dic/dic_entries.h"
#include "core/dic/dictionary.h"
#include "core/dic/field_reader.h"
#include "core/env.h"

#include "eternitype/adapters.h"
#include "eternitype/constraint.h"
#include "eternitype/decoder.h"
#include "eternitype/morphemes.h"
#include "eternitype/normalize.h"
#include "eternitype/reading_index.h"
#include "eternitype/rnn_scorer.h"
#include "eternitype/unknown.h"

namespace core = jumanpp::core;
namespace dic = jumanpp::core::dic;
namespace jime = eternitype;
using jumanpp::StringPiece;

namespace {

constexpr size_t kNoIndex = static_cast<size_t>(-1);

std::string utf8Of(const StringPiece& sp) {
  return std::string(sp.data(), sp.size());
}

uint32_t codepointLength(const jime::MorphemeDictionary& d, size_t idx) {
  return static_cast<uint32_t>(
      jime::normalize(utf8Of(d.reading(idx))).size());
}

// Probe-local id resolver: raw pos storage position of `name`, then the
// first dictionary record carrying it (the resolveStemRule shape, §2.3).
uint32_t resolvePosId(const jime::MorphemeDictionary& d,
                      const core::dic::DictionaryHolder& holder,
                      const char* name) {
  const dic::DictionaryField* field = holder.fieldByName(StringPiece("pos"));
  if (field == nullptr) return 0;
  dic::impl::StringStorageTraversal trav{field->strings};
  StringPiece sp;
  while (trav.next(&sp)) {
    if (utf8Of(sp) != name) continue;
    const int32_t raw = trav.position();
    for (size_t i = 0; i < d.size(); ++i) {
      if (d.at(i).posPtr == raw) return d.at(i).pos;
    }
    return 0;
  }
  return 0;
}

bool isStemRecord(const jime::MorphemeDictionary& d, jime::MorphemeId id,
                  const jime::StemRule& rule) {
  if (id >= d.size()) return false;
  const jime::Morpheme& m = d.at(id);
  return m.pos == rule.posId && m.conjForm == rule.conjFormId;
}

bool isNounRecord(const jime::MorphemeDictionary& d, jime::MorphemeId id,
                  uint32_t nounId) {
  return id < d.size() && d.at(id).pos == nounId;
}

enum class CandidateClass { Stem, Noun, Other };

const char* className(CandidateClass c) {
  switch (c) {
    case CandidateClass::Stem:
      return "stem";
    case CandidateClass::Noun:
      return "noun";
    default:
      return "other";
  }
}

CandidateClass classify(const jime::Candidate& c,
                        const jime::MorphemeDictionary& d,
                        const jime::StemRule& rule, uint32_t nounId) {
  bool hasStem = false;
  bool allNoun = !c.morphemes.empty();
  for (const jime::MorphemeId id : c.morphemes) {
    hasStem = hasStem || isStemRecord(d, id, rule);
    allNoun = allNoun && isNounRecord(d, id, nounId);
  }
  if (hasStem) return CandidateClass::Stem;
  if (allNoun) return CandidateClass::Noun;
  return CandidateClass::Other;
}

size_t findBySurfaceReading(const jime::MorphemeDictionary& d,
                            const char* surface, const char* reading) {
  for (size_t i = 0; i < d.size(); ++i) {
    if (utf8Of(d.surface(i)) != surface) continue;
    if (utf8Of(d.reading(i)) != reading) continue;
    return i;
  }
  return kNoIndex;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string modelPath =
      argc > 1 ? argv[1] : "third_party/jumanpp/model/jumandic.jppmdl";

  jime::MorphemeDictionary dictionary;
  core::JumanppEnv env;
  if (!env.loadModel(StringPiece(modelPath)).isOk()) {
    std::fprintf(stderr, "loadModel failed: %s\n", modelPath.c_str());
    return 2;
  }
  if (!jime::MorphemeDictionary::load(&env, &dictionary).isOk()) {
    std::fprintf(stderr, "MorphemeDictionary::load failed\n");
    return 2;
  }
  jime::RnnScorer rnn;
  if (!jime::RnnScorer::load(&env, &rnn).isOk()) {
    std::fprintf(stderr, "RnnScorer::load failed\n");
    return 2;
  }
  jime::RnnVocabStats stats;
  if (!rnn.buildVocabMap(&dictionary, &stats).isOk()) {
    std::fprintf(stderr, "buildVocabMap failed\n");
    return 2;
  }
  jime::ReadingIndex index;
  if (!jime::ReadingIndex::build(dictionary, &index).isOk()) {
    std::fprintf(stderr, "ReadingIndex::build failed\n");
    return 2;
  }

  jime::StemRule rule;
  if (!jime::resolveStemRule(env, dictionary, 0.0f, &rule).isOk()) {
    std::fprintf(stderr, "resolveStemRule failed\n");
    return 2;
  }
  size_t stemRecordCount = 0;
  for (size_t i = 0; i < dictionary.size(); ++i) {
    if (isStemRecord(dictionary, static_cast<jime::MorphemeId>(i), rule)) {
      ++stemRecordCount;
    }
  }
  const uint32_t nounId = resolvePosId(dictionary, env.coreHolder()->dic(),
                                       "名詞");
  std::printf("resolved stem rule: posId=%u conjFormId=%u penalty=%.1f\n",
              rule.posId, rule.conjFormId, rule.penalty);
  std::printf("dictionary records matching stem rule: %zu\n",
              stemRecordCount);
  std::printf("resolved 名詞 pos id: %u\n\n", nounId);
  if (nounId == 0) {
    std::fprintf(stderr, "名詞 pos id was not resolved\n");
    return 2;
  }

  const char* const sweep[] = {"はし", "おも", "み", "ね", "き", "い"};
  const jime::ConversionOptions options{512, 1000, 1.0f, 0.0f, 1.0f};

  struct InputTotals {
    std::string input;
    size_t stemCount = 0;
    size_t nounCount = 0;
    float maxStem = 0.0f;
    float minNoun = 0.0f;
    float required = 0.0f;
  };
  std::vector<InputTotals> totals;
  float requiredPenalty = 0.0f;

  for (const char* raw : sweep) {
    const std::u32string input = jime::normalize(raw);
    std::printf("== INPUT '%s' ==\n", raw);

    jime::UnknownMorphemeGenerator gen{
        input, static_cast<jime::MorphemeId>(dictionary.size())};
    jime::ExactReadingWithFallbackConstraint constraint{index, input, gen};
    jime::ProductionScorer production{rnn, dictionary, &gen, 3.0f, rule};
    jime::DictionarySurfaces surfaces{dictionary, &gen};
    jime::BeamDecoder decoder{production, surfaces};
    const std::vector<jime::Candidate> candidates =
        decoder.decode(constraint, options);

    std::vector<float> stemTotals;
    std::vector<float> nounTotals;
    for (const jime::Candidate& c : candidates) {
      const CandidateClass cls =
          classify(c, dictionary, rule, nounId);
      if (cls == CandidateClass::Stem) stemTotals.push_back(c.score);
      if (cls == CandidateClass::Noun) nounTotals.push_back(c.score);
      std::printf("  [%s] surface='%s' score=%.5f rnn_score=%.5f "
                  "local_score=%.5f morphemes=",
                  className(cls), c.surface.c_str(), c.score, c.rnn_score,
                  c.local_score);
      for (size_t k = 0; k < c.morphemes.size(); ++k) {
        std::printf("%s%u", k == 0 ? "" : ",", c.morphemes[k]);
      }
      std::printf("\n");
    }

    InputTotals row;
    row.input = raw;
    row.stemCount = stemTotals.size();
    row.nounCount = nounTotals.size();
    if (!stemTotals.empty()) {
      row.maxStem = *std::max_element(stemTotals.begin(), stemTotals.end());
    }
    if (!nounTotals.empty()) {
      row.minNoun = *std::min_element(nounTotals.begin(), nounTotals.end());
    }
    if (!stemTotals.empty() && !nounTotals.empty()) {
      row.required = std::max(0.0f, row.maxStem - row.minNoun);
    }
    requiredPenalty = std::max(requiredPenalty, row.required);
    totals.push_back(row);
    std::printf("\n");
  }

  std::printf("== required penalty per input ==\n");
  std::printf("%-8s %6s %6s %12s %12s %12s\n", "input", "stem", "noun",
              "maxStem", "minNoun", "required");
  for (const InputTotals& row : totals) {
    std::printf("%-8s %6zu %6zu ", row.input.c_str(), row.stemCount,
                row.nounCount);
    if (row.stemCount == 0) {
      std::printf("%12s ", "n/a");
    } else {
      std::printf("%12.5f ", row.maxStem);
    }
    if (row.nounCount == 0) {
      std::printf("%12s ", "n/a");
    } else {
      std::printf("%12.5f ", row.minNoun);
    }
    std::printf("%12.5f\n", row.required);
  }
  const float recommended =
      std::ceil(requiredPenalty * 2.0f) / 2.0f;
  std::printf("\nrequiredPenalty = %.5f\n", requiredPenalty);
  std::printf("recommended default (0.5 grid) = %.1f\n", recommended);
  std::printf("plan default 3.0f accepted: %s\n",
              requiredPenalty <= 3.0f ? "YES" : "NO");

  const jime::RnnState bos = rnn.initialState();
  const auto printStep = [&](const char* label, size_t idx) {
    if (idx == kNoIndex) {
      std::printf("%s: record not found\n", label);
      return;
    }
    const jime::Morpheme& m = dictionary.at(idx);
    const jime::RnnStepResult step =
        rnn.step(bos, jime::RnnStepInput{m.rnnId,
                                         codepointLength(dictionary, idx)});
    std::printf("%s id=%zu surface='%s' reading='%s' pos=%u conjForm=%u "
                "step=%.5f\n",
                label, idx, utf8Of(dictionary.surface(idx)).c_str(),
                utf8Of(dictionary.reading(idx)).c_str(), m.pos, m.conjForm,
                step.score);
  };

  std::printf("\n== direct RnnScorer::step from BOS ==\n");
  const size_t walkStem = findBySurfaceReading(dictionary, "走", "はし");
  printStep("走:はし (stem)", walkStem);
  const char* const nounSurfaces[] = {"橋", "箸", "端"};
  std::vector<float> nounSteps;
  float stemStep = 0.0f;
  bool haveStemStep = false;
  if (walkStem != kNoIndex) {
    const jime::Morpheme& m = dictionary.at(walkStem);
    stemStep =
        rnn.step(bos, jime::RnnStepInput{m.rnnId,
                                         codepointLength(dictionary, walkStem)})
            .score;
    haveStemStep = true;
  }
  for (const char* surface : nounSurfaces) {
    const size_t idx = findBySurfaceReading(dictionary, surface, "はし");
    printStep(surface, idx);
    if (idx != kNoIndex) {
      const jime::Morpheme& m = dictionary.at(idx);
      nounSteps.push_back(
          rnn.step(bos, jime::RnnStepInput{m.rnnId,
                                           codepointLength(dictionary, idx)})
              .score);
    }
  }
  if (haveStemStep && !nounSteps.empty()) {
    const float minNounStep =
        *std::min_element(nounSteps.begin(), nounSteps.end());
    const float primaryRequired =
        std::max(0.0f, stemStep - minNounStep);
    std::printf("primary comparison: 走:はし step=%.5f, lowest noun step="
                "%.5f, required=%.5f\n",
                stemStep, minNounStep, primaryRequired);
  }
  return 0;
}
