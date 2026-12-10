// probe9: post-revert acceptance measurement THROUGH OUR PUBLIC ADAPTER
// (complements probe8's through-stock-replica arbitration).
// 1. Confirm the corrected pins via MorphemeDictionary + RnnScorer public API:
//    今日(baseform)→109, 行く→78, 医者→2389, は/に particles unchanged.
// 2. Print RnnVocabStats under the corrected baseform wiring (for §6.3
//    rnnMappingFailed reconciliation; the GREEN delegate's 146,007 figure was
//    measured under the wrong reading wiring).
#include <cstdio>
#include <string>

#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/rnn_scorer.h"

#include "core/env.h"

using namespace jumanpp;

static const char* MODEL =
    "/workspace/jumanpp-ime/third_party/jumanpp/model/jumandic.jppmdl";

int main() {
  core::JumanppEnv env;
  auto st = env.loadModel(std::string{MODEL});
  if (!st) {
    std::printf("loadModel failed: %s\n", st.message().str().c_str());
    return 1;
  }
  ime::MorphemeDictionary dict;
  st = ime::MorphemeDictionary::load(&env, &dict);
  if (!st) {
    std::printf("dic load failed: %s\n", st.message().str().c_str());
    return 1;
  }
  ime::RnnScorer scorer;
  st = ime::RnnScorer::load(&env, &scorer);
  if (!st) {
    std::printf("scorer load failed: %s\n", st.message().str().c_str());
    return 1;
  }
  ime::RnnVocabStats stats;
  st = scorer.buildVocabMap(&dict, &stats);
  if (!st) {
    std::printf("buildVocabMap failed: %s\n", st.message().str().c_str());
    return 1;
  }
  std::printf("stats: total=%llu knownHits=%llu knownMisses=%llu\n",
              (unsigned long long)stats.total,
              (unsigned long long)stats.knownHits,
              (unsigned long long)stats.knownMisses);

  int failures = 0;
  // StringPiece has no plain const char* ctor (literal-array template at
  // string_piece.h:70, container template at :85) — wrap via std::string.
  auto sp = [](const char* s) { return StringPiece(std::string(s)); };
  auto check = [&](const char* surface, const char* reading,
                   const char* baseform, int expectId, int posFilter = -1) {
    bool found = false;
    for (size_t i = 0; i < dict.size(); ++i) {
      if (dict.surface(i) != sp(surface)) continue;
      if (reading != nullptr && dict.reading(i) != sp(reading)) continue;
      if (baseform != nullptr && dict.baseform(i) != sp(baseform)) continue;
      if (posFilter >= 0 && dict.at(i).pos != posFilter) continue;
      found = true;
      const auto id = dict.at(i).rnnId;
      const bool ok = id == expectId;
      if (!ok) ++failures;
      std::printf("  %-8s reading=%-8s baseform=%-8s pos=%d rnnId=%d %s\n",
                  surface, reading ? reading : "-", baseform ? baseform : "-",
                  dict.at(i).pos, id, ok ? "OK" : "WRONG");
    }
    if (!found) {
      ++failures;
      std::printf("  %-8s NOT FOUND\n", surface);
    }
  };

  check("今日", nullptr, "今日", 109);
  check("行く", "いく", nullptr, 78);
  check("医者", "いしゃ", nullptr, 2389);
  check("は", "は", nullptr, 5, 9);
  check("に", "に", nullptr, 4, 9);

  std::printf("%s\n", failures == 0 ? "ALL PINS OK" : "PIN FAILURES");
  return failures == 0 ? 0 : 1;
}
