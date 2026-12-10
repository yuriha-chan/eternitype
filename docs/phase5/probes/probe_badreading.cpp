// probe_badreading: mechanical detection of "wrong reading" dictionary records.
// Motivating case: jumandic record 1296876 surface ２−３木, reading き
// (surface = fullwidth 2 + U+2212 + fullwidth 3 + 木). Enumerates all records
// through MorphemeDictionary and quantifies rules R1-R5 from
// docs/phase5/SPEC-INVESTIGATE-badreading.md. Also reads the raw `features`
// kv-list field (StringKVList, data field idxInEntry=-2 -> data index ~(-2)=1)
// to evaluate R4 (自動獲得 marker).
//
// Build (from repo root):
//   g++ -std=c++17 -O2 -ffast-math -Iinclude -Ithird_party/jumanpp/src \
//     -Ithird_party/utf8proc -Ibuild/eternitype/jpp/src/core/cfg \
//     -o /tmp/opencode/p probe.cpp src/dictionary/morphemes.cpp \
//     src/util/normalize.cpp -Wl,--start-group \
//     build/eternitype/jpp/src/core/libjpp_core.a \
//     build/eternitype/jpp/src/jumandic/libjpp_jumandic.a \
//     build/eternitype/jpp/src/rnn/libjpp_rnn.a \
//     build/eternitype/jpp/src/util/libjpp_util.a \
//     build/eternitype/jpp/libs/pathie-cpp/libpathie.a \
//     build/eternitype/libutf8proc_static.a -Wl,--end-group -lpthread

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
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

// Number of non-kana "units": maximal runs of one non-kana category (kanji /
// figure+symbol / alphabet / other). Unlike a plain non-kana run count, this
// splits ２−３木 into fig-run(２−３) + kanji-run(木) = 2, while 従兄弟 stays 1.
static int nonKanaUnits(const std::vector<char32_t>& v) {
  auto cat = [](char32_t c) -> int {
    if (isKanji(c)) return 1;
    if (isFigureOrSymbol(c)) return 2;
    if (isAlpha(c)) return 3;
    if (isKanaLike(c)) return 0;
    return 4;
  };
  int units = 0;
  int prev = 0;
  for (char32_t c : v) {
    int k = cat(c);
    if (k == 0) { prev = 0; continue; }
    if (k != prev) ++units;
    prev = k;
  }
  return units;
}

struct FeatureView {
  bool ok = false;
  bool hasAutogen = false;
  std::string autogenValue;
  std::string all;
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
  if (!exec.init(conf).isOk()) {
    std::fprintf(stderr, "init FAILED\n");
    return 2;
  }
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
  const dic::DictionaryField* ctF = d.fieldByName(StringPiece("conjtype"));
  const dic::DictionaryField* cfF = d.fieldByName(StringPiece("conjform"));
  const dic::DictionaryField* featF = d.fieldByName(StringPiece("features"));
  if (featF == nullptr) {
    std::printf("STOP: features field absent\n");
    return 3;
  }
  const int featDataIdx = (featF->idxInEntry < 0) ? ~featF->idxInEntry : -1;
  std::printf("features field: idxInEntry=%d dataIdx=%d type=%d\n",
              featF->idxInEntry, featDataIdx, (int)featF->columnType);

  auto fieldStr = [](const dic::DictionaryField* f, int32_t ptr) {
    StringPiece s;
    std::string out = "<bad>";
    if (f != nullptr && ptr >= 0 && f->strings.readAt(ptr, &s)) out = sp2s(s);
    return out;
  };

  auto readFeatures = [&](const dic::DicEntryBuffer& buf) {
    FeatureView fv;
    auto data = buf.data();
    if (featDataIdx < 0 || (size_t)featDataIdx >= data.size()) return fv;
    jumanpp::i32 ptr = data[featDataIdx];
    if (ptr < 0) return fv;
    auto trav = featF->postions.kvListAt(ptr);
    fv.ok = true;
    while (trav.moveNext()) {
      StringPiece k, v;
      if (!featF->strings.readAt(trav.key(), &k)) continue;
      std::string ks = sp2s(k);
      if (!fv.all.empty()) fv.all += " ";
      fv.all += ks;
      if (trav.hasValue() && featF->strings.readAt(trav.value(), &v)) {
        std::string vs = sp2s(v);
        fv.all += ":" + vs;
        if (ks == "自動獲得") {
          fv.hasAutogen = true;
          fv.autogenValue = vs;
        }
      }
    }
    return fv;
  };

