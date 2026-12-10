# Implementation Notes — Normalizer GREEN

Task: GREEN step for Phase 1 Unit 1 (input normalizer), per
`docs/phase1/SPEC-GREEN-normalizer.md`.

## Files touched

- `src/util/normalize.cpp` — replaced stub bodies with the real pipeline.
  No other file was edited.

## What was implemented

`normalize()` runs four stages in the spec's load-bearing order:

1. **UTF-8 decode** (file-local `decodeUtf8`). Well-formed sequences yield the
   codepoint; any invalid byte emits that byte's value (0x00..0xFF) as one
   codepoint and decoding resumes at the next byte. Overlong forms, surrogates
   (U+D800..U+DFFF) and values above U+10FFFF are treated as invalid.
2. **Half-width katakana widening** (`applyHalfwidthMap`). The 63-entry table
   from the spec is copied verbatim (indexed by `cp - 0xFF61`), including the
   FF9E→U+3099 / FF9F→U+309A combining-mark override. A `static_assert` pins
   the table size to 63.
3. **NFC** (`applyNfc`). Codepoints are copied into a
   `std::vector<utf8proc_int32_t>` and normalised in place with
   `utf8proc_normalize_utf32(buffer, length, UTF8PROC_STABLE | UTF8PROC_COMPOSE)`.
   The buffer is the vector's storage, so the returned length indexes the same
   memory. Negative return → NFC stage is skipped and the pre-NFC codepoints
   continue to stage 4.
4. **Katakana → hiragana** (`applyKanaFold`). U+30A1..U+30F6 minus 0x60;
   U+30FC and everything else unchanged.

`toUtf8()` is a 1–4 byte encoder that writes the given values as-is without
validation, inverting the byte-as-codepoint passthrough.

## Decisions taken (where the spec left room)

- `normalize()` returns early from the NFC stage on empty input rather than
  calling `utf8proc_normalize_utf32` with a null buffer pointer.
- The decode rejects overlong encodings, surrogates and out-of-range values,
  matching "well-formed sequence" in the total-function contract.
- The half-width table is `constexpr` in an anonymous namespace; the values are
  byte-for-byte the spec table.

## Deviations from the spec

None.

## Final verification

```
$ cmake --build build/ime -j 2
[1/2] Building CXX object CMakeFiles/ime_normalize_test.dir/src/util/normalize.cpp.o
[2/2] Linking CXX executable ime_normalize_test
BUILD_EXIT=0

$ ./build/ime/ime_normalize_test
===============================================================================
All tests passed (63 assertions in 14 test cases)
TEST_EXIT=0

$ ctest --test-dir build/ime
1/1 Test #1: ime_normalize_test ...............   Passed    0.00 sec

100% tests passed out of 1
CTEST_EXIT=0
```
