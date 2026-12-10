// probe_badreading3: Stage-C extended exclusion set.
// Extended union = R1k U R2 U R3 U F4.
//   R1k: kanji(S)>0 && |S|>=2 && |R|<=1
//   R2 : kanji(S)>0 && |R| < scriptRuns(S)
//        (maximal same-category non-kana runs: KANJI / figure+symbol / ALPH)
//   R3 : exactly one kanji in S, other S cps non-kana, (kanji,reading) is a
//        single-kanji dictionary pair.
//   F4 : lead-pinned (2026-12-10): surface consists ENTIRELY of Latin letters,
//        ASCII A-Z a-z OR fullwidth Ａ-Ｚ ａ-ｚ, regardless of reading. The
//        existing isAlpha() uses jumanpp ALPH (also Greek/Cyrillic/U+00BF-0100),
//        so F4 uses explicit ranges instead. Digits/katakana/hiragana/
//        mixed alpha+kanji are NOT F4.
// Also: F4 reading-class breakdown, samples, jukujikun/must-survive checks,
// §17.4/score_compat gate-node check, new distinctReadings and sole-F4 readings.
//
// Build (from repo root):
//   g++ -std=c++17 -O2 -ffast-math -Iinclude -Ithird_party/jumanpp/src \
//     -Ithird_party/utf8proc -Ibuild/eternitype/jpp/src/core/cfg \
//     -o /tmp/opencode/p_badreading3 probe_badreading3.cpp \
//     src/dictionary/morphemes.cpp src/util/normalize.cpp -Wl,--start-group \
//     build/eternitype/jpp/src/core/libjpp_core.a \
//     build/eternitype/jpp/src/jumandic/libjpp_jumandic.a \
//     build/eternitype/jpp/src/rnn/libjpp_rnn.a \
//     build/eternitype/jpp/src/util/libjpp_util.a \
//     build/eternitype/jpp/libs/pathie-cpp/libpathie.a \
//     build/eternitype/libutf8proc_static.a -Wl,--end-group -lpthread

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
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumanpp_args.h"
#include "util/characters.h"

namespace core = jumanpp::core;
namespace dic = jumanpp::core::dic;
namespace chars = jumanpp::chars;
namespace jana = jumanpp::core::analysis;
namespace jime = eternitype;
using jumanpp::StringPiece;
using eternitype::Morpheme;
using eternitype::MorphemeDictionary;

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
// Lead-pinned F4 script test: ASCII A-Z/a-z and fullwidth Ａ-Ｚ/ａ-ｚ only.
static bool isLatinLetter(char32_t c) {
  return (c >= 0x41 && c <= 0x5A) || (c >= 0x61 && c <= 0x7A) ||
         (c >= 0xFF21 && c <= 0xFF3A) || (c >= 0xFF41 && c <= 0xFF5A);
}
static bool isFullWidthLatin(char32_t c) { return c >= 0xFF21 && c <= 0xFF5A; }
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
static bool isF4(const std::vector<char32_t>& S) {
  if (S.empty()) return false;
  for (char32_t c : S)
    if (!isLatinLetter(c)) return false;
  return true;
}

struct ReadingStat {
  uint32_t total = 0;
  uint32_t flaggedBase = 0;
  uint32_t flaggedExt = 0;
  uint32_t flaggedF4 = 0;
};

struct F4Sample {
  std::string surf, read;
  int scp;
  std::string script;  // half/full/mixed
  bool kanaReading;
};

static std::string scriptKind(const std::vector<char32_t>& S) {
  bool half = false, full = false;
  for (char32_t c : S) {
    if (isFullWidthLatin(c)) full = true;
    else half = true;
  }
  if (full && half) return "mixed";
  return full ? "full" : "half";
}

