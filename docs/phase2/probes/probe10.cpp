// probe10 — Unit 7 (§17.2 score-compat gate) DRY RUN over the full input matrix.
//
// Purpose: establish VERIFIED ground truth for IMPLPLAN-7 §5 BEFORE writing the
// gate test. Every pinned value printed here carries provenance: the stock
// node that produced it is identifiable as (input, path position).
//
// For each input:
//   1. Stock pipeline: jumandic::JumanppExec (= shipped binary's code path,
//      conf.in flags verbatim) -> analyze -> AnalysisResult::fillTop1 ->
//      FORWARD (BOS->EOS) walk; per-connection raw RNN score = scores()
//      ->forPtr(c).at(1); EOS = last-boundary starts beamData(0).ptr.
//   2. Our chain THROUGH PUBLIC COMPONENTS ONLY (this is what the gate test
//      will do — no jpp RNN internals here):
//        dic node -> normalize(node reading) -> ReadingIndex::exactSearch ->
//                   unique raw-row match vs Morpheme{surface,pos,subpos,
//                   conjForm,conjType,baseform,reading}Ptr -> rnnId
//        unk node -> RnnScorer::resolveUnknownId(surface)
//        scores   -> RnnScorer::initialState/step/finish
//   3. Compare every node score + EOS within 1e-4.
//
// Provenance: probe5 (bit-exact chain + exec walk), probe8 (kanji conjugated
// nodes: 行った -> baseform 行く id 78), probe9 (adapter pins + stats).
// Expected: ALL MATCH on every input; any mismatch = real finding, the stock
// binary is the arbiter. Exit 0 iff all inputs all-match.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "core/analysis/analysis_result.h"
#include "core/analysis/analyzer_impl.h"
#include "core/env.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumanpp_args.h"

#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/normalize.h"
#include "jumanpp_ime/reading_index.h"
#include "jumanpp_ime/rnn_scorer.h"

using namespace jumanpp;
using namespace jumanpp::core::analysis;
using jumanpp::core::JumanppEnv;

static const char* MODEL =
    "/workspace/jumanpp-ime/third_party/jumanpp/model/jumandic.jppmdl";

static const char* kInputs[] = {
    "きょうはいしゃにいく",      // §17.4, probe5-pinned kana chain
    "はし",                     // §17.4 homophone
    "ほんをよんだ",              // §17.4 (kana; stock ranking may prefer 呼ぶ)
    "にわにはにわにわとりがいる",  // §17.4 long
    "とうきょうだいがく",          // §17.4
    "コンピューター",            // §17.4 katakana
    "てすとようみとうろくご",      // §17.4 likely unk coverage
    "医者に行った",              // kanji + conjugated 行った (probe8)
    "本を読んだ",                // kanji + conjugated 読んだ (baseform 読む)
    "今日は医者に行く",           // probe8 second input (今日 reading ambiguity)
    "ぴぽぱぺぽをよんだ",         // whole-input unk node (probe5)
    "",                         // edge: EOS-only chain
};

