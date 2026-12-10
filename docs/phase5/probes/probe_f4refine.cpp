// probe_f4refine: evidence for refining the F4 Latin-surface exclusion rule.
// Read-only investigation for docs/phase5/INVESTIGATE-f4-refine.md.
//
// Build (from repo root; mirrors production flags incl. -ffast-math):
//   g++ -std=c++17 -O2 -ffast-math -Iinclude -Ithird_party/jumanpp/src \
//     -Ithird_party/utf8proc -Ibuild/eternitype/jpp/src/core/cfg \
//     -o /tmp/opencode/p_f4refine docs/phase5/probes/probe_f4refine.cpp \
//     src/dictionary/morphemes.cpp src/util/normalize.cpp -Wl,--start-group \
//     build/eternitype/jpp/src/core/libjpp_core.a \
//     build/eternitype/jpp/src/jumandic/libjpp_jumandic.a \
//     build/eternitype/jpp/src/rnn/libjpp_rnn.a \
//     build/eternitype/jpp/src/util/libjpp_util.a \
//     build/eternitype/jpp/libs/pathie-cpp/libpathie.a \
//     build/eternitype/libutf8proc_static.a -Wl,--end-group -lpthread
//
// Candidate rules (all on Latin-only surfaces, explicit ASCII/fullwidth ranges):
//   RF4a: |S|==1 && kana-like reading
//   RF4b: has 自動獲得 StringKV key in features
//   RF4c: reading entirely katakana-script (KATAKANA/HANKAKU_KANA/CHOON)
//   RF4d: katakana form of the reading has no dictionary surface record
// Also: six user-cited records (full row + katakana-record existence), F4
// aggregates, per-candidate folds/samples/gates/must-survive/distinctReadings,
// and unions of all 15 combinations for the six verdicts.

#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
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

static void appendUtf8(std::string* out, char32_t c) {
  if (c < 0x80) {
    out->push_back(static_cast<char>(c));
  } else if (c < 0x800) {
    out->push_back(static_cast<char>(0xC0 | (c >> 6)));
    out->push_back(static_cast<char>(0x80 | (c & 0x3F)));
  } else if (c < 0x10000) {
    out->push_back(static_cast<char>(0xE0 | (c >> 12)));
    out->push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | (c & 0x3F)));
  } else {
    out->push_back(static_cast<char>(0xF0 | (c >> 18)));
    out->push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | (c & 0x3F)));
  }
}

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
static bool isKatakanaScript(char32_t c) {
  auto cc = chars::getCodeType(c);
  uint32_t bits = static_cast<uint32_t>(cc);
  return (bits & static_cast<uint32_t>(chars::CharacterClass::KATAKANA)) != 0 ||
         (bits & static_cast<uint32_t>(chars::CharacterClass::HANKAKU_KANA)) != 0 ||
         (bits & static_cast<uint32_t>(chars::CharacterClass::CHOON)) != 0;
}
static bool isLatinLetter(char32_t c) {
  return (c >= 0x41 && c <= 0x5A) || (c >= 0x61 && c <= 0x7A) ||
         (c >= 0xFF21 && c <= 0xFF3A) || (c >= 0xFF41 && c <= 0xFF5A);
}
static bool isF4(const std::vector<char32_t>& S) {
  if (S.empty()) return false;
  for (char32_t c : S)
    if (!isLatinLetter(c)) return false;
  return true;
}
// Hiragana -> katakana for the established-record lookup (ー and katakana pass
// through; Latin/digits pass through too, so reading==surface Latin records
// trivially hit their own surface).
static std::string widthFoldLower(const std::string& s) {
  std::string out;
  for (char32_t c : cps(s)) {
    if (c >= 0xFF21 && c <= 0xFF3A) c -= 0xFEE0;
    else if (c >= 0xFF41 && c <= 0xFF5A) c -= 0xFEE0;
    if (c >= U'A' && c <= U'Z') c += 32;
    appendUtf8(&out, c);
  }
  return out;
}
static std::string katakanaForm(const std::string& read) {
  std::string out;
  for (char32_t c : cps(read)) {
    if (c >= 0x3041 && c <= 0x3096) c += 0x60;
    appendUtf8(&out, c);
  }
  return out;
}

struct FeatureView {
  bool ok = false;
  bool hasAutogen = false;
  std::string all;
};

