// IMPLPLAN-13 pre-validation probe: the engine convert() algorithm
// (design §13) over the live model, BEFORE the unit's RED delegation.
// Validates the two ranking-adjacent test pins:
//   P1: きょうはいしゃにいく -> >=1 candidate with all-dictionary ids
//   P2: コンピューター -> >=1 all-dictionary candidate (single record,
//       stock 06-コンピューター.txt), internal katakana normalization
// Also records candidate shapes for the §17.4 inputs + no-match + empty.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "core/env.h"

#include "jumanpp_ime/adapters.h"
#include "jumanpp_ime/constraint.h"
#include "jumanpp_ime/decoder.h"
#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/normalize.h"
#include "jumanpp_ime/reading_index.h"
#include "jumanpp_ime/rnn_scorer.h"
#include "jumanpp_ime/unknown.h"

namespace jime = jumanpp::ime;
namespace jpp = jumanpp;

#define CHECK_ST(expr)                                              \
  do {                                                              \
    jpp::Status _s = (expr);                                         \
    if (!_s.isOk()) {                                               \
      std::fprintf(stderr, "FATAL %s: %s\n", #expr,                 \
                   _s.message().str().c_str());                     \
      std::exit(1);                                                  \
    }                                                               \
  } while (0)

namespace {

struct EngineStack {
  jpp::core::JumanppEnv env;
  jime::MorphemeDictionary dic;
  jime::RnnScorer rnn;
  jime::ReadingIndex index;

  void load(const std::string& modelPath) {
    CHECK_ST(env.loadModel(jpp::StringPiece{modelPath}));
    CHECK_ST(jime::MorphemeDictionary::load(&env, &dic));
    CHECK_ST(jime::RnnScorer::load(&env, &rnn));
    jime::RnnVocabStats stats;
    CHECK_ST(rnn.buildVocabMap(&dic, &stats));
    std::fprintf(stderr, "[load] total=%llu knownHits=%llu knownMisses=%llu\n",
                 (unsigned long long)stats.total,
                 (unsigned long long)stats.knownHits,
                 (unsigned long long)stats.knownMisses);
    CHECK_ST(jime::ReadingIndex::build(dic, &index));
  }

  // The engine convert() algorithm, verbatim from IMPLPLAN-13 §4.2.
  std::vector<jime::Candidate> convert(const std::string& raw) const {
    std::u32string norm = jime::normalize(raw);
    jime::UnknownMorphemeGenerator gen{norm, (uint32_t)dic.size()};
    jime::ExactReadingWithFallbackConstraint constraint{index, norm, gen};
    jime::ProductionScorer scorer{rnn, dic, &gen, 3.0f};
    jime::DictionarySurfaces surfaces{dic, &gen};
    jime::BeamDecoder decoder{scorer, surfaces};
    jime::ConversionOptions opts;  // defaults: beam 64, nbest 10
    return decoder.decode(constraint, opts);
  }
};

void report(const EngineStack& es, const std::string& raw) {
  auto cands = es.convert(raw);
  auto norm = jime::normalize(raw);
  std::printf("=== input[%s] norm[%s] len=%zu cands=%zu\n", raw.c_str(),
              jime::toUtf8(norm).c_str(), norm.size(), cands.size());
  size_t allDic = 0, anySyn = 0;
  for (size_t i = 0; i < cands.size(); ++i) {
    const auto& c = cands[i];
    size_t syn = 0;
    std::u32string readings;
    for (auto id : c.morphemes) {
      if (id >= es.dic.size()) ++syn;
      readings += (id >= es.dic.size())
                      ? norm.substr(id - es.dic.size(), 1)
                      : jime::normalize(std::string_view(
                            es.dic.reading(id).data(),
                            es.dic.reading(id).size()));
    }
    if (syn == 0) ++allDic;
    if (syn > 0) ++anySyn;
    bool autocheck = readings == norm;
    std::printf(
        "  #%zu score=%.6f rnn=%.6f local=%.6f syn=%zu/%zu autocheck=%d "
        "surface=[%s] ids=[",
        i, c.score, c.rnn_score, c.local_score, syn, c.morphemes.size(),
        (int)autocheck, c.surface.c_str());
    for (auto id : c.morphemes) std::printf("%u ", id);
    std::printf("]\n");
  }
  std::printf("  SUMMARY allDicCandidates=%zu anySynCandidates=%zu\n", allDic,
              anySyn);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: probe_engine <model.jppmdl>\n");
    return 2;
  }
  EngineStack es;
  es.load(argv[1]);

  report(es, "きょうはいしゃにいく");   // P1
  report(es, "コンピューター");        // P2
  report(es, "はし");
  report(es, "ほんをよんだ");
  report(es, "てすとようみとうろくご");
  report(es, "とうきょうだいがく");
  report(es, "にわにはにわにわとりがいる");
  report(es, "\xdb\xb0\xdb\xb0\xdb\xb0");  // U+0660 x3, no-match
  report(es, "");                          // empty
  report(es, "\xff\xfe\x80");              // invalid UTF-8, total-function
  return 0;
}