int main() {
  std::string modelPath{MODEL};

  // ---------- our public components ----------
  JumanppEnv env;
  auto st = env.loadModel(modelPath);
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
  std::printf("vocab stats: total=%llu knownHits=%llu knownMisses=%llu\n",
              (unsigned long long)stats.total,
              (unsigned long long)stats.knownHits,
              (unsigned long long)stats.knownMisses);

  ime::ReadingIndex index;
  st = ime::ReadingIndex::build(dict, &index);
  if (!st) {
    std::printf("index build failed: %s\n", st.message().str().c_str());
    return 1;
  }
  std::printf("index: readings=%llu\n",
              (unsigned long long)index.numReadings());

  // ---------- stock pipeline (conf.in flags verbatim, probe5 Part 3) ----------
  jumandic::JumanppExec exec;
  jumandic::JumanppConf conf;
  conf.modelFile = modelPath;
  conf.rnnConfig.nceBias = 5.62844432562f;
  conf.rnnConfig.unkConstantTerm = -3.4748115191f;
  conf.rnnConfig.unkLengthPenalty = -2.92994951022f;
  conf.rnnConfig.perceptronWeight = 1.0f;
  conf.rnnConfig.rnnWeight = 0.0176f;
  st = exec.init(conf);
  if (!st) {
    std::printf("JumanppExec init failed: %s\n", st.message().str().c_str());
    return 1;
  }

  auto runOne = [&](const char* input) -> int {
    // returns 0 = all match, 1 = mismatch/structural failure, 2 = skipped
    std::printf("\n########## input = [%s] ##########\n", input);
    st = exec.analyze(std::string{input});
    if (!st) {
      std::printf("analyze FAILED: %s\n", st.message().str().c_str());
      return 2;
    }
    auto* analyzer = exec.analyzerPtr();
    const auto* lat = analyzer->impl()->lattice();
    auto nbnd = lat->createdBoundaryCount();
    if (nbnd < 2) {
      std::printf("lattice too small (nbnd=%zu) — SKIP\n", (size_t)nbnd);
      return 2;
    }
    if (nbnd == 3) {
      // AnalysisPath::fillIn itself treats bnds==3 as the "empty string"
      // shape (analysis_result.cc:32) and returns without touching the EOS
      // beam — there is no valid stock EOS reference score to compare.
      // (Also covers hypothetical 1-codepoint inputs.) Not a mismatch.
      std::printf("lattice nbnd==3 (empty/1-cp shape) — SKIP\n");
      return 2;
    }
    ConnectionPtr eosPtr = lat->boundary(nbnd - 1)->starts()->beamData().at(0).ptr;

    AnalysisResult ar;
    if (!ar.reset(*analyzer)) {
      std::printf("AnalysisResult reset failed\n");
      return 1;
    }
    AnalysisPath path;
    if (!ar.fillTop1(&path)) {
      std::printf("fillTop1 failed\n");
      return 1;
    }
    const auto& om = analyzer->output();
    StringField surfF, readF;
    if (!om.stringField("surface", &surfF) ||
        !om.stringField("reading", &readF)) {
      std::printf("stringField(surface/reading) failed\n");
      return 1;
    }

    auto state = scorer.initialState();
    bool allOk = true;
    int nodeCount = 0, dicCount = 0, unkCount = 0;
    int idx = 0;
    ConnectionPtr c;
    while (path.nextBoundary()) {
      while (path.nextNode(&c)) {
        nodeCount++;
        idx++;
        NodeWalker walker;
        std::string surface = "<locate-failed>";
        std::string reading;
        if (om.locate(c.latticeNodePtr(), &walker) && walker.isSuccess()) {
          surface = surfF[walker].str();
          reading = readF[walker].str();
        }
        auto* bndPtr = lat->boundary(c.boundary);
        auto* starts = bndPtr->starts();
        auto& ninfo = starts->nodeInfo().at(size_t(c.right));
        bool isDic = ninfo.entryPtr().isDic();
        auto numCps = ninfo.numCodepoints();
        std::vector<i32> feats;
        {
          auto values = starts->entryData().row(size_t(c.right));
          feats.assign(values.begin(), values.end());
        }
        auto raw = bndPtr->scores()->forPtr(c);
        float stockRnn = raw.at(1);

        uint32_t rnnId = 0;
        std::string how;
        std::string extra;
        if (isDic) {
          dicCount++;
          if (feats.size() < 7) {
            std::printf("  #%d [%s] dic row too short (%zu) — FAIL\n", idx,
                        surface.c_str(), feats.size());
            return 1;
          }
          // raw-row match through our reading trie (engine's own lookup path)
          auto norm = ime::normalize(reading);
          auto cands = index.exactSearch(norm);
          int found = 0;
          uint32_t recId = 0;
          for (auto cand : cands) {
            const auto& m = dict.at(cand);
            if (feats.at(0) == m.surfacePtr && feats.at(1) == m.posPtr &&
                feats.at(2) == m.subposPtr && feats.at(3) == m.conjFormPtr &&
                feats.at(4) == m.conjTypePtr && feats.at(5) == m.baseformPtr &&
                feats.at(6) == m.readingPtr) {
              found++;
              recId = cand;
            }
          }
          if (found != 1) {
            std::printf(
                "  #%d [%s] ROW-MATCH count=%d (cands=%zu reading=[%s]) "
                "— STRUCTURAL FAIL\n",
                idx, surface.c_str(), found, cands.size(), reading.c_str());
            return 1;
          }
          const auto& m = dict.at(recId);
          rnnId = m.rnnId;
          how = "dic";
          extra = "rec=" + std::to_string(recId) +
                  " base=" + std::string(dict.baseform(recId).str());
        } else {
          unkCount++;
          rnnId = uint32_t(scorer.resolveUnknownId(StringPiece(surface)));
          how = "UNK";
          extra = "resolved=" + std::to_string(int(rnnId));
        }

        ime::RnnStepInput in;
        in.rnnId = rnnId;
        in.numCodepoints = numCps > 0 ? uint32_t(numCps) : 0u;
        auto res = scorer.step(state, in);
        float diff = std::fabs(res.score - stockRnn);
        bool ok = diff < 1e-4f;
        if (!ok) allOk = false;
        std::printf(
            "  #%d %-14s %-3s %-28s rnnId=%-6u cps=%-3d ours=%.8g "
            "stock=%.8g diff=%.3g %s\n",
            idx, surface.c_str(), how.c_str(), extra.c_str(), rnnId,
            int(numCps), res.score, stockRnn, diff, ok ? "OK" : "MISMATCH");
        state = res.state;
      }
    }

    auto eosRaw = lat->boundary(eosPtr.boundary)->scores()->forPtr(eosPtr);
    float eosOurs = scorer.finish(state);
    float eosDiff = std::fabs(eosOurs - eosRaw.at(1));
    if (eosDiff >= 1e-4f) allOk = false;
    std::printf("  EOS ours=%.8g stock=%.8g diff=%.3g %s\n", eosOurs,
                eosRaw.at(1), eosDiff, eosDiff < 1e-4f ? "OK" : "MISMATCH");
    std::printf("input result: %s (nodes=%d dic=%d unk=%d)\n",
                allOk ? "ALL MATCH" : "SOME MISMATCH", nodeCount, dicCount,
                unkCount);
    return allOk ? 0 : 1;
  };

  int fails = 0, skips = 0, passes = 0;
  for (auto* input : kInputs) {
    int r = runOne(input);
    if (r == 0) {
      passes++;
    } else if (r == 1) {
      fails++;
    } else {
      skips++;
    }
  }
  std::printf("\nFINAL: %d pass / %d fail / %d skip -> %s\n", passes, fails,
              skips, fails == 0 ? "GATE DRY RUN GREEN" : "GATE DRY RUN RED");
  return fails == 0 ? 0 : 1;
}
