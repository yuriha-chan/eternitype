// probe_badreading_gate: does the recommended bad-reading predicate touch the
// stock top-1 nodes of the §17.4 gate inputs / score_compat cases? Also checks
// what happens to the §17.2 gate's index lookup (exactSearch + raw-row match)
// if flagged ids are excluded from ReadingIndex.
//
// Build: standard probe recipe (links src/dictionary/morphemes.cpp,
// src/dictionary/reading_index.cpp, src/util/normalize.cpp + jpp libs).

#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/analysis/analysis_result.h"
#include "core/analysis/analyzer_impl.h"
#include "core/dic/dic_entries.h"
#include "core/dic/dictionary.h"
#include "core/env.h"
#include "eternitype/morphemes.h"
#include "eternitype/normalize.h"
#include "eternitype/reading_index.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumanpp_args.h"
#include "util/characters.h"

namespace core = jumanpp::core;
namespace dic = jumanpp::core::dic;
namespace chars = jumanpp::chars;
namespace jana = jumanpp::core::analysis;
namespace jime = eternitype;
using jumanpp::StringPiece;
using jime::Morpheme;
using jime::MorphemeDictionary;

static std::string sp2s(StringPiece sp) { return std::string(sp.begin(), sp.end()); }

struct Exec : public jumanpp::jumandic::JumanppExec {
  using JumanppExec::JumanppExec;
  core::JumanppEnv* envPtr() { return &env; }
};