struct CandStats {
  size_t count = 0;
  std::vector<size_t> flaggedSamples;
  std::vector<size_t> unflaggedSamples;
};

static std::string posSub(const dic::DictionaryField* posF,
                          const dic::DictionaryField* subF, const Morpheme& m) {
  StringPiece s;
  std::string p = "-";
  if (posF != nullptr && m.posPtr >= 0 && posF->strings.readAt(m.posPtr, &s)) p = sp2s(s);
  StringPiece s2;
  std::string sp = "-";
  if (subF != nullptr && m.subposPtr >= 0 && subF->strings.readAt(m.subposPtr, &s2)) sp = sp2s(s2);
  return p + "/" + sp;
}

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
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
  if (!MorphemeDictionary::load(env, &md).isOk()) { std::fprintf(stderr, "md FAILED\n"); return 2; }

  const dic::DictionaryField* posF = d.fieldByName(StringPiece("pos"));
  const dic::DictionaryField* subF = d.fieldByName(StringPiece("subpos"));
  const dic::DictionaryField* ctF = d.fieldByName(StringPiece("conjtype"));
  const dic::DictionaryField* cfF = d.fieldByName(StringPiece("conjform"));
  const dic::DictionaryField* featF = d.fieldByName(StringPiece("features"));
  if (featF == nullptr) { std::printf("STOP: features field absent\n"); return 3; }
  const int featDataIdx = (featF->idxInEntry < 0) ? ~featF->idxInEntry : -1;

  auto fieldStr = [](const dic::DictionaryField* f, int32_t ptr) {
    StringPiece s;
    std::string out = "-";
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
        if (ks == "自動獲得") fv.hasAutogen = true;
      }
    }
    return fv;
  };
  auto featuresOf = [&](size_t i) {
    FeatureView fv;
    dic::DicEntryBuffer buf;
    if (d.entries().fillBuffer(core::EntryPtr{md.at(i).entryPtrRaw}, &buf)) fv = readFeatures(buf);
    return fv;
  };
  // Guard the raw features read so one malformed pointer cannot abort the scan.
  std::vector<size_t> badFeatureIds;
  auto featuresSafe = [&](size_t i) {
    try {
      return featuresOf(i);
    } catch (const std::exception&) {
      badFeatureIds.push_back(i);
      return FeatureView{};
    }
  };

  // ---- per-record precomputation ------------------------------------------
  const size_t N = md.size();
  std::vector<uint8_t> vF4(N, 0), vKana(N, 0), vKata(N, 0), vLetter(N, 0), vMark(N, 0);
  std::vector<uint8_t> vClass(N, 0);  // bit0 single-kanji noun, bit1 katakana-only,
                                      // bit2 verb stem, bit3 adj stem, bit4 pos=名詞
  std::unordered_set<std::string> surfaces;
  surfaces.reserve(N);
  for (size_t i = 0; i < N; ++i) {
    const Morpheme& m = md.at(i);
    std::string surf = sp2s(md.surface(i));
    auto sv = cps(surf);
    surfaces.insert(surf);
    vF4[i] = isF4(sv);
    vLetter[i] = (sv.size() == 1 && vF4[i]);
    auto rv = cps(sp2s(md.reading(i)));
    bool nonEmpty = !rv.empty();
    bool kana = nonEmpty, kata = nonEmpty;
    for (char32_t c : rv) {
      if (!isKanaLike(c)) kana = false;
      if (!isKatakanaScript(c)) kata = false;
    }
    vKana[i] = kana;
    vKata[i] = kata;
    int kanji = 0;
    bool allKata = !sv.empty();
    for (char32_t c : sv) {
      if (isKanji(c)) ++kanji;
      if (!chars::IsCompatibleCharClass(chars::getCodeType(c),
                                        chars::CharacterClass::FAMILY_KANA) &&
          c != U'ー')
        allKata = false;
    }
    uint8_t cb = 0;
    if (sv.size() == 1 && kanji == 1 && m.pos == 6) cb |= 1u;
    if (allKata) cb |= 2u;
    if (m.pos == 2 && m.conjForm == 1) cb |= 4u;
    if (m.pos == 3 && m.conjForm == 1) cb |= 8u;
    if (m.pos == 6) cb |= 16u;
    vClass[i] = cb;
  }
  size_t f4Total = 0;
  for (size_t i = 0; i < N; ++i) f4Total += vF4[i];
  for (size_t i = 0; i < N; ++i)
    if (vF4[i]) vMark[i] = featuresSafe(i).hasAutogen ? 1 : 0;

  auto bitsOf = [&](size_t i) -> unsigned {
    if (!vF4[i]) return 0;
    unsigned b = 0;
    if (vLetter[i] && vKana[i]) b |= 1u;
    if (vMark[i]) b |= 2u;
    if (vKata[i]) b |= 4u;
    {
      std::string kf = katakanaForm(sp2s(md.reading(i)));
      if (!kf.empty() && surfaces.count(kf) == 0) b |= 8u;
    }
    return b;
  };

  // ---- 1+2. six user-cited records ----------------------------------------
  struct Target { const char* label; const char* surf; const char* read; };
  const Target targets[] = {
      {"ASEAN", "ASEAN", "あせあん"},
      {"NAFTA", "NAFTA", "なふた"},
      {"kHz", "ｋＨｚ", "きろへるつ"},
      {"S", "S", "しょうわ"},
      {"ELLE", "ＥＬＬＥ", "エル"},
      {"akira", "ａｋｉｒａ", "あきら"},
  };
  const int NT = (int)(sizeof(targets) / sizeof(targets[0]));
  std::vector<std::vector<size_t>> exact(NT);
  std::vector<std::vector<size_t>> nearSurf(NT), nearRead(NT);
  for (size_t i = 0; i < N; ++i) {
    std::string surf = sp2s(md.surface(i));
    std::string read = sp2s(md.reading(i));
    for (int t = 0; t < NT; ++t) {
      if (surf == targets[t].surf && read == targets[t].read) exact[t].push_back(i);
      else if (surf == targets[t].surf) {
        if (nearSurf[t].size() < 12) nearSurf[t].push_back(i);
      } else if (read == targets[t].read) {
        if (nearRead[t].size() < 12) nearRead[t].push_back(i);
      }
    }
  }

  std::printf("== 1. SIX USER-CITED RECORDS (exact surface+reading) ==\n");
  for (int t = 0; t < NT; ++t) {
    std::printf("\n-- %s: surface='%s' reading='%s' exact_matches=%zu --\n", targets[t].label,
                targets[t].surf, targets[t].read, exact[t].size());
    if (exact[t].empty()) {
      std::printf("  NOT FOUND by exact (surface,reading).\n");
      std::printf("  same-surface near-misses (%zu shown):\n", nearSurf[t].size());
      for (size_t id : nearSurf[t])
        std::printf("    id=%zu ptr=%d surf='%s' read='%s' pos=%s\n", id, md.at(id).entryPtrRaw,
                    sp2s(md.surface(id)).c_str(), sp2s(md.reading(id)).c_str(),
                    posSub(posF, subF, md.at(id)).c_str());
      std::printf("  same-reading near-misses (%zu shown):\n", nearRead[t].size());
      for (size_t id : nearRead[t])
        std::printf("    id=%zu ptr=%d surf='%s' read='%s' pos=%s\n", id, md.at(id).entryPtrRaw,
                    sp2s(md.surface(id)).c_str(), sp2s(md.reading(id)).c_str(),
                    posSub(posF, subF, md.at(id)).c_str());
      std::string want = widthFoldLower(targets[t].surf);
      std::printf("  width-folded-surface matches for '%s' (up to 12):\n", want.c_str());
      size_t shown = 0;
      for (size_t id = 0; id < N && shown < 12; ++id) {
        if (widthFoldLower(sp2s(md.surface(id))) != want) continue;
        ++shown;
        std::printf("    id=%zu ptr=%d surf='%s' read='%s' pos=%s\n", id, md.at(id).entryPtrRaw,
                    sp2s(md.surface(id)).c_str(), sp2s(md.reading(id)).c_str(),
                    posSub(posF, subF, md.at(id)).c_str());
      }
      if (shown == 0) std::printf("    (none)\n");
      std::printf("  F4 records with same reading (up to 12):\n");
      shown = 0;
      for (size_t id = 0; id < N && shown < 12; ++id) {
        if (!vF4[id] || sp2s(md.reading(id)) != targets[t].read) continue;
        ++shown;
        std::printf("    id=%zu ptr=%d surf='%s' read='%s' pos=%s mark=%d bits=%u\n", id,
                    md.at(id).entryPtrRaw, sp2s(md.surface(id)).c_str(),
                    sp2s(md.reading(id)).c_str(), posSub(posF, subF, md.at(id)).c_str(),
                    (int)vMark[id], bitsOf(id));
      }
      if (shown == 0) std::printf("    (none)\n");
      continue;
    }
    for (size_t id : exact[t]) {
      const Morpheme& m = md.at(id);
      FeatureView fv = featuresSafe(id);
      auto sv = cps(sp2s(md.surface(id)));
      auto rv = cps(sp2s(md.reading(id)));
      unsigned b = bitsOf(id);
      std::printf(
          "  id=%zu ptr=%d surf='%s' read='%s' base='%s' pos=%u[%s] sub=%u[%s] "
          "ct=%u[%s] cf=%u[%s] |S|=%zu |R|=%zu autogen=%d cand_bits=%u%s%s%s%s\n",
          id, m.entryPtrRaw, sp2s(md.surface(id)).c_str(), sp2s(md.reading(id)).c_str(),
          sp2s(md.baseform(id)).c_str(), m.pos, fieldStr(posF, m.posPtr).c_str(), m.subpos,
          fieldStr(subF, m.subposPtr).c_str(), m.conjType, fieldStr(ctF, m.conjTypePtr).c_str(),
          m.conjForm, fieldStr(cfF, m.conjFormPtr).c_str(), sv.size(), rv.size(),
          (int)fv.hasAutogen, b, (b & 1u) ? " RF4a" : "", (b & 2u) ? " RF4b" : "",
          (b & 4u) ? " RF4c" : "", (b & 8u) ? " RF4d" : "");
      std::printf("    features=%.400s\n", fv.all.c_str());
    }
  }

  std::printf("\n== 2. KATAKANA-FORM RECORD EXISTENCE FOR THE SIX ==\n");
  for (int t = 0; t < NT; ++t) {
    std::string kf = katakanaForm(targets[t].read);
    std::printf("\n-- %s: reading='%s' katakana='%s' --\n", targets[t].label, targets[t].read,
                kf.c_str());
    if (kf.empty()) { std::printf("  empty reading -> no lookup\n"); continue; }
    size_t shown = 0, hits = 0;
    for (size_t i = 0; i < N; ++i) {
      if (sp2s(md.surface(i)) != kf) continue;
      ++hits;
      if (shown < 6) {
        ++shown;
        const Morpheme& m = md.at(i);
        std::printf("  record id=%zu ptr=%d surf='%s' read='%s' pos=%s\n", i, m.entryPtrRaw,
                    sp2s(md.surface(i)).c_str(), sp2s(md.reading(i)).c_str(),
                    posSub(posF, subF, m).c_str());
      }
    }
    std::printf("  katakana-form surface records: %s (%zu)\n", hits ? "FOUND" : "NOT FOUND", hits);
  }

  // ---- 3. F4 aggregates ----------------------------------------------------
  size_t f4Kana = 0, f4NonKana = 0, f4Mark = 0, f4KanaMark = 0, f4NonKanaMark = 0;
  size_t f4Letter = 0, f4LetterKana = 0, f4LetterMark = 0;
  std::vector<size_t> f4KanaNoMarkIds;
  std::map<std::pair<std::string, std::string>, size_t> kanaPosHist;
  for (size_t i = 0; i < N; ++i) {
    if (!vF4[i]) continue;
    if (vKana[i]) {
      ++f4Kana;
      if (vMark[i]) ++f4KanaMark;
      else if (f4KanaNoMarkIds.size() < 40) f4KanaNoMarkIds.push_back(i);
      ++kanaPosHist[{fieldStr(posF, md.at(i).posPtr), fieldStr(subF, md.at(i).subposPtr)}];
    } else {
      ++f4NonKana;
      if (vMark[i]) ++f4NonKanaMark;
    }
    if (vMark[i]) ++f4Mark;
    if (vLetter[i]) {
      ++f4Letter;
      if (vKana[i]) ++f4LetterKana;
      if (vMark[i]) ++f4LetterMark;
    }
  }
  std::printf("\n== 3. F4 AGGREGATES (over %zu F4 records) ==\n", f4Total);
  std::printf("(a) has 自動獲得 marker: %zu / %zu\n", f4Mark, f4Total);
  std::printf("(b) kana-reading=%zu (marker %zu) | non-kana=%zu (marker %zu)\n", f4Kana,
              f4KanaMark, f4NonKana, f4NonKanaMark);
  std::printf("(d) single-Latin-letter surface=%zu (kana-reading %zu, marker %zu)\n", f4Letter,
              f4LetterKana, f4LetterMark);
  std::vector<std::pair<std::pair<std::string, std::string>, size_t>> ph(kanaPosHist.begin(),
                                                                        kanaPosHist.end());
  std::sort(ph.begin(), ph.end(),
            [](const auto& a, const auto& b) { return a.second > b.second; });
  std::printf("(c) pos/subpos top-10 for kana-reading subset:\n");
  for (size_t k = 0; k < ph.size() && k < 10; ++k)
    std::printf("    %s = %zu\n", (ph[k].first.first + "/" + ph[k].first.second).c_str(),
                ph[k].second);
  std::printf("(e) kana-reading F4 records WITHOUT 自動獲得 marker = %zu; samples (up to 40):\n",
              f4Kana - f4KanaMark);
  for (size_t id : f4KanaNoMarkIds)
    std::printf("    surf='%s' read='%s' pos=%s\n", sp2s(md.surface(id)).c_str(),
                sp2s(md.reading(id)).c_str(), posSub(posF, subF, md.at(id)).c_str());

  // ---- 4. candidates -------------------------------------------------------
  const char* cnames[4] = {"RF4a", "RF4b", "RF4c", "RF4d"};
  size_t cCount[4] = {0, 0, 0, 0};
  size_t cKanaTotal[4] = {0, 0, 0, 0};
  std::vector<size_t> cFlagSamples[4], cUnflagSamples[4];
  struct Stat { uint32_t total = 0; uint32_t byBits[16] = {0}; };
  std::unordered_map<std::u32string, Stat> readingStats;
  readingStats.reserve(1200000);

  size_t clsTotal[5] = {0, 0, 0, 0, 0};
  size_t clsHit[5][4] = {{0}};

  size_t scanned = 0;
  for (size_t i = 0; i < N; ++i) {
    ++scanned;
    unsigned b = bitsOf(i);
    for (int c = 0; c < 4; ++c) {
      if (b & (1u << c)) {
        ++cCount[c];
        if (vKana[i]) ++cKanaTotal[c];
        if (vKana[i] && cFlagSamples[c].size() < 10) cFlagSamples[c].push_back(i);
      } else if (vF4[i] && vKana[i] && cUnflagSamples[c].size() < 10) {
        cUnflagSamples[c].push_back(i);
      }
    }
    for (int k = 0; k < 5; ++k) {
      if ((vClass[i] >> k) & 1u) {
        ++clsTotal[k];
        for (int c = 0; c < 4; ++c)
          if (b & (1u << c)) ++clsHit[k][c];
      }
    }
    std::u32string norm = jime::normalize(sp2s(md.reading(i)));
    if (!norm.empty()) {
      Stat& st = readingStats[norm];
      ++st.total;
      ++st.byBits[b & 15u];
    }
  }

  auto sampleLine = [&](size_t i) {
    std::printf("      surf='%s' read='%s' |S|=%zu marker=%d pos=%s\n",
                sp2s(md.surface(i)).c_str(), sp2s(md.reading(i)).c_str(),
                cps(sp2s(md.surface(i))).size(), (int)vMark[i],
                posSub(posF, subF, md.at(i)).c_str());
  };

  std::printf("\n== 4. CANDIDATE RULES ==\n");
  for (int c = 0; c < 4; ++c) {
    std::printf("\n-- %s: flags=%zu (kana-reading flagged %zu) --\n", cnames[c], cCount[c],
                cKanaTotal[c]);
    std::printf("  six-record verdicts:\n");
    for (int t = 0; t < NT; ++t) {
      int flags = 0, kana = 0;
      for (size_t id : exact[t]) {
        ++kana;
        if (bitsOf(id) & (1u << c)) ++flags;
      }
      std::printf("    %-5s matches=%zu flagged=%d -> %s\n", targets[t].label, exact[t].size(),
                  flags, flags > 0 ? "EXCLUDED" : "kept");
    }
    std::printf("  flagged samples (kana reading, up to 10):\n");
    for (size_t id : cFlagSamples[c]) sampleLine(id);
    if (cFlagSamples[c].empty()) std::printf("    (none)\n");
    std::printf("  UNFLAGGED F4 samples (kana reading, up to 10):\n");
    for (size_t id : cUnflagSamples[c]) sampleLine(id);
    if (cUnflagSamples[c].empty()) std::printf("    (none)\n");
  }

  // ---- combination verdicts ----------------------------------------------
  size_t comboCount[16] = {0};
  for (size_t i = 0; i < N; ++i) ++comboCount[bitsOf(i) & 15u];
  auto comboSize = [&](unsigned m) -> size_t {
    size_t s = 0;
    for (unsigned b = 1; b < 16; ++b)
      if (b & m) s += comboCount[b];
    return s;
  };
  std::printf("\n== 4b. COMBINATION VERDICTS (union of candidates; six records) ==\n");
  std::printf("%-14s %8s  %s\n", "mask", "flags", "A:N:K | S:E:a");
  for (unsigned m = 1; m < 16; ++m) {
    std::string row;
    for (int t = 0; t < NT; ++t) {
      int flags = 0;
      for (size_t id : exact[t])
        if (bitsOf(id) & m) ++flags;
      row += (flags > 0 ? "EXCL" : "keep");
      row += (t == 2 || t == 5) ? " | " : (t == NT - 1 ? "" : ":");
    }
    std::printf("%-14u %8zu  %s\n", m, comboSize(m), row.c_str());
  }

  // Recommended-combination keep-class (mask 3 = RF4a|RF4b).
  {
    size_t fk = 0, fn = 0, kk = 0, kn = 0;
    std::vector<size_t> keepKana;
    for (size_t i = 0; i < N; ++i) {
      if (!vF4[i]) continue;
      bool flag = (bitsOf(i) & 3u) != 0;
      if (vKana[i]) {
        if (flag) ++fk;
        else { ++kk; if (keepKana.size() < 15) keepKana.push_back(i); }
      } else {
        if (flag) ++fn;
        else ++kn;
      }
    }
    std::printf("\n== 4c. MASK 3 (RF4a|RF4b) KEEP CLASS ==\n");
    std::printf("  kana-reading: flagged=%zu kept=%zu | non-kana: flagged=%zu kept=%zu\n", fk, kk,
                fn, kn);
    std::printf("  kept kana-reading samples (up to 15):\n");
    for (size_t id : keepKana)
      std::printf("    surf='%s' read='%s' pos=%s\n", sp2s(md.surface(id)).c_str(),
                  sp2s(md.reading(id)).c_str(), posSub(posF, subF, md.at(id)).c_str());
  }

  // ---- 5. gates / must-survive -------------------------------------------
  std::printf("\n== 5. MUST-SURVIVE CLASS HITS ==\n");
  const char* clsNames[5] = {"single-kanji noun", "katakana-only", "verb stems",
                             "adjective stems", "pos=名詞(all)"};
  for (int k = 0; k < 5; ++k) {
    std::printf("  %-18s total=%zu", clsNames[k], clsTotal[k]);
    for (int c = 0; c < 4; ++c) std::printf(" %s=%zu", cnames[c], clsHit[k][c]);
    std::printf("\n");
  }

  std::printf("\n== 5b. JUKUJIKUN ==\n");
  const char* juku[][2] = {{"山毛欅", "ぶな"}, {"飯匙倩", "はぶ"},
                           {"蝦虎魚", "はぜ"}, {"胡頽子", "ぐみ"}};
  for (auto& j : juku) {
    bool found = false;
    int flags[4] = {0, 0, 0, 0};
    for (size_t i = 0; i < N; ++i) {
      if (sp2s(md.surface(i)) != j[0] || sp2s(md.reading(i)) != j[1]) continue;
      found = true;
      unsigned b = bitsOf(i);
      for (int c = 0; c < 4; ++c)
        if (b & (1u << c)) flags[c] = 1;
    }
    std::printf("  %s:%s present=%d", j[0], j[1], (int)found);
    for (int c = 0; c < 4; ++c) std::printf(" %s_hit=%d", cnames[c], flags[c]);
    std::printf("\n");
  }

  std::printf("\n== 5c. GATE NODES (top-1 of 11 inputs) ==\n");
  std::vector<std::string> gateInputs = {
      "きょうはいしゃにいく", "はし", "ほんをよんだ",
      "にわにはにわにわとりがいる", "とうきょうだいがく", "コンピューター",
      "てすとようみとうろくご", "医者に行った", "本を読んだ",
      "今日は医者に行く", "ぴぽぱぺぽをよんだ"};
  size_t nodeTotal = 0, nodeHits[4] = {0, 0, 0, 0};
  for (const std::string& input : gateInputs) {
    if (!exec.analyze(input).isOk()) { std::printf("  input '%s': analyze FAILED\n", input.c_str()); continue; }
    auto* analyzer = exec.analyzerPtr();
    jana::AnalysisResult ar;
    if (!ar.reset(*analyzer)) continue;
    jana::AnalysisPath path;
    if (!ar.fillTop1(&path)) continue;
    const auto& om = analyzer->output();
    jana::StringField surfF, readF;
    if (!om.stringField("surface", &surfF) || !om.stringField("reading", &readF)) continue;
    jana::ConnectionPtr c;
    while (path.nextBoundary()) {
      while (path.nextNode(&c)) {
        jana::NodeWalker walker;
        if (!om.locate(c.latticeNodePtr(), &walker)) continue;
        std::string surf = surfF[walker].str();
        std::string read = readF[walker].str();
        ++nodeTotal;
        auto sv = cps(surf);
        if (!isF4(sv)) continue;
        auto rv = cps(read);
        bool kana = !rv.empty(), kata = !rv.empty();
        for (char32_t cp : rv) {
          if (!isKanaLike(cp)) kana = false;
          if (!isKatakanaScript(cp)) kata = false;
        }
        bool marker = false;
        for (size_t i = 0; i < N && !marker; ++i)
          if (sp2s(md.surface(i)) == surf && sp2s(md.reading(i)) == read && vMark[i]) marker = true;
        if (sv.size() == 1 && kana) ++nodeHits[0];
        if (marker) ++nodeHits[1];
        if (kata) ++nodeHits[2];
        if (!katakanaForm(read).empty() && surfaces.count(katakanaForm(read)) == 0) ++nodeHits[3];
        std::printf("  F4 node hit: '%s' read='%s'\n", surf.c_str(), read.c_str());
      }
    }
  }
  std::printf("  gate nodes=%zu", nodeTotal);
  for (int c = 0; c < 4; ++c) std::printf(" %s_hits=%zu", cnames[c], nodeHits[c]);
  std::printf(" -> %s\n",
              (nodeHits[0] + nodeHits[1] + nodeHits[2] + nodeHits[3]) == 0 ? "GREEN" : "RED");

  // ---- 6. distinct readings ----------------------------------------------
  size_t baseline = readingStats.size();
  std::printf("\n== 6. DISTINCT READINGS (baseline %zu) ==\n", baseline);
  for (int c = 0; c < 4; ++c) {
    size_t removed = 0;
    for (auto& kv : readingStats) {
      const Stat& st = kv.second;
      size_t hit = 0;
      for (unsigned b = 1; b < 16; ++b)
        if (b & (1u << c)) hit += st.byBits[b];
      if (hit == st.total) ++removed;
    }
    std::printf("  %s: removed=%zu -> %zu\n", cnames[c], removed, baseline - removed);
  }
  for (int m = 1; m < 16; ++m) {
    size_t removed = 0;
    for (auto& kv : readingStats) {
      const Stat& st = kv.second;
      size_t hit = 0;
      for (unsigned b = 1; b < 16; ++b)
        if (b & (unsigned)m) hit += st.byBits[b];
      if (hit == st.total) ++removed;
    }
    std::printf("  mask=%u: removed=%zu -> %zu\n", m, removed, baseline - removed);
  }
  std::printf("\nscanned=%zu of %zu\n", scanned, N);
  std::printf("unreadable-features records=%zu\n", badFeatureIds.size());
  for (size_t k = 0; k < badFeatureIds.size() && k < 20; ++k) {
    size_t id = badFeatureIds[k];
    std::printf("  id=%zu surf='%s' read='%s' pos=%s\n", id, sp2s(md.surface(id)).c_str(),
                sp2s(md.reading(id)).c_str(), posSub(posF, subF, md.at(id)).c_str());
  }
  return 0;
}
