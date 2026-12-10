# Implementation Plan — Phase 1 Unit 1: Normalizer (design §7)

Authority: `/workspace/design.md` §7 (verbatim quotes below), §4 component table ("Normalizer | 入力文字列の正規化"), §6.2/§6.3 consumers.

## Design requirements (verbatim, /workspace/design.md:243-261)

> ## 7. 入力正規化
>
> 内部処理に使用する読み文字列を統一する。
>
> 初期実装では以下の処理を行う。
>
> - Unicode NFC 正規化
> - カタカナからひらがなへの変換
> - 半角カタカナの全角化
> - 結合濁点および半濁点の処理
>
> 辞書の読みと入力文字列に対して同一の正規化関数を適用する。
>
> 長音符、小書き仮名、促音、拗音については区別を保持する。
>
> 「じ」と「ぢ」、「ず」と「づ」などの区別を自動的に消去しない。これらの許容は将来の入力誤り訂正機構に委ねる。
>
> 内部の入力位置は UTF-8 のバイト位置ではなく、正規化後の Unicode コードポイント位置として管理する。

Related: §6.2 "キャッシュには…正規化仕様のバージョンを保持" (normalizer must expose a version constant for cache identity); §8 constraint positions are codepoint positions; §6.3 dictionary readings are normalized with this same function.

## Normalization pipeline (order is load-bearing)

1. **Half-width katakana → full-width** (JIS X 0201 → JIS X 0208 map, explicit table). Includes voiced/semi-voiced pairs: ｶﾞ→カ+゙ (then NFC composes) or directly ガ; ｳﾞ→ヴ; ﾊﾟ→パ. Half-width ideographic punct ｡｢｣､ (U+FF61-64) → 。「」、。
2. **NFC** (canonical decomposition + composition; folds combining dakuten U+3099 / handakuten U+309A onto preceding kana where a precomposed form exists: か+゙→が, ち+゙→ぢ, ひ+゚→ぴ). Implemented via vendored utf8proc (`third_party/utf8proc`, MIT) — NOT hand-rolled.
3. **Katakana → hiragana**: U+30A1..U+30F6 → **−0x60** (ァ..ヶ → ぁ..ゖ; e.g. ア U+30A2 → あ U+3042; verified — the earlier "+0x60" here was a sign error caught by a Python cross-check 2026-12-10). Long vowel mark ー (U+30FC) UNCHANGED. ｰ half-width (U+FF70) → ー (handled in step 1 map).
4. Passthrough unchanged: ASCII, full-width romaji (ａ U+FF41 stays — we do NOT do wide→narrow), kanji, symbols. No NFKC compatibility mappings beyond the explicit half-width katakana table.

NOT done (design forbids or defers): merging じ/ぢ or ず/づ (deferred to §16.2 error correction); collapsing ー/っ/拗音/小書き distinctions; byte-position bookkeeping.

## API (skeleton)

```cpp
// include/jumanpp_ime/normalize.h
#pragma once
#include <string>
#include <string_view>

namespace jumanpp {
namespace ime {

// Normalization spec version. Part of ReadingIndex cache identity (design §6.2).
// Bump when the pipeline above changes observable behavior.
constexpr uint32_t kNormalizationVersion = 1;

// Normalize a UTF-8 string per design §7. Returns normalized codepoints;
// input positions in all downstream components (§8 constraints, §10 decoder)
// are indices into this array.
// Total function: never fails; unknown bytes pass through as-is.
std::u32string normalize(std::string_view utf8);

// UTF-8 re-encoding helper (for trie keys / debug output).
std::string toUtf8(std::u32string_view cps);

}  // namespace ime
}  // namespace jumanpp
```

Implementation home: `src/util/normalize.cpp` (new `src/util/` dir — §20 skeleton has no normalizer slot; §4 defines it as a component. Documented in walkthrough).

## Test matrix (RED: tests/normalize_test.cc, Catch2)

Framework: Catch2 single header, vendored at `third_party/jumanpp/libs/catch.hpp` (same as upstream uses). Each test binary gets its own `TEST_MAIN` TU. Run: `ctest --test-dir build/ime` or direct binary invocation; observe RED output verbatim.

1. **NFC + combining dakuten**: `か` + U+3099 → single codepoint U+304C が (len 1). `ち` + U+3099 → U+3062 **ぢ** (NOT じ — §7 forbids merging).
2. **Katakana → hiragana**: `ハシ` → はし (each U+30CF→U+306F etc.); `ヴ` (U+30F4) → `ゔ` (U+3094).
3. **Half-width katakana**: `ｶﾞ` → が (len 1); `ﾊﾟ` → ぱ; `ｳﾞ` → ゔ; `ｶﾞﾝﾀﾞｰ` → がんだー; half-width punct `｡` → `。`.
4. **Long vowel preserved**: `コーヒー` → こーひー (ー unchanged, len 4). `ｰ` (U+FF70) → ー.
5. **Sokuon/small kana preserved**: っ (U+3063) unchanged in `きって`→きって; small kana ゃゅょ in 拗音 `きゃ` stay distinct codepoints (no merging).
6. **じ≠ぢ, ず≠づ**: normalize("じ")==じ, normalize("ぢ")==ぢ, normalize("ず")==ず, normalize("づ")==づ — all four remain pairwise distinct.
7. **Non-kana passthrough**: `abc` → abc; `漢字` → 漢字; full-width `ａ` (U+FF41) → ａ (unchanged; no wide→narrow); `1` → 1.
8. **Empty**: "" → empty u32string.
9. **Mixed real-world**: `ｶﾞﾝﾀﾞﾑ` → がんだむ. Dictionary-reading style: `ハシ` → はし (jumandic readings are katakana — this is THE production case for §6.2 index keys).
10. **Codepoint positions**: input `ｶﾞは` → result length 2 (が,は) — position bookkeeping is by codepoint, not byte (§7 last paragraph; the half-width pair collapses to one position).
11. **toUtf8 roundtrip**: toUtf8(normalize(x)) re-encodes correctly for each of the above where output is valid (compare against expected UTF-8 literal).
12. **Version constant**: kNormalizationVersion == 1 (guards §6.2 cache identity contract).

Edge cases to also cover in tests: lone combining mark at string start (passes through); う+U+3099 — NFC DOES compose this pair: U+3094 ゔ is canonically equivalent to <U+3046 う, U+3099> (verified against vendored utf8proc v2.9.0), so expect single codepoint ゔ, the same result as half-width ｳﾞ and katakana ヴ (one normalization identity for all three spellings of the vu sound; never merges into じ/ぢ-like forms).

## Build integration (this unit only — jumanpp NOT linked yet)

New `CMakeLists.txt` at project root: C++17, `add_subdirectory(third_party/utf8proc)`, tests built from `tests/` linking utf8proc + catch include path from `third_party/jumanpp/libs`. Minimal — jumanpp integration arrives with Phase 1 Unit 2 (dictionary adapter), keeping this unit's RED fast and independent.

utf8proc build flags: `LIB_SHARED=OFF` static, default flags otherwise (it is CMake-capable). If its CMake misbehaves under cmake 4.x, fall back to compiling `utf8proc.c` + `utf8proc.h` directly into a small static lib target (header+source are self-contained; this is also fine for the §22 license record — MIT).

## Definition of done (unit)

RED observed (test file compiles against skeleton `normalize.h` with `normalize`/`toUtf8` declared; linking fails or all cases fail) → GREEN (all listed cases pass) → REFACTOR by lead → full suite green. No jumanpp dependency introduced.
