// Copyright 2026 Yuriha
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <catch.hpp>

#include <cstdio>
#include <string>
#include <string_view>

#include "jumanpp_ime/normalize.h"

namespace {

std::string showCodepoints(std::u32string_view cps) {
  if (cps.empty()) {
    return "(empty)";
  }
  std::string out;
  char buf[16];
  for (char32_t cp : cps) {
    std::snprintf(buf, sizeof(buf), "U+%04X ", static_cast<unsigned>(cp));
    out += buf;
  }
  out.pop_back();
  return out;
}

}  // namespace

using jumanpp::ime::normalize;
using jumanpp::ime::toUtf8;

TEST_CASE("NFC composes combining dakuten onto hiragana", "[normalize][nfc]") {
  const std::u32string ka = normalize(u8"\u304B\u3099");
  INFO("normalize(か+U+3099) = " << showCodepoints(ka));
  REQUIRE(ka.size() == 1);
  REQUIRE(ka == std::u32string(U"\u304C"));

  const std::u32string chi = normalize(u8"\u3061\u3099");
  INFO("normalize(ち+U+3099) = " << showCodepoints(chi));
  REQUIRE(chi.size() == 1);
  REQUIRE(chi == std::u32string(U"\u3062"));
  REQUIRE(chi != std::u32string(U"\u3058"));
}

TEST_CASE("Katakana is folded to hiragana", "[normalize][kana]") {
  const std::u32string hashi = normalize(u8"\u30CF\u30B7");
  INFO("normalize(ハシ) = " << showCodepoints(hashi));
  REQUIRE(hashi.size() == 2);
  REQUIRE(hashi == std::u32string(U"\u306F\u3057"));

  const std::u32string vu = normalize(u8"\u30F4");
  INFO("normalize(ヴ) = " << showCodepoints(vu));
  REQUIRE(vu.size() == 1);
  REQUIRE(vu == std::u32string(U"\u3094"));
}

TEST_CASE("Half-width katakana is widened and folded to hiragana",
          "[normalize][halfwidth]") {
  const std::u32string ga = normalize(u8"\uFF76\uFF9E");
  INFO("normalize(ｶﾞ) = " << showCodepoints(ga));
  REQUIRE(ga.size() == 1);
  REQUIRE(ga == std::u32string(U"\u304C"));

  const std::u32string pa = normalize(u8"\uFF8A\uFF9F");
  INFO("normalize(ﾊﾟ) = " << showCodepoints(pa));
  REQUIRE(pa.size() == 1);
  REQUIRE(pa == std::u32string(U"\u3071"));

  const std::u32string vu = normalize(u8"\uFF73\uFF9E");
  INFO("normalize(ｳﾞ) = " << showCodepoints(vu));
  REQUIRE(vu.size() == 1);
  REQUIRE(vu == std::u32string(U"\u3094"));

  const std::u32string gundaa = normalize(u8"\uFF76\uFF9E\uFF9D\uFF80\uFF9E\uFF70");
  INFO("normalize(ｶﾞﾝﾀﾞｰ) = " << showCodepoints(gundaa));
  REQUIRE(gundaa == std::u32string(U"\u304C\u3093\u3060\u30FC"));

  const std::u32string period = normalize(u8"\uFF61");
  INFO("normalize(｡) = " << showCodepoints(period));
  REQUIRE(period.size() == 1);
  REQUIRE(period == std::u32string(U"\u3002"));
}

TEST_CASE("Long vowel mark is preserved", "[normalize][longvowel]") {
  const std::u32string coffee = normalize(u8"\u30B3\u30FC\u30D2\u30FC");
  INFO("normalize(コーヒー) = " << showCodepoints(coffee));
  REQUIRE(coffee.size() == 4);
  REQUIRE(coffee == std::u32string(U"\u3053\u30FC\u3072\u30FC"));

  const std::u32string halfwidth = normalize(u8"\uFF70");
  INFO("normalize(ｰ) = " << showCodepoints(halfwidth));
  REQUIRE(halfwidth.size() == 1);
  REQUIRE(halfwidth == std::u32string(U"\u30FC"));
}

TEST_CASE("Sokuon and small kana remain distinct", "[normalize][sokuon]") {
  const std::u32string kitte = normalize(u8"\u304D\u3063\u3066");
  INFO("normalize(きって) = " << showCodepoints(kitte));
  REQUIRE(kitte.size() == 3);
  REQUIRE(kitte == std::u32string(U"\u304D\u3063\u3066"));

  const std::u32string kya = normalize(u8"\u304D\u3083");
  INFO("normalize(きゃ) = " << showCodepoints(kya));
  REQUIRE(kya.size() == 2);
  REQUIRE(kya[0] == U'\u304D');
  REQUIRE(kya[1] == U'\u3083');
}

