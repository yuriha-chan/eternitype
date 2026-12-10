// probe_badreading2: finalize the Stage-C exclusion data set.
// Recommended predicate (user directive 2026-12-10) = R1k U R2 U R3:
//   R1k: kanji(S)>0 AND |S|>=2 AND |R|<=1
//   R2 : kanji(S)>0 AND |R| < scriptRuns(S)
//        scriptRuns = maximal same-category non-kana runs
//        (KANJI / figure+symbol / alphabet; kana breaks a run)
//   R3 : exactly one kanji in S, every other S cp non-kana, and (kanji,reading)
//        is a (surface,reading) pair of some single-kanji dictionary record.
// Prints the COMPLETE flagged list (surface | reading | pos | 自動獲得 kv),
// all flagged records with |R| < kanjiCount (jukujikun-shaped, for human
// review), verifies the four named jukujikun records are unflagged, and
// re-checks the must-survive classes.
//
// Build (from repo root):
//   g++ -std=c++17 -O2 -ffast-math -Iinclude -Ithird_party/jumanpp/src \
//     -Ithird_party/utf8proc -Ibuild/eternitype/jpp/src/core/cfg \
//     -o /tmp/opencode/p_badreading2 probe_badreading2.cpp \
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

#include "core/dic/dic_entries.h"
#include "core/dic/dictionary.h"
#include "core/env.h"
#include "eternitype/morphemes.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumanpp_args.h"
#include "util/characters.h"

namespace core = jumanpp::core;
namespace dic = jumanpp::core::dic;
namespace chars = jumanpp::chars;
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