static std::vector<char32_t> cps(const std::string& s) {
  std::vector<char32_t> out;
  const jumanpp::u8* it = reinterpret_cast<const jumanpp::u8*>(s.data());
  const jumanpp::u8* end = it + s.size();
  while (it < end) {
    auto info = chars::getCodepoint(it, end);
    if (info.utf8Length <= 0) break;
    out.push_back(info.codepoint);
    it += info.utf8Length;
  }
  return out;
}
static bool isKanji(char32_t c) {
  return chars::IsCompatibleCharClass(chars::getCodeType(c), chars::CharacterClass::FAMILY_KANJI);
}
static bool isKanaLike(char32_t c) {
  auto cc = chars::getCodeType(c);
  return chars::IsCompatibleCharClass(cc, chars::CharacterClass::FAMILY_KANA) ||
         chars::IsCompatibleCharClass(cc, chars::CharacterClass::CHOON);
}
static bool isFigureOrSymbol(char32_t c) {
  auto cc = chars::getCodeType(c);
  return chars::IsCompatibleCharClass(cc, chars::CharacterClass::FIGURE) ||
         chars::IsCompatibleCharClass(cc, chars::CharacterClass::KANJI_FIGURE) ||
         chars::IsCompatibleCharClass(cc, chars::CharacterClass::FIGURE_DIGIT) ||
         chars::IsCompatibleCharClass(cc, chars::CharacterClass::SYMBOL) ||
         chars::IsCompatibleCharClass(cc, chars::CharacterClass::PERIOD) ||
         chars::IsCompatibleCharClass(cc, chars::CharacterClass::MIDDLE_DOT) ||
         chars::IsCompatibleCharClass(cc, chars::CharacterClass::SLASH) ||
         chars::IsCompatibleCharClass(cc, chars::CharacterClass::COLON);
}
static bool isAlpha(char32_t c) {
  return chars::IsCompatibleCharClass(chars::getCodeType(c), chars::CharacterClass::ALPH);
}
static int scriptRuns(const std::vector<char32_t>& v) {
  auto cat = [](char32_t c) -> int {
    if (isKanji(c)) return 1;
    if (isFigureOrSymbol(c)) return 2;
    if (isAlpha(c)) return 3;
    if (isKanaLike(c)) return 0;
    return 4;
  };
  int units = 0, prev = 0;
  for (char32_t c : v) {
    int k = cat(c);
    if (k == 0) { prev = 0; continue; }
    if (k != prev) ++units;
    prev = k;
  }
  return units;
}
// Recommended predicate: A (kanji>0 && |S|>=2 && |R|<=1) OR
//                       B (kanji>0 && |R| < scriptRuns(S)) OR
//                       C (one kanji, other cps non-kana, (kanji,reading) is
//                          a single-kanji dictionary pair).
static std::set<std::pair<char32_t, std::string>> g_singleKanji;
static bool badReading(const std::string& surf, const std::string& read) {
  auto S = cps(surf);
  int kanji = 0;
  char32_t kc = 0;
  bool othersNonKana = true;
  for (char32_t c : S) {
    if (isKanji(c)) { kanji += 1; kc = c; }
    else if (isKanaLike(c)) othersNonKana = false;
  }
  if (kanji == 0 || S.size() < 2) return false;
  int rcp = (int)cps(read).size();
  if (rcp <= 1) return true;
  if (rcp < scriptRuns(S)) return true;
  return kanji == 1 && othersNonKana && g_singleKanji.count({kc, read}) != 0;
}

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  Exec exec;
  jumanpp::jumandic::JumanppConf conf;
  conf.modelFile = argv[1];
  conf.rnnConfig.nceBias = 5.62844432562f;
  conf.rnnConfig.unkConstantTerm = -3.4748115191f;
  conf.rnnConfig.unkLengthPenalty = -2.92994951022f;
  conf.rnnConfig.perceptronWeight = 1.0f;
  conf.rnnConfig.rnnWeight = 0.0176f;
  if (!exec.init(conf).isOk()) { std::fprintf(stderr, "init FAILED\n"); return 2; }
  core::JumanppEnv* env = exec.envPtr();
  const dic::DictionaryHolder& d = env->coreHolder()->dic();

  MorphemeDictionary md;
  if (!MorphemeDictionary::load(env, &md).isOk()) return 2;
  jime::ReadingIndex index;
  if (!jime::ReadingIndex::build(md, &index).isOk()) return 2;

  for (size_t i = 0; i < md.size(); ++i) {
    auto v = cps(sp2s(md.surface(i)));
    if (v.size() == 1 && isKanji(v[0]))
      g_singleKanji.insert({v[0], sp2s(md.reading(i))});
  }

  std::set<uint32_t> flagged;
  size_t nflag = 0;
  for (size_t i = 0; i < md.size(); ++i) {
    if (badReading(sp2s(md.surface(i)), sp2s(md.reading(i)))) {
      flagged.insert((uint32_t)i);
      ++nflag;
    }
  }
  std::printf("recommended predicate flags %zu records:\n", nflag);
  for (uint32_t id : flagged) {
    auto ids = index.exactSearch(jime::normalize(sp2s(md.reading(id))));
    std::printf("  id=%u surf='%s' read='%s' entryPtr=%d exactSearch(read).size=%zu\n", id,
                sp2s(md.surface(id)).c_str(), sp2s(md.reading(id)).c_str(),
                md.at(id).entryPtrRaw, ids.size());
  }

  std::vector<std::string> gateInputs = {
      "きょうはいしゃにいく", "はし", "ほんをよんだ",
      "にわにはにわにわとりがいる", "とうきょうだいがく", "コンピューター",
      "てすとようみとうろくご",
      // extra score_compat cases 9-12
      "医者に行った", "本を読んだ", "今日は医者に行く", "ぴぽぱぺぽをよんだ"};

  for (const std::string& input : gateInputs) {
    std::printf("\n== GATE INPUT '%s' ==\n", input.c_str());
    if (!exec.analyze(input).isOk()) { std::printf("  analyze FAILED\n"); continue; }
    auto* analyzer = exec.analyzerPtr();
    const auto* lat = analyzer->impl()->lattice();
    jana::AnalysisResult ar;
    if (!ar.reset(*analyzer)) { std::printf("  result reset FAILED\n"); continue; }
    jana::AnalysisPath path;
    if (!ar.fillTop1(&path)) { std::printf("  fillTop1 FAILED\n"); continue; }
    const auto& om = analyzer->output();
    jana::StringField surfF, readF;
    if (!om.stringField("surface", &surfF) || !om.stringField("reading", &readF)) {
      std::printf("  stringField FAILED\n");
      continue;
    }
    jana::ConnectionPtr c;
    while (path.nextBoundary()) {
      while (path.nextNode(&c)) {
        jana::NodeWalker walker;
        if (!om.locate(c.latticeNodePtr(), &walker)) continue;
        std::string surf = surfF[walker].str();
        std::string read = readF[walker].str();
        auto* bnd = lat->boundary(c.boundary);
        auto* starts = bnd->starts();
        auto& ninfo = starts->nodeInfo().at(size_t(c.right));
        bool isDic = ninfo.entryPtr().isDic();
        // Match this node to a dictionary record exactly like the §17.2 gate.
        uint32_t matched = UINT32_MAX;
        int found = 0, foundWithoutFlagged = 0;
        bool matchedIsFlagged = false;
        if (isDic) {
          std::vector<jumanpp::i32> feats;
          auto values = starts->entryData().row(size_t(c.right));
          feats.assign(values.begin(), values.end());
          auto cands = index.exactSearch(jime::normalize(read));
          for (auto cand : cands) {
            const auto& m = md.at(cand);
            if (feats.size() >= 7 && feats[0] == m.surfacePtr &&
                feats[1] == m.posPtr && feats[2] == m.subposPtr &&
                feats[3] == m.conjFormPtr && feats[4] == m.conjTypePtr &&
                feats[5] == m.baseformPtr && feats[6] == m.readingPtr) {
              ++found;
              matched = cand;
              matchedIsFlagged = flagged.count(cand) != 0;
            }
            if (!flagged.count(cand)) ++foundWithoutFlagged;
          }
        }
        std::printf("  %-14s read='%s' dic=%d node_flag=%d matched=%u flagged=%d exactSearch_cands_wo_flagged=%d\n",
                    surf.c_str(), read.c_str(), (int)isDic, (int)badReading(surf, read),
                    matched, (int)matchedIsFlagged, foundWithoutFlagged);
      }
    }
  }
  return 0;
}