TEST_CASE("ji/di and zu/du are not merged", "[normalize][distinct]") {
  const std::u32string ji = normalize(u8"\u3058");
  const std::u32string di = normalize(u8"\u3062");
  const std::u32string zu = normalize(u8"\u305A");
  const std::u32string du = normalize(u8"\u3065");

  INFO("じ=" << showCodepoints(ji) << " ぢ=" << showCodepoints(di)
             << " ず=" << showCodepoints(zu) << " づ=" << showCodepoints(du));

  REQUIRE(ji == std::u32string(U"\u3058"));
  REQUIRE(di == std::u32string(U"\u3062"));
  REQUIRE(zu == std::u32string(U"\u305A"));
  REQUIRE(du == std::u32string(U"\u3065"));
  REQUIRE(ji != di);
  REQUIRE(zu != du);
  REQUIRE(ji != zu);
  REQUIRE(di != du);
}

TEST_CASE("Non-kana input passes through unchanged", "[normalize][passthrough]") {
  const std::u32string ascii = normalize(u8"abc");
  INFO("normalize(abc) = " << showCodepoints(ascii));
  REQUIRE(ascii == std::u32string(U"abc"));

  const std::u32string kanji = normalize(u8"\u6F22\u5B57");
  INFO("normalize(漢字) = " << showCodepoints(kanji));
  REQUIRE(kanji == std::u32string(U"\u6F22\u5B57"));

  const std::u32string fullwidthA = normalize(u8"\uFF41");
  INFO("normalize(ａ) = " << showCodepoints(fullwidthA));
  REQUIRE(fullwidthA == std::u32string(U"\uFF41"));

  const std::u32string digit = normalize(u8"1");
  INFO("normalize(1) = " << showCodepoints(digit));
  REQUIRE(digit == std::u32string(U"1"));
}

TEST_CASE("Empty input yields an empty codepoint string", "[normalize][empty]") {
  const std::u32string empty = normalize("");
  REQUIRE(empty.empty());
  REQUIRE(empty == std::u32string());
}

TEST_CASE("Half-width and full-width kana mixed in one string fold together", "[normalize][mixed]") {
  // ｶﾞﾝ (half-width) + ダム (full-width katakana)
  const std::u32string gundam = normalize(u8"\uFF76\uFF9E\uFF9D\u30C0\u30E0");
  INFO("normalize(ｶﾞﾝダム) = " << showCodepoints(gundam));
  REQUIRE(gundam.size() == 4);
  REQUIRE(gundam == std::u32string(U"\u304C\u3093\u3060\u3080"));
}

TEST_CASE("Positions are counted in normalised codepoints",
          "[normalize][positions]") {
  const std::u32string gaHa = normalize(u8"\uFF76\uFF9E\u306F");
  INFO("normalize(ｶﾞは) = " << showCodepoints(gaHa));
  REQUIRE(gaHa.size() == 2);
  REQUIRE(gaHa[0] == U'\u304C');
  REQUIRE(gaHa[1] == U'\u306F');

  const std::u32string composed = normalize(u8"\u304B\u3099");
  INFO("normalize(か+U+3099) = " << showCodepoints(composed));
  REQUIRE(composed.size() == 1);
  REQUIRE(composed[0] == U'\u304C');
}

TEST_CASE("toUtf8 re-encodes normalised codepoints", "[normalize][utf8]") {
  const std::string ga = toUtf8(normalize(u8"\uFF76\uFF9E"));
  INFO("toUtf8(normalize(ｶﾞ)) = " << ga);
  REQUIRE(ga == std::string(u8"\u304C"));

  const std::string hashi = toUtf8(normalize(u8"\u30CF\u30B7"));
  INFO("toUtf8(normalize(ハシ)) = " << hashi);
  REQUIRE(hashi == std::string(u8"\u306F\u3057"));

  const std::string ka = toUtf8(normalize(u8"\u304B\u3099"));
  INFO("toUtf8(normalize(か+U+3099)) = " << ka);
  REQUIRE(ka == std::string(u8"\u304C"));

  REQUIRE(toUtf8(normalize(u8"abc")) == std::string(u8"abc"));
  REQUIRE(toUtf8(normalize("")).empty());
}

TEST_CASE("Normalisation version constant is 1", "[normalize][version]") {
  STATIC_REQUIRE(jumanpp::ime::kNormalizationVersion == 1);
  REQUIRE(jumanpp::ime::kNormalizationVersion == 1);
}

TEST_CASE("Lone combining dakuten at start passes through",
          "[normalize][edge]") {
  const std::u32string lone = normalize(u8"\u3099");
  INFO("normalize(U+3099) = " << showCodepoints(lone));
  REQUIRE(lone.size() == 1);
  REQUIRE(lone[0] == U'\u3099');
}

TEST_CASE("u plus combining dakuten composes without ji-like merging",
          "[normalize][edge]") {
  const std::u32string vu = normalize(u8"\u3046\u3099");
  INFO("normalize(う+U+3099) = " << showCodepoints(vu));
  REQUIRE(vu.size() == 1);
  REQUIRE(vu == std::u32string(U"\u3094"));
  REQUIRE(vu != std::u32string(U"\u3058"));
  REQUIRE(vu != std::u32string(U"\u3062"));
  REQUIRE(vu != std::u32string(U"\u305A"));
  REQUIRE(vu != std::u32string(U"\u3065"));
}