  // ---- pass 1: harvest single-kanji surface -> reading set -----------------
  std::vector<std::vector<char32_t>> surfaceCps;
  surfaceCps.reserve(md.size());
  std::map<std::pair<char32_t, std::string>, size_t> singleKanjiReading;
  size_t singleKanjiRecords = 0;
  for (size_t i = 0; i < md.size(); ++i) {
    std::string surf = sp2s(md.surface(i));
    auto v = cps(surf);
    surfaceCps.push_back(v);
    if (v.size() == 1 && isKanji(v[0])) {
      singleKanjiReading[{v[0], sp2s(md.reading(i))}]++;
      ++singleKanjiRecords;
    }
  }
  std::printf("single-kanji records = %zu, distinct (kanji,reading) pairs = %zu\n",
              singleKanjiRecords, singleKanjiReading.size());

  // ---- pass 2: evaluate rules ---------------------------------------------
  struct Sample {
    size_t id;
    int32_t entryPtr;
    std::string surf, read, pos, sub, ct, cf, feats;
    bool autogen;
    uint32_t posId;
  };
  auto mkSample = [&](size_t i) {
    const Morpheme& m = md.at(i);
    Sample s;
    s.id = i;
    s.entryPtr = m.entryPtrRaw;
    s.surf = sp2s(md.surface(i));
    s.read = sp2s(md.reading(i));
    s.pos = fieldStr(posF, m.posPtr);
    s.sub = fieldStr(subF, m.subposPtr);
    s.ct = fieldStr(ctF, m.conjTypePtr);
    s.cf = fieldStr(cfF, m.conjFormPtr);
    s.posId = m.pos;
    // features only needed for R4 samples / target; read lazily by caller
    s.autogen = false;
    return s;
  };

  const size_t kMaxSamples = 60;
  struct RuleAcc {
    size_t count = 0;
    std::vector<Sample> samples;
  };
  RuleAcc r1, r2, r2b, r2pos, r2auto, r3, r4a, r4b, r4c, r5, r1k;
  RuleAcc r12k, r12all, r123;
  size_t nAutogen = 0;
  std::map<std::string, size_t> autogenRatioHist;  // floor(ratio*10) buckets
  std::map<std::pair<std::string, uint32_t>, size_t> posByRuleFlags;
  // legit-class counters
  size_t nSingleKanjiNoun = 0, nKata = 0, nAlpha = 0, nVerbStem = 0, nAdjStem = 0;
  size_t fSingleKanjiNoun[6] = {0}, fKata[6] = {0}, fAlpha[6] = {0},
         fVerbStem[6] = {0}, fAdjStem[6] = {0};

  // R5 grouping: baseformPtr -> list of (surface, reading, id)
  struct Sib { std::string surf, read; size_t id; };
  std::unordered_map<int32_t, std::vector<Sib>> byBase;
  byBase.reserve(md.size());
  for (size_t i = 0; i < md.size(); ++i) {
    const Morpheme& m = md.at(i);
    byBase[m.baseformPtr].push_back({sp2s(md.surface(i)), sp2s(md.reading(i)), i});
  }

