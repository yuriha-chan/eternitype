// Stage C (IMPLPLAN-16 §C.4): refined bad-reading predicate, transcribed
// verbatim from probes/probe_f4refine.cpp (user-confirmed m1465).
#include "eternitype/bad_reading.h"

#include <string>
#include <utility>
#include <vector>

#include "eternitype/morphemes.h"
#include "util/characters.h"
#include "util/string_piece.h"

namespace eternitype {
namespace {

namespace chars = jumanpp::chars;
using jumanpp::StringPiece;

std::string sp2s(StringPiece sp) {
  return std::string(sp.begin(), sp.end());
}

std::vector<char32_t> cps(const std::string& s) {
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

bool isKanji(char32_t c) {
  return chars::IsCompatibleCharClass(chars::getCodeType(c),
                                      chars::CharacterClass::FAMILY_KANJI);
}

bool isKanaLike(char32_t c) {
  auto cc = chars::getCodeType(c);
  return chars::IsCompatibleCharClass(cc, chars::CharacterClass::FAMILY_KANA) ||
         chars::IsCompatibleCharClass(cc, chars::CharacterClass::CHOON);
}

bool isFigureOrSymbol(char32_t c) {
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

bool isAlpha(char32_t c) {
  return chars::IsCompatibleCharClass(chars::getCodeType(c),
                                      chars::CharacterClass::ALPH);
}

bool isLatinLetter(char32_t c) {
  return (c >= 0x41 && c <= 0x5A) || (c >= 0x61 && c <= 0x7A) ||
         (c >= 0xFF21 && c <= 0xFF3A) || (c >= 0xFF41 && c <= 0xFF5A);
}

bool isLatinOnly(const std::vector<char32_t>& v) {
  if (v.empty()) return false;
  for (char32_t c : v) {
    if (!isLatinLetter(c)) return false;
  }
  return true;
}

int scriptRuns(const std::vector<char32_t>& v) {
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
    if (k == 0) {
      prev = 0;
      continue;
    }
    if (k != prev) ++units;
    prev = k;
  }
  return units;
}

bool isKanaReading(const std::vector<char32_t>& readingCps) {
  if (readingCps.empty()) return false;
  for (char32_t c : readingCps) {
    if (!isKanaLike(c)) return false;
  }
  return true;
}

}  // namespace

jumanpp::Status BadReadingFilter::build(const MorphemeDictionary& dic,
                                        BadReadingFilter* out) {
  if (out == nullptr) {
    return jumanpp::Status::InvalidParameter() << "out must not be null";
  }
  for (size_t i = 0; i < dic.size(); ++i) {
    const std::vector<char32_t> v = cps(sp2s(dic.surface(i)));
    if (v.size() == 1 && isKanji(v[0])) {
      out->singleKanjiReading_.insert({v[0], sp2s(dic.reading(i))});
    }
  }
  return jumanpp::Status::Ok();
}

bool BadReadingFilter::isBad(jumanpp::StringPiece surface,
                             jumanpp::StringPiece reading,
                             bool autogenMarker) const {
  const std::vector<char32_t> v = cps(sp2s(surface));
  const std::vector<char32_t> rv = cps(sp2s(reading));
  const int scp = static_cast<int>(v.size());
  const int rcp = static_cast<int>(rv.size());
  int kanji = 0;
  for (char32_t c : v) {
    if (isKanji(c)) ++kanji;
  }

  const bool f1 = (kanji > 0 && scp >= 2 && rcp <= 1);
  const bool f2 = (kanji > 0 && rcp < scriptRuns(v));

  bool f3 = false;
  if (scp >= 2 && kanji == 1) {
    bool othersNonKana = true;
    char32_t kanjiCp = 0;
    for (char32_t c : v) {
      if (isKanji(c)) {
        kanjiCp = c;
      } else if (isKanaLike(c)) {
        othersNonKana = false;
      }
    }
    if (othersNonKana &&
        singleKanjiReading_.count({kanjiCp, sp2s(reading)}) != 0) {
      f3 = true;
    }
  }

  const bool base = f1 || f2 || f3;
  const bool latin = isLatinOnly(v);
  const bool f4a = latin && scp == 1 && isKanaReading(rv);
  const bool f4b = latin && autogenMarker;
  return base || f4a || f4b;
}

}  // namespace eternitype