int main(int argc, char** argv) {
  if (argc < 2) { std::fprintf(stderr, "usage: %s MODEL\n", argv[0]); return 2; }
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

  const dic::DictionaryField* posF = d.fieldByName(StringPiece("pos"));
  const dic::DictionaryField* subF = d.fieldByName(StringPiece("subpos"));
  auto fieldStr = [](const dic::DictionaryField* f, int32_t ptr) {
    StringPiece s;
    std::string out = "-";
    if (f != nullptr && ptr >= 0 && f->strings.readAt(ptr, &s)) out = sp2s(s);
    return out;
  };

  // pass 1: single-kanji pairs
  std::vector<std::vector<char32_t>> surfCps;
  surfCps.reserve(md.size());
  std::map<std::pair<char32_t, std::string>, size_t> singleKanjiReading;
  for (size_t i = 0; i < md.size(); ++i) {
    auto v = cps(sp2s(md.surface(i)));
    surfCps.push_back(v);
    if (v.size() == 1 && isKanji(v[0]))
      singleKanjiReading[{v[0], sp2s(md.reading(i))}]++;
  }

  // pass 2
  std::set<uint32_t> baseUnion, extendedUnion, f4Set;
  std::map<std::u32string, ReadingStat> readingStats;
  std::vector<F4Sample> f4Samples;
  std::vector<F4Sample> f4NonKanaSamples;
  std::map<std::string, std::vector<F4Sample>> samplesByBucket;
  size_t nSingleKanjiNoun = 0, nKata = 0, nVerbStem = 0, nAdjStem = 0;
  size_t hSingleKanjiNoun = 0, hKata = 0, hVerbStem = 0, hAdjStem = 0;
  size_t f4Kana = 0, f4NonKana = 0, f4Empty = 0, nAlphaOnly = 0;
  size_t hAnyClass = 0;

  for (size_t i = 0; i < md.size(); ++i) {
    const Morpheme& m = md.at(i);
    const auto& v = surfCps[i];
    std::string surf = sp2s(md.surface(i));
    std::string read = sp2s(md.reading(i));
    auto rcps = cps(read);
    int scp = (int)v.size(), rcp = (int)rcps.size();
    int kanji = 0;
    for (char32_t c : v) kanji += isKanji(c);
    bool f1 = (kanji > 0 && scp >= 2 && rcp <= 1);
    bool f2 = (kanji > 0 && rcp < scriptRuns(v));
    bool f3 = false;
    if (scp >= 2 && kanji == 1) {
      bool othersNonKana = true;
      char32_t kc = 0;
      for (char32_t c : v) {
        if (isKanji(c)) kc = c;
        else if (isKanaLike(c)) othersNonKana = false;
      }
      if (othersNonKana && singleKanjiReading.count({kc, read})) f3 = true;
    }
    bool f4 = isF4(v);
    bool base = f1 || f2 || f3;
    bool ext = base || f4;

    bool allKata = !v.empty(), allAlpha = !v.empty();
    for (char32_t c : v) {
      if (!chars::IsCompatibleCharClass(chars::getCodeType(c),
                                        chars::CharacterClass::FAMILY_KANA) &&
          c != U'ー')
        allKata = false;
      if (!isAlpha(c)) allAlpha = false;
    }
    bool singleKanjiNoun = (scp == 1 && kanji == 1 && m.pos == 6);
    bool verbStem = (m.pos == 2 && m.conjForm == 1);
    bool adjStem = (m.pos == 3 && m.conjForm == 1);
    nSingleKanjiNoun += singleKanjiNoun;
    nKata += allKata;
    nAlphaOnly += allAlpha;
    nVerbStem += verbStem;
    nAdjStem += adjStem;

    if (base) baseUnion.insert((uint32_t)i);
    if (ext) {
      extendedUnion.insert((uint32_t)i);
      if (singleKanjiNoun) { ++hSingleKanjiNoun; ++hAnyClass; }
      if (allKata) { ++hKata; ++hAnyClass; }
      if (verbStem) { ++hVerbStem; ++hAnyClass; }
      if (adjStem) { ++hAdjStem; ++hAnyClass; }
    }
    if (f4) {
      f4Set.insert((uint32_t)i);
      bool allKana = !rcps.empty();
      for (char32_t c : rcps)
        if (!isKanaLike(c)) allKana = false;
      F4Sample s{surf, read, scp, scriptKind(v), allKana};
      if (rcps.empty()) {
        ++f4Empty;
      } else if (allKana) {
        ++f4Kana;
      } else {
        ++f4NonKana;
        if (f4NonKanaSamples.size() < 10) f4NonKanaSamples.push_back(s);
      }
      std::string lenb = scp == 1 ? "1" : (scp <= 4 ? "2-4" : "5+");
      samplesByBucket[s.script + "/" + lenb].push_back(s);
    }

    std::u32string norm = jime::normalize(read);
    if (!norm.empty()) {
      ReadingStat& rs = readingStats[norm];
      ++rs.total;
      if (base) ++rs.flaggedBase;
      if (ext) ++rs.flaggedExt;
      if (f4) ++rs.flaggedF4;
    }
  }

  size_t baselineDistinct = readingStats.size();
  size_t removedByBase = 0, removedByExt = 0, soleF4 = 0, soleExt = 0;
  for (auto& kv : readingStats) {
    if (kv.second.total == kv.second.flaggedBase) ++removedByBase;
    if (kv.second.total == kv.second.flaggedExt) ++removedByExt;
    if (kv.second.total == 1 && kv.second.flaggedF4 == 1) ++soleF4;
    if (kv.second.total == 1 && kv.second.flaggedExt == 1) ++soleExt;
  }

  std::printf("total morphemes = %zu\n", md.size());
  std::printf("baseline distinctReadings = %zu\n", baselineDistinct);
  std::printf("base union R1k|R2|R3 = %zu\n", baseUnion.size());
  std::printf("F4 = %zu\n", f4Set.size());
  std::printf("extended union = %zu\n", extendedUnion.size());
  std::printf("removed distinct readings (base) = %zu -> %zu\n",
              removedByBase, baselineDistinct - removedByBase);
  std::printf("removed distinct readings (extended) = %zu -> %zu\n",
              removedByExt, baselineDistinct - removedByExt);
  std::printf("readings whose SOLE record is base-flagged = %zu\n", soleExt);
  std::printf("readings whose SOLE record is F4-flagged = %zu\n", soleF4);
  std::printf("F4 breakdown: kana-only reading=%zu non-kana reading=%zu empty=%zu\n",
              f4Kana, f4NonKana, f4Empty);
  std::printf("alpha-only surfaces (ALPH class incl Greek/Cyrillic) = %zu\n", nAlphaOnly);

  std::printf("\n== F4 non-kana-reading samples (up to 10) ==\n");
  for (const F4Sample& s : f4NonKanaSamples)
    std::printf("  %s | %s | |S|=%d script=%s\n", s.surf.c_str(), s.read.c_str(),
                s.scp, s.script.c_str());

  std::printf("\n== F4 samples across script/length buckets (up to 20) ==\n");
  {
    size_t printed = 0;
    bool any = true;
    for (int round = 0; any && printed < 20; ++round) {
      any = false;
      for (auto& kv : samplesByBucket) {
        if ((size_t)round >= kv.second.size()) continue;
        any = true;
        const F4Sample& s = kv.second[round];
        std::printf("  %s | %s | |S|=%d | script=%s\n", s.surf.c_str(),
                    s.read.c_str(), s.scp, s.script.c_str());
        if (++printed >= 20) break;
      }
    }
  }

  std::printf("\n== previous 8 union flags still in extended set ==\n");
  const uint32_t prev8[] = {257808, 1253998, 1286181, 1296876, 1307278,
                            1367890, 1388246, 1395292};
  for (uint32_t id : prev8)
    std::printf("  id=%u surf='%s' read='%s' flagged=%d\n", id,
                sp2s(md.surface(id)).c_str(), sp2s(md.reading(id)).c_str(),
                (int)extendedUnion.count(id));

  std::printf("\n== named jukujikun preservation ==\n");
  const char* juku[][2] = {{"山毛欅", "ぶな"}, {"飯匙倩", "はぶ"},
                           {"蝦虎魚", "はぜ"}, {"胡頽子", "ぐみ"}};
  for (auto& j : juku) {
    bool found = false, flagged = false;
    for (size_t i = 0; i < md.size(); ++i) {
      if (sp2s(md.surface(i)) != j[0] || sp2s(md.reading(i)) != j[1]) continue;
      found = true;
      if (extendedUnion.count((uint32_t)i)) flagged = true;
    }
    std::printf("  %s:%s present=%d flagged=%d -> %s\n", j[0], j[1], (int)found,
                (int)flagged, flagged ? "FAIL" : "preserved");
  }

  std::printf("\n== must-survive class hits (extended union) ==\n");
  std::printf("single-kanji noun total=%zu hits=%zu\n", nSingleKanjiNoun, hSingleKanjiNoun);
  std::printf("katakana-only     total=%zu hits=%zu\n", nKata, hKata);
  std::printf("verb stems        total=%zu hits=%zu\n", nVerbStem, hVerbStem);
  std::printf("adjective stems   total=%zu hits=%zu\n", nAdjStem, hAdjStem);
  std::printf("any tracked class hit total=%zu\n", hAnyClass);

  // gate check: §17.4 + score_compat cases 9-12
  std::printf("\n== gate input top-1 node check (F4) ==\n");
  std::vector<std::string> gateInputs = {
      "きょうはいしゃにいく", "はし", "ほんをよんだ",
      "にわにはにわにわとりがいる", "とうきょうだいがく", "コンピューター",
      "てすとようみとうろくご", "医者に行った", "本を読んだ",
      "今日は医者に行く", "ぴぽぱぺぽをよんだ"};
  size_t totalNodes = 0, totalF4 = 0;
  for (const std::string& input : gateInputs) {
    if (!exec.analyze(input).isOk()) { std::printf("  input '%s': analyze FAILED\n", input.c_str()); continue; }
    auto* analyzer = exec.analyzerPtr();
    jana::AnalysisResult ar;
    if (!ar.reset(*analyzer)) continue;
    jana::AnalysisPath path;
    if (!ar.fillTop1(&path)) continue;
    const auto& om = analyzer->output();
    jana::StringField surfF;
    if (!om.stringField("surface", &surfF)) continue;
    size_t nodes = 0, f4nodes = 0;
    std::string f4detail;
    jana::ConnectionPtr c;
    while (path.nextBoundary()) {
      while (path.nextNode(&c)) {
        jana::NodeWalker walker;
        if (!om.locate(c.latticeNodePtr(), &walker)) continue;
        std::string surf = surfF[walker].str();
        ++nodes;
        if (isF4(cps(surf))) {
          ++f4nodes;
          f4detail += " [" + surf + "]";
        }
      }
    }
    totalNodes += nodes;
    totalF4 += f4nodes;
    std::printf("  input '%s': nodes=%zu f4_nodes=%zu%s\n", input.c_str(), nodes,
                f4nodes, f4detail.c_str());
  }
  std::printf("gate totals: nodes=%zu f4_nodes=%zu -> %s\n", totalNodes, totalF4,
              totalF4 == 0 ? "GREEN" : "RED");
  return 0;
}