  for (size_t i = 0; i < md.size(); ++i) {
    const Morpheme& m = md.at(i);
    const auto& v = surfaceCps[i];
    std::string surf = sp2s(md.surface(i));
    std::string read = sp2s(md.reading(i));
    int scp = (int)v.size();
    int rcp = (int)cps(read).size();
    int kanji = 0, figSym = 0, alpha = 0, kana = 0;
    for (char32_t c : v) {
      if (isKanji(c)) ++kanji;
      else if (isFigureOrSymbol(c)) ++figSym;
      else if (isAlpha(c)) ++alpha;
      else if (isKanaLike(c)) ++kana;
    }
    int runs = nonKanaUnits(v);
    bool allKata = !v.empty();
    bool allAlpha = !v.empty();
    for (char32_t c : v) {
      if (!chars::IsCompatibleCharClass(chars::getCodeType(c),
                                        chars::CharacterClass::FAMILY_KANA) &&
          c != U'ー')
        allKata = false;
      if (!isAlpha(c)) allAlpha = false;
    }

    bool f1 = (scp >= 2 && rcp <= 1);
    bool f2 = (kanji > 0 && rcp < runs);
    // R2b literal spec: kanji characters + maximal digit/symbol runs (non-kanji
    // figure/symbol only, so KANJI_FIGURE like 百 is not double-counted).
    int dsRuns = 0;
    int prevDs = 0;
    for (char32_t c : v) {
      int d = 0;
      if (!isKanji(c) && isFigureOrSymbol(c)) d = 1;
      if (d && !prevDs) ++dsRuns;
      prevDs = d;
    }
    bool f2b = (kanji > 0 && rcp < kanji + dsRuns);
    // R3: exactly one kanji, other cps all non-kana, (kanji,read) known
    bool f3 = false;
    if (scp >= 2 && kanji == 1 && kana == 0) {
      for (char32_t c : v)
        if (isKanji(c) && singleKanjiReading.count({c, read})) f3 = true;
    }

    FeatureView fv;
    bool needFeat = (md.size() > 0) && (featF != nullptr);
    if (needFeat) {
      dic::DicEntryBuffer buf;
      if (d.entries().fillBuffer(core::EntryPtr{m.entryPtrRaw}, &buf)) {
        fv = readFeatures(buf);
      }
    }
    if (fv.hasAutogen) {
      ++nAutogen;
      double ratio = rcp > 0 ? (double)scp / (double)rcp : 99.0;
      int bucket = (int)(ratio * 10.0);
      if (bucket > 99) bucket = 99;
      char kb[16];
      std::snprintf(kb, sizeof(kb), "%d", bucket);
      autogenRatioHist[kb]++;
    }
    bool f4a = fv.hasAutogen && scp >= 2 && rcp <= 1;
    bool f4b = fv.hasAutogen && scp >= 2 && rcp > 0 && (double)scp / rcp >= 2.0;
    bool f4c = fv.hasAutogen && scp >= 2 && rcp > 0 && (double)scp / rcp >= 3.0;

    bool f5 = false;
    {
      auto it = byBase.find(m.baseformPtr);
      if (it != byBase.end()) {
        for (const Sib& s : it->second) {
          if (s.id == i) continue;
          if (s.surf.size() > surf.size() && s.surf.compare(0, surf.size(), surf) == 0 &&
              s.read.size() > read.size() && s.read.compare(0, read.size(), read) == 0) {
            f5 = true;
            break;
          }
        }
      }
    }

    // classes
    bool isSingleKanjiNoun = (scp == 1 && kanji == 1 && m.pos == 6);
    if (isSingleKanjiNoun) {
      ++nSingleKanjiNoun;
      int k = 0;
      if (f1) fSingleKanjiNoun[k]++; k++;
      if (f2) fSingleKanjiNoun[k]++; k++;
      if (f3) fSingleKanjiNoun[k]++; k++;
      if (f4a) fSingleKanjiNoun[k]++; k++;
      if (f4b) fSingleKanjiNoun[k]++; k++;
      if (f5) fSingleKanjiNoun[k]++;
    }
    if (allKata) {
      ++nKata;
      int k = 0;
      if (f1) fKata[k]++; k++; if (f2) fKata[k]++; k++; if (f3) fKata[k]++; k++;
      if (f4a) fKata[k]++; k++; if (f4b) fKata[k]++; k++; if (f5) fKata[k]++;
    }
    if (allAlpha) {
      ++nAlpha;
      int k = 0;
      if (f1) fAlpha[k]++; k++; if (f2) fAlpha[k]++; k++; if (f3) fAlpha[k]++; k++;
      if (f4a) fAlpha[k]++; k++; if (f4b) fAlpha[k]++; k++; if (f5) fAlpha[k]++;
    }
    if (m.pos == 2 && m.conjForm == 1) {
      ++nVerbStem;
      int k = 0;
      if (f1) fVerbStem[k]++; k++; if (f2) fVerbStem[k]++; k++; if (f3) fVerbStem[k]++; k++;
      if (f4a) fVerbStem[k]++; k++; if (f4b) fVerbStem[k]++; k++; if (f5) fVerbStem[k]++;
    }
    if (m.pos == 3 && m.conjForm == 1) {
      ++nAdjStem;
      int k = 0;
      if (f1) fAdjStem[k]++; k++; if (f2) fAdjStem[k]++; k++; if (f3) fAdjStem[k]++; k++;
      if (f4a) fAdjStem[k]++; k++; if (f4b) fAdjStem[k]++; k++; if (f5) fAdjStem[k]++;
    }

    auto add = [&](RuleAcc& a, bool fire) {
      if (!fire) return;
      ++a.count;
      if (a.samples.size() < kMaxSamples) {
        Sample s = mkSample(i);
        s.feats = fv.all;
        s.autogen = fv.hasAutogen;
        a.samples.push_back(std::move(s));
      }
    };
    add(r1, f1);
    add(r2, f2);
    add(r2b, f2b);
    add(r2pos, f2 && m.pos == 6);
    add(r2auto, f2 && fv.hasAutogen);
    add(r3, f3);
    add(r4a, f4a);
    add(r4b, f4b);
    add(r4c, f4c);
    add(r5, f5);
    add(r1k, f1 && kanji > 0);
    add(r12k, (f1 && kanji > 0) || f2);
    add(r12all, f1 || f2);
    add(r123, f1 || f2 || f3);

    if (f1) posByRuleFlags[{"R1", m.pos}]++;
    if (f2) posByRuleFlags[{"R2", m.pos}]++;
    if (f3) posByRuleFlags[{"R3", m.pos}]++;
    if (f4b) posByRuleFlags[{"R4b", m.pos}]++;
  }

