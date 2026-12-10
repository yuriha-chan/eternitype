// C-4 / §11 probe: dictionary per-transition RNN score distribution vs the
// unknown-word exception score, over the 7 design-§17.4 inputs. Grounds the
// default unknown penalty (§11: "未知語ペナルティは辞書語のスコア分布を調査した
// 後に決定すること").
//
// Method: for each normalized §17.4 input, walk every input position; for
// every ReadingIndex match at that position, score EVERY candidate record
// (a) from the BOS state and (b) from one mid-chain state (BOS advanced by
// the first record of the first match at position 0). Collect raw step
// scores; report quantiles. Reference: live unkId exception scores for 1/2/3
// codepoint fragments.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "core/env.h"
#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/normalize.h"
#include "jumanpp_ime/reading_index.h"
#include "jumanpp_ime/rnn_scorer.h"
#include "util/string_piece.h"

namespace jime = jumanpp::ime;

static std::string utf8Of(const jumanpp::StringPiece& sp) {
  return std::string(sp.data(), sp.size());
}

static void quantiles(std::vector<float>& v, const char* label) {
  if (v.empty()) {
    std::printf("%s: (no samples)\n", label);
    return;
  }
  std::sort(v.begin(), v.end());
  auto pick = [&](double q) {
    size_t idx = static_cast<size_t>(q * static_cast<double>(v.size() - 1));
    return v[idx];
  };
  std::printf("%s n=%zu min=%.4f p10=%.4f p25=%.4f p50=%.4f p75=%.4f "
              "p90=%.4f max=%.4f\n",
              label, v.size(), v.front(), pick(0.10), pick(0.25), pick(0.50),
              pick(0.75), pick(0.90), v.back());
}

int main() {
  jumanpp::core::JumanppEnv env;
  if (!env.loadModel("third_party/jumanpp/model/jumandic.jppmdl").isOk()) {
    std::fprintf(stderr, "loadModel failed\n");
    return 1;
  }
  jime::MorphemeDictionary dic;
  if (!jime::MorphemeDictionary::load(&env, &dic).isOk()) return 2;
  jime::RnnScorer scorer;
  if (!jime::RnnScorer::load(&env, &scorer).isOk()) return 3;
  jime::RnnVocabStats stats;
  if (!scorer.buildVocabMap(&dic, &stats).isOk()) return 4;
  jime::ReadingIndex index;
  if (!jime::ReadingIndex::build(dic, &index).isOk()) return 5;

  const char* inputs[] = {
      "きょうはいしゃにいく", "はし",         "ほんをよんだ",
      "にわにはにわにわとりがいる", "とうきょうだいがく", "コンピューター",
      "てすとようみとうろくご"};

  const jime::RnnState bos = scorer.initialState();

  // Unknown exception reference (live values).
  for (uint32_t cps = 1; cps <= 3; ++cps) {
    const float s = scorer.step(bos, jime::RnnStepInput{
                                        static_cast<uint32_t>(scorer.unkId()),
                                        cps}).score;
    std::printf("unk exception, %u cps, from BOS: %.4f\n", cps, s);
  }

  std::vector<float> fromBos;
  std::vector<float> fromMid;

  for (const char* raw : inputs) {
    const std::u32string input = jime::normalize(raw);
    // Mid-chain context: BOS advanced by the first record of the first
    // match at position 0 (input-dependent, no hardcoded ids).
    jime::RnnState mid = bos;
    bool midSet = false;
    for (size_t i = 0; i < input.size(); ++i) {
      const std::vector<jime::ReadingMatch> matches =
          index.commonPrefixSearch(input, i);
      for (const jime::ReadingMatch& match : matches) {
        for (const jime::MorphemeId id : match.morphemes) {
          const jime::Morpheme& m = dic.at(id);
          const uint32_t len = static_cast<uint32_t>(
              jime::normalize(utf8Of(dic.reading(id))).size());
          fromBos.push_back(
              scorer.step(bos, jime::RnnStepInput{m.rnnId, len}).score);
          if (midSet) {
            fromMid.push_back(
                scorer.step(mid, jime::RnnStepInput{m.rnnId, len}).score);
          } else if (i == 0 && !match.morphemes.empty()) {
            mid = scorer.step(bos, jime::RnnStepInput{m.rnnId, len}).state;
            midSet = true;
          }
        }
      }
    }
  }

  quantiles(fromBos, "dic step scores, from BOS     ");
  quantiles(fromMid, "dic step scores, from mid-chain");
  return 0;
}
