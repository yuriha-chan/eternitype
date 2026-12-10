// One-off audit probe (Unit 10 C4 strengthening): does the live model contain
// known-miss (rnnId == unkId) records whose normalized READING and SURFACE
// differ in codepoint count? Such records make C4 substitution-proof (an
// adapter using surface length instead of reading length would score them
// differently via the unk-exception penalty).
#include <cstdio>
#include <string>

#include "core/env.h"
#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/normalize.h"
#include "jumanpp_ime/rnn_scorer.h"
#include "util/string_piece.h"

namespace jime = jumanpp::ime;

static std::string utf8Of(const jumanpp::StringPiece& sp) {
  return std::string(sp.data(), sp.size());
}

int main() {
  jumanpp::core::JumanppEnv env;
  if (!env.loadModel("third_party/jumanpp/model/jumandic.jppmdl").isOk()) {
    std::fprintf(stderr, "loadModel failed\n");
    return 1;
  }
  jime::MorphemeDictionary dic;
  if (!jime::MorphemeDictionary::load(&env, &dic).isOk()) {
    std::fprintf(stderr, "dic load failed\n");
    return 1;
  }
  jime::RnnScorer scorer;
  if (!jime::RnnScorer::load(&env, &scorer).isOk()) {
    std::fprintf(stderr, "scorer load failed\n");
    return 1;
  }
  jime::RnnVocabStats stats;
  if (!scorer.buildVocabMap(&dic, &stats).isOk()) {
    std::fprintf(stderr, "buildVocabMap failed\n");
    return 1;
  }
  std::printf("stats: total=%llu hits=%llu misses=%llu unkId=%d\n",
              (unsigned long long)stats.total,
              (unsigned long long)stats.knownHits,
              (unsigned long long)stats.knownMisses, scorer.unkId());

  size_t shown = 0;
  uint64_t differing = 0;
  uint64_t missNonempty = 0;
  for (size_t idx = 0; idx < dic.size(); ++idx) {
    const jime::Morpheme& m = dic.at(idx);
    if (m.rnnId != static_cast<uint32_t>(scorer.unkId())) continue;
    const std::u32string rd = jime::normalize(utf8Of(dic.reading(idx)));
    if (rd.empty()) continue;
    ++missNonempty;
    const std::u32string sf = jime::normalize(utf8Of(dic.surface(idx)));
    if (rd.size() != sf.size()) {
      ++differing;
      if (shown < 8) {
        ++shown;
        std::printf("idx=%zu surface=%s (cps=%zu) reading=%s (cps=%zu)\n",
                    idx, utf8Of(dic.surface(idx)).c_str(), sf.size(),
                    utf8Of(dic.reading(idx)).c_str(), rd.size());
      }
    }
  }
  std::printf("nonempty-reading known-miss records: %llu\n",
              (unsigned long long)missNonempty);
  std::printf("with differing surface/reading cp counts: %llu\n",
              (unsigned long long)differing);
  return 0;
}