  auto dumpRule = [&](const char* name, const RuleAcc& a) {
    std::printf("\n== %s flagged=%zu ==\n", name, a.count);
    for (const Sample& s : a.samples) {
      std::printf("  id=%zu ptr=%d surf='%s' read='%s' pos=%s/%s ct=%s cf=%s autogen=%d feats=%.120s'\n",
                  s.id, s.entryPtr, s.surf.c_str(), s.read.c_str(), s.pos.c_str(),
                  s.sub.c_str(), s.ct.c_str(), s.cf.c_str(), (int)s.autogen,
                  s.feats.c_str());
    }
  };

  std::printf("\n== TARGET ２−３木 ==\n");
  for (size_t i = 0; i < md.size(); ++i) {
    if (sp2s(md.surface(i)) == "\xef\xbc\x92\xe2\x88\x92\xef\xbc\x93\xe6\x9c\xa8") {
      const Morpheme& m = md.at(i);
      dic::DicEntryBuffer buf;
      FeatureView fv;
      if (d.entries().fillBuffer(core::EntryPtr{m.entryPtrRaw}, &buf)) fv = readFeatures(buf);
      std::printf("  id=%zu ptr=%d surf='%s' read='%s' base='%s' pos=%u[%s] sub=%u[%s] ct=%u[%s] cf=%u[%s] autogen=%d feats=%.120s'\n",
                  i, m.entryPtrRaw, sp2s(md.surface(i)).c_str(), sp2s(md.reading(i)).c_str(),
                  sp2s(md.baseform(i)).c_str(), m.pos, fieldStr(posF, m.posPtr).c_str(),
                  m.subpos, fieldStr(subF, m.subposPtr).c_str(), m.conjType,
                  fieldStr(ctF, m.conjTypePtr).c_str(), m.conjForm,
                  fieldStr(cfF, m.conjFormPtr).c_str(), (int)fv.hasAutogen,
                  fv.all.c_str());
      const auto& sv = surfaceCps[i];
      std::string rd = sp2s(md.reading(i));
      std::printf("  surfaceCps=%zu readCps=%zu kanji=%d figSym=%d kana=%d runs=%d\n",
                  sv.size(), cps(rd).size(),
                  [&] { int n = 0; for (auto c : sv) n += isKanji(c); return n; }(),
                  [&] { int n = 0; for (auto c : sv) n += isFigureOrSymbol(c); return n; }(),
                  [&] { int n = 0; for (auto c : sv) n += isKanaLike(c); return n; }(),
                  nonKanaUnits(sv));
    }
  }

