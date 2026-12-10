# GREEN delegation spec — Phase 1 Unit 1: Normalizer implementation

You are implementing the GREEN step for Phase 1 Unit 1 (input normalizer).
Authoritative plan: `docs/phase1/IMPLPLAN-1-normalizer.md` (read it FIRST; two
corrections below supersede anything stale in it). Test file (DO NOT EDIT):
`tests/normalize_test.cpp` — 14 Catch2 cases, currently 12 fail / 2 pass against
the stub. Your job: make all 14 pass with minimum code, no speculative features.

## GREEN rules (binding)

1. Edit application code ONLY: `src/util/normalize.cpp` (and private helpers in
   it). Do NOT edit tests, the public header `include/jumanpp_ime/normalize.h`
   (signatures already final), or CMakeLists.
2. Minimum implementation. No features beyond the pipeline below.
3. You MUST build and run the test, and iterate until all 14 cases pass.
4. If you struggle after honest attempts, STOP and report — do not thrash.
5. If you believe a test is wrong, STOP and report — do not edit the test.

## Corrected pipeline (verified against Python unicodedata; supersedes IMPLPLAN)

Order is load-bearing: (1) half-width map → (2) NFC → (3) katakana→hiragana.

1. **Half-width katakana → full-width**, exact table below (63 entries,
   FF61..FF9F; everything else unchanged). Generated from NFKC data with
   FF9E/FF9F overridden to the COMBINING marks U+3099/U+309A (NFKC's 309B/309C
   are non-combining and would break composition). Apply per codepoint.
2. **NFC** via vendored utf8proc, in-place on the codepoint buffer:
   `utf8proc_normalize_utf32(buf, len, UTF8PROC_STABLE | UTF8PROC_COMPOSE)`
   (signature at third_party/utf8proc/utf8proc.h:567; returns new length, or
   negative on error). Include "utf8proc.h" — the target utf8proc_static
   already exposes the include dir (CMake unchanged).
3. **Katakana → hiragana: U+30A1..U+30F6 → MINUS 0x60** (ア U+30A2 → あ
   U+3042; NOT +0x60 — the IMPLPLAN text saying "+0x60" is a sign error,
   cross-checked and disproven with Python). ー U+30FC unchanged (out of range).

## Half-width table (copy verbatim)

Index by `cp - 0xFF61` into this array (0xFF61..0xFF9F):

```cpp
static const char32_t kHalfwidthToFullwidth[] = {
    0x3002, 0x300C, 0x300D, 0x3001, 0x30FB, 0x30F2, 0x30A1, 0x30A3, 0x30A5,
    0x30A7, 0x30A9, 0x30E3, 0x30E5, 0x30E7, 0x30C3, 0x30FC, 0x30A2, 0x30A4,
    0x30A6, 0x30A8, 0x30AA, 0x30AB, 0x30AD, 0x30AF, 0x30B1, 0x30B3, 0x30B5,
    0x30B7, 0x30B9, 0x30BB, 0x30BD, 0x30BF, 0x30C1, 0x30C4, 0x30C6, 0x30C8,
    0x30CA, 0x30CB, 0x30CC, 0x30CD, 0x30CE, 0x30CF, 0x30D2, 0x30D5, 0x30D8,
    0x30DB, 0x30DE, 0x30DF, 0x30E0, 0x30E1, 0x30E2, 0x30E4, 0x30E6, 0x30E8,
    0x30E9, 0x30EA, 0x30EB, 0x30EC, 0x30ED, 0x30EF, 0x30F3, 0x3099, 0x309A,
};
// size 63 (0x3F). Apply only when 0xFF61 <= cp <= 0xFF9F.
```

## Total-function contract (from the public header; implement it)

- UTF-8 decode: on a well-formed sequence emit the codepoint. On ANY invalid
  byte, emit that byte's value (0x00..0xFF) as a single "codepoint" and resume
  at the next byte (pinned decision: byte-as-codepoint passthrough preserves
  information; no crash, no rejection).
- If `utf8proc_normalize_utf32` returns an error (negative), skip only the NFC
  stage and continue with steps 1 and 3 applied (pipeline degrades, never fails).
- `toUtf8`: standard 1–4 byte UTF-8 encoder, encodes the given values as-is
  (no validation) so it inverts the passthrough decode.

## Build & verify (exact commands; from /workspace/jumanpp-ime)

```sh
export PATH="$HOME/.local/bin:$PATH"
cmake --build build/ime
./build/ime/ime_normalize_test        # expect: 14 passed | 0 failed
ctest --test-dir build/ime            # expect: 100% tests passed
```

Do not use `cmake ... | tail` (masks exit code); check `$?` after each command.

## Report

Write `docs/phase1/Implementation_Notes.Normalizer_GREEN.md`: implementation
decisions taken, any deviation from this spec (with reason), and the FINAL
test output tail (the passing summary lines). Then reply in-chat with a short
summary: pass counts, deviations (if any), files touched.