struct FlagInfo {
  size_t id;
  int32_t entryPtr;
  std::string surf, read, pos, sub, autogen;
  int kanji;
  int scp, rcp;
  bool r1k, r2, r3;
};

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s MODEL\n", argv[0]);
    return 2;
  }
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
  if (!MorphemeDictionary::load(env, &md).isOk()) {
    std::fprintf(stderr, "MorphemeDictionary::load FAILED\n");
    return 2;
  }
  std::printf("total morphemes = %zu\n", md.size());

  const dic::DictionaryField* posF = d.fieldByName(StringPiece("pos"));
  const dic::DictionaryField* subF = d.fieldByName(StringPiece("subpos"));
  const dic::DictionaryField* featF = d.fieldByName(StringPiece("features"));
  if (!featF) { std::printf("STOP: features field absent\n"); return 3; }
  const int featDataIdx = (featF->idxInEntry < 0) ? ~featF->idxInEntry : -1;
  auto fieldStr = [](const dic::DictionaryField* f, int32_t ptr) {
    StringPiece s;
    std::string out = "-";
    if (f != nullptr && ptr >= 0 && f->strings.readAt(ptr, &s)) out = sp2s(s);
    return out;
  };
  auto readAutogen = [&](const dic::DicEntryBuffer& buf) {
    auto data = buf.data();
    if (featDataIdx < 0 || (size_t)featDataIdx >= data.size()) return std::string("-");
    jumanpp::i32 ptr = data[featDataIdx];
    if (ptr < 0) return std::string("-");
    auto trav = featF->postions.kvListAt(ptr);
    while (trav.moveNext()) {
      StringPiece k, v;
      if (!featF->strings.readAt(trav.key(), &k)) continue;
      if (sp2s(k) != "自動獲得") continue;
      if (trav.hasValue() && featF->strings.readAt(trav.value(), &v))
        return std::string("自動獲得:") + sp2s(v);
      return std::string("自動獲得");
    }
    return std::string("-");
  };

  // pass 1: single-kanji (surface,reading) pairs
  std::vector<std::vector<char32_t>> surfCps;
  surfCps.reserve(md.size());
  std::map<std::pair<char32_t, std::string>, size_t> singleKanjiReading;
  for (size_t i = 0; i < md.size(); ++i) {
    std::string surf = sp2s(md.surface(i));
    auto v = cps(surf);
    surfCps.push_back(v);
    if (v.size() == 1 && isKanji(v[0]))
      singleKanjiReading[{v[0], sp2s(md.reading(i))}]++;
  }

  // pass 2: union predicate
  std::vector<FlagInfo> flags;
  size_t nR1k = 0, nR2 = 0, nR3 = 0;
  size_t nSingleKanjiNoun = 0, nKata = 0, nAlpha = 0, nVerbStem = 0, nAdjStem = 0;
  size_t hSingleKanjiNoun = 0, hKata = 0, hAlpha = 0, hVerbStem = 0, hAdjStem = 0;
  size_t hAnyClass = 0;
  for (size_t i = 0; i < md.size(); ++i) {
    const Morpheme& m = md.at(i);
    const auto& v = surfCps[i];
    std::string surf = sp2s(md.surface(i));
    std::string read = sp2s(md.reading(i));
    int scp = (int)v.size();
    int rcp = (int)cps(read).size();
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
    bool hit = f1 || f2 || f3;
    nR1k += f1; nR2 += f2; nR3 += f3;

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
    nSingleKanjiNoun += singleKanjiNoun; nKata += allKata; nAlpha += allAlpha;
    nVerbStem += verbStem; nAdjStem += adjStem;
    if (hit) {
      if (singleKanjiNoun) { ++hSingleKanjiNoun; ++hAnyClass; }
      if (allKata) { ++hKata; ++hAnyClass; }
      if (allAlpha) { ++hAlpha; ++hAnyClass; }
      if (verbStem) { ++hVerbStem; ++hAnyClass; }
      if (adjStem) { ++hAdjStem; ++hAnyClass; }
      dic::DicEntryBuffer buf;
      std::string autogen = "-";
      if (d.entries().fillBuffer(core::EntryPtr{m.entryPtrRaw}, &buf))
        autogen = readAutogen(buf);
      flags.push_back({i, m.entryPtrRaw, surf, read,
                       fieldStr(posF, m.posPtr), fieldStr(subF, m.subposPtr),
                       autogen, kanji, scp, rcp, f1, f2, f3});
    }
  }

  std::printf("\n== UNION R1k|R2|R3 flagged=%zu (R1k=%zu R2=%zu R3=%zu) ==\n",
              flags.size(), nR1k, nR2, nR3);
  std::printf("id | entryPtr | surface | reading | pos/subpos | kv(自動獲得) | which\n");
  for (const FlagInfo& f : flags) {
    std::printf("%zu | %d | %s | %s | %s/%s | %s | %s%s%s\n",
                f.id, f.entryPtr, f.surf.c_str(), f.read.c_str(), f.pos.c_str(),
                f.sub.c_str(), f.autogen.c_str(), f.r1k ? "R1k" : "",
                f.r2 ? (f.r1k ? "+R2" : "R2") : "",
                f.r3 ? ((f.r1k || f.r2) ? "+R3" : "R3") : "");
  }

  std::printf("\n== flagged records with |R| < kanjiCount (jukujikun-shaped) ==\n");
  size_t nShape = 0;
  for (const FlagInfo& f : flags) {
    if (f.rcp < f.kanji) {
      ++nShape;
      std::printf("  %s | %s | %s/%s | %s | |S|=%d |R|=%d kanji=%d\n",
                  f.surf.c_str(), f.read.c_str(), f.pos.c_str(), f.sub.c_str(),
                  f.autogen.c_str(), f.scp, f.rcp, f.kanji);
    }
  }
  if (nShape == 0) std::printf("  (none)\n");

  std::printf("\n== named jukujikun preservation check ==\n");
  const char* juku[][2] = {{"山毛欅", "ぶな"}, {"飯匙倩", "はぶ"},
                           {"蝦虎魚", "はぜ"}, {"胡頽子", "ぐみ"}};
  for (auto& j : juku) {
    bool found = false, flagged = false;
    for (size_t i = 0; i < md.size(); ++i) {
      if (sp2s(md.surface(i)) != j[0] || sp2s(md.reading(i)) != j[1]) continue;
      found = true;
      for (const FlagInfo& f : flags)
        if (f.id == i) flagged = true;
    }
    std::printf("  %s:%s present=%d flagged=%d -> %s\n", j[0], j[1],
                (int)found, (int)flagged, flagged ? "FAIL" : "preserved");
  }

  std::printf("\n== must-survive class hits (union) ==\n");
  std::printf("single-kanji noun total=%zu hits=%zu\n", nSingleKanjiNoun, hSingleKanjiNoun);
  std::printf("katakana-only     total=%zu hits=%zu\n", nKata, hKata);
  std::printf("alpha-only        total=%zu hits=%zu\n", nAlpha, hAlpha);
  std::printf("verb stems        total=%zu hits=%zu\n", nVerbStem, hVerbStem);
  std::printf("adjective stems   total=%zu hits=%zu\n", nAdjStem, hAdjStem);
  std::printf("any tracked class hit total=%zu\n", hAnyClass);
  return 0;
}