  dumpRule("R1 scp>=2 && rcp<=1", r1);
  dumpRule("R1k R1 && kanji>0", r1k);
  dumpRule("R2 kanji>0 && rcp < nonKanaUnits", r2);
  dumpRule("R2b kanji>0 && rcp < kanji+dsRuns", r2b);
  dumpRule("R2pos R2 && pos==名詞", r2pos);
  dumpRule("R2auto R2 && 自動獲得", r2auto);
  dumpRule("R3 one kanji + nonkana rest + reading==single-kanji reading", r3);
  dumpRule("R4a autogen && scp>=2 && rcp<=1", r4a);
  dumpRule("R4b autogen && scp/rcp>=2", r4b);
  dumpRule("R4c autogen && scp/rcp>=3", r4c);
  dumpRule("R5 reading/surface prefix of same-baseform sibling", r5);
  dumpRule("UNION R1k|R2", r12k);
  dumpRule("UNION R1|R2", r12all);
  dumpRule("UNION R1|R2|R3", r123);

  std::printf("\n== autogen count=%zu ==\n", nAutogen);
  std::printf("autogen ratio*10 histogram:\n");
  for (auto& kv : autogenRatioHist)
    std::printf("  ratio>=%.1f : %zu\n", std::stoi(kv.first) / 10.0, kv.second);
  std::printf("\npos histogram of flags (posId -> count):\n");
  {
    std::map<std::string, std::map<uint32_t, size_t>> m2;
    for (auto& kv : posByRuleFlags) m2[kv.first.first][kv.first.second] += kv.second;
    for (auto& rule : m2) {
      std::printf("  %s:", rule.first.c_str());
      for (auto& p : rule.second) std::printf(" [%u]=%zu", p.first, p.second);
      std::printf("\n");
    }
  }

  std::printf("\n== legit-class survival (counts) ==\n");
  std::printf("single-kanji noun total=%zu flags R1=%zu R2=%zu R3=%zu R4a=%zu R4b=%zu R5=%zu\n",
              nSingleKanjiNoun, fSingleKanjiNoun[0], fSingleKanjiNoun[1], fSingleKanjiNoun[2],
              fSingleKanjiNoun[3], fSingleKanjiNoun[4], fSingleKanjiNoun[5]);
  std::printf("katakana-only total=%zu flags R1=%zu R2=%zu R3=%zu R4a=%zu R4b=%zu R5=%zu\n",
              nKata, fKata[0], fKata[1], fKata[2], fKata[3], fKata[4], fKata[5]);
  std::printf("alpha-only total=%zu flags R1=%zu R2=%zu R3=%zu R4a=%zu R4b=%zu R5=%zu\n",
              nAlpha, fAlpha[0], fAlpha[1], fAlpha[2], fAlpha[3], fAlpha[4], fAlpha[5]);
  std::printf("verb stems(pos=2,cf=1) total=%zu flags R1=%zu R2=%zu R3=%zu R4a=%zu R4b=%zu R5=%zu\n",
              nVerbStem, fVerbStem[0], fVerbStem[1], fVerbStem[2], fVerbStem[3], fVerbStem[4], fVerbStem[5]);
  std::printf("adjective stems(pos=3,cf=1) total=%zu flags R1=%zu R2=%zu R3=%zu R4a=%zu R4b=%zu R5=%zu\n",
              nAdjStem, fAdjStem[0], fAdjStem[1], fAdjStem[2], fAdjStem[3], fAdjStem[4], fAdjStem[5]);
  return 0;
}
