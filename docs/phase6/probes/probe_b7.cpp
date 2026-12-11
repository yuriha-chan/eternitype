// Probe (Unit 21 follow-up): why did config B / beam 64 lose input 7's gold
// from the top 10 after the form-legality unit?
// Input 7 = したが、うまくいかなかった。  (docs/example/input line 7)
//
// Two questions:
//   1. Is any record of the gold chain penalised by the form table?
//      -> printed per morpheme: verdict / licence count / host row.
//   2. Is the regression a ranking effect or a decoder n-best truncation?
//      -> the same input is converted at nbest 10 and nbest 40, same width.
//         In config B (rnn_weight = 0) the decoder's own score is
//         alpha*rnn + gamma*local = local, because the linear term is added
//         only by the engine's post-decode re-rank (design §12 Phase A).
//         All candidates therefore tie at 0, and the nbest cut is decided by
//         the morpheme-chain tie-break.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "core/env.h"

#include "eternitype/adapters.h"
#include "eternitype/decoder.h"
#include "eternitype/engine.h"
#include "eternitype/form_legality.h"
#include "eternitype/morphemes.h"

namespace jime = eternitype;

static const char* VerdictName(jime::FormVerdict v) {
  switch (v) {
    case jime::FormVerdict::kLegit: return "legit";
    case jime::FormVerdict::kDiscouraged: return "discouraged";
    case jime::FormVerdict::kSuppressed: return "suppressed";
    case jime::FormVerdict::kIllegit: return "illegit";
  }
  return "?";
}

int main() {
  const std::string model = "third_party/jumanpp/model/jumandic.jppmdl";

  jime::ConversionEngine engine;
  jime::ModelConfig cfg;
  cfg.model_path = model;
  jumanpp::Status st = jime::ConversionEngine::load(cfg, &engine);
  if (!st.isOk()) {
    std::fprintf(stderr, "engine load failed: %s\n", st.message().str().c_str());
    return 1;
  }

  // Separate dictionary handle for introspection (engine does not expose it).
  jumanpp::core::JumanppEnv env;
  jime::MorphemeDictionary dic;
  if (!env.loadModel(jumanpp::StringPiece{model}).isOk() ||
      !jime::MorphemeDictionary::load(&env, &dic).isOk()) {
    std::fprintf(stderr, "dic load failed\n");
    return 1;
  }
  jime::FormLegality forms;
  jime::DictionaryCells cells{dic};

  const std::string input = "したが、うまくいかなかった。";
  const std::string gold = "したが、うまくいかなかった。";
  jime::ConversionOptions b;
  b.beam_width = 64;
  b.rnn_weight = 0.0f;
  b.linear_weight = 1.0f;
  b.local_weight = 1.0f;
  std::vector<jime::Candidate> cands;
  for (size_t nbest : {size_t{10}, size_t{40}}) {
    b.nbest = nbest;
    cands = engine.convert(input, b);
    std::printf("=== nbest %zu: %zu candidates ===\n", nbest, cands.size());
    bool goldSeen = false;
    for (size_t i = 0; i < cands.size(); ++i) {
      const jime::Candidate& c = cands[i];
      const bool isGold = (c.surface == gold);
      goldSeen = goldSeen || isGold;
      std::printf("[%2zu] %-40s score=%.5f rnn=%.4f lin=%.4f local=%.4f%s\n",
                  i, c.surface.c_str(), c.score, c.rnn_score, c.linear_score,
                  c.local_score, isGold ? "  <== gold" : "");
    }
    std::printf("gold present: %s\n\n", goldSeen ? "yes" : "no");
  }

  // Find the candidate whose surface is the kanji-surface realisation that
  // used to rank 2, plus the kana gold itself.
  const std::string targets[] = {"したが、うまくいか無かった。",
                                 "したが、うまくいかなかった。"};
  for (const std::string& target : targets) {
    std::printf("\n=== chain for %s ===\n", target.c_str());
    bool found = false;
    for (const jime::Candidate& c : cands) {
      if (c.surface != target) continue;
      found = true;
      std::printf("score=%.5f local=%.4f\n", c.score, c.local_score);
      for (size_t i = 0; i < c.morphemes.size(); ++i) {
        const jime::MorphemeId id = c.morphemes[i];
        if (id >= dic.size()) {
          std::printf("  %zu: synthetic id=%u\n", i, id);
          continue;
        }
        const jime::Morpheme& m = dic.at(id);
        const jime::FormRecordView r = forms.record(id);
        std::printf(
            "  %zu: id=%u surface=%s pos=%u conjType=%u conjForm=%u"
            " verdict=%s licences=%u hostRow=%u",
            i, id, dic.surface(id).str().c_str(), m.pos, m.conjType,
            m.conjForm, VerdictName(r.verdict), r.licenceCount, r.hostRow);
        if (i > 0 && r.hostRow != jime::kNoHostRow) {
          const jime::MorphemeId prev = c.morphemes[i - 1];
          const jime::MorphemeCell prevCell = cells.cell(prev);
          const std::string prevSurface =
              prev < dic.size() ? dic.surface(prev).str() : "";
          const bool ok = forms.hostMatches(r.hostRow, prevCell, prevSurface);
          std::printf(" hostMatch=%d (prev id=%u %s pos=%u conjType=%u "
                      "conjForm=%u)",
                      ok ? 1 : 0, prev, prevSurface.c_str(), prevCell.pos,
                      prevCell.conjType, prevCell.conjForm);
        }
        if (r.licenceCount > 0) {
          std::printf(" licences=[");
          for (uint32_t k = 0; k < r.licenceCount; ++k) {
            std::printf("%s->%s", r.licences[k].surface.data() == nullptr
                                      ? ""
                                      : std::string(r.licences[k].surface).c_str(),
                        VerdictName(r.licences[k].verdict));
            if (k + 1 < r.licenceCount) std::printf(", ");
          }
          std::printf("]");
          if (i + 1 < c.morphemes.size()) {
            const jime::MorphemeId nxt = c.morphemes[i + 1];
            const std::string nxtSurface =
                nxt < dic.size() ? dic.surface(nxt).str() : "";
            const char* hit = "<none>";
            for (uint32_t k = 0; k < r.licenceCount; ++k) {
              if (std::string(r.licences[k].surface) == nxtSurface) {
                hit = VerdictName(r.licences[k].verdict);
                break;
              }
            }
            std::printf(" next=%s -> %s", nxtSurface.c_str(), hit);
          } else {
            std::printf(" (final: completion charges %s)", VerdictName(r.verdict));
          }
        }
        std::printf("\n");
      }
      break;
    }
    if (!found) std::printf("  (absent from the returned n-best)\n");
  }
  return 0;
}
