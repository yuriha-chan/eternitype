# Implementation Notes — Unit 10 GREEN (production adapters)

Task: TDD GREEN phase for IMPLPLAN-10. Replace the honest stubs in
`src/decoder/adapters.cpp` with the §4 algorithm; make the final RED suite
(`tests/adapters_test.cpp`, C1–C12) pass 12/12.

## Result

Final command (gated on BUILD-OK; a failed ninja build leaves a stale binary):

```
cmake --build build/ime --target ime_adapters_test && echo BUILD-OK && ./build/ime/ime_adapters_test
```

Observed output:

```
[1/2] Building CXX object CMakeFiles/ime_adapters_test.dir/src/decoder/adapters.cpp.o
[2/2] Linking CXX executable ime_adapters_test
BUILD-OK
Loaded RNN model header: nce_bias=5.62844 scale=0.0176
===============================================================================
All tests passed (349 assertions in 12 test cases)

EXIT=0
```

(The only compiler diagnostic was an unrelated, pre-existing
`-Wdeprecated-declarations` warning from `third_party/jumanpp/src/util/assert.h`;
no warnings or errors from the edited file.)

Per-case table (Catch2 JUnit reporter, `status="run"` with no `<failure>`):

| # | Case | Time (s) | Status |
|---|------|----------|--------|
| C1 | live fixture integrity | 5.393 | PASS |
| C2 | initialState delegates to the scorer | 0.000 | PASS |
| C3 | step delegates for a known-hit record | 0.000 | PASS |
| C4 | step delegates for a known-miss (unk) record | 0.000 | PASS |
| C5 | step delegates from a mid-chain state | 0.000 | PASS |
| C6 | finish delegates to the scorer | 0.000 | PASS |
| C7 | surface views match the dictionary bytes | 0.000 | PASS |
| C8 | empty input converts to one empty candidate | 0.000 | PASS |
| C9 | live smoke over きょうはいしゃにいく | 0.089 | PASS |
| C10 | live smoke over はし | 0.004 | PASS |
| C11 | live smoke over ほんをよんだ | 0.014 | PASS |
| C12 | no-match input yields no candidates | 0.000 | PASS |

12 / 12 cases pass, 349 assertions, exit 0. RED baseline was 12 cases | 3
passed | 9 failed (exit 9); the expected transition is observed.

## What was implemented (faithful to §4)

- `ProductionScorer::ProductionScorer(rnn, dic)` — stores both addresses
  (unchanged from the stub).
- `initialState()` — `return rnn_->initialState();`
- `finish(from)` — `return rnn_->finish(from);`
- `step(from, morpheme)`:
  1. `const Morpheme& m = dic_->at(morpheme);`
  2. builds `RnnStepInput in` with `in.rnnId = m.rnnId;` and
     `in.numCodepoints = static_cast<uint32_t>(normalize(readingView(...)).size());`
     where the reading is read via `dic_->reading(morpheme)` and converted to
     `std::string_view` with `(sp.data(), sp.size())` (§2.4).
  3. `return rnn_->step(from, in);`
- `DictionarySurfaces::surface(id)` — `sp = dic_->surface(id);` then
  `return std::string_view(sp.data(), sp.size());`

No caching, no logging, no bounds checks beyond `at()`, no score pins.

## Judgment calls beyond the literal §4 text

1. **Top-of-file comment retained.** The lead skeleton's header comment
   ("HONEST STUBS … deliberately inert") is now factually stale after GREEN.
   The standing rule "Preserve Comments — do not remove any existing comment"
   was honored, so it was left verbatim rather than rewritten/deleted. No new
   comments were added.
2. **Added `#include <cstdint>`** for the explicit `uint32_t` static cast in
   `step()`. It is a standard-library include only; no behavioral effect.
3. **Reading stored in a named `const StringPiece` local** before building
   the `std::string_view`, matching §4's `readingView` wording (sp.data(),
   sp.size()). `StringPiece` resolves via `jumanpp_ime/morphemes.h`.
4. **`MorphemeId` (uint32_t) passed directly** to `dic_->at(size_t)` /
   `dic_->reading(size_t)` — standard integral widening, consistent with
   §4's `dic_->at(morpheme)`.
5. `RnnStepInput in;` is default-initialized (its own default member
   initializers) and then both fields are assigned exactly as §4 lists; no
   extra fields exist.

No other choices were needed; the implementation is a direct transcription of
§4.

## Deviations from §4

None in behavior. The only additions are the standard-library include noted
above (`src/decoder/adapters.cpp`).

## Files changed

- `src/decoder/adapters.cpp` — replaced the honest stubs with the §4
  delegation algorithm (only file edited in `src/`).
- `docs/phase3/Implementation_Notes.Adapters_GREEN.md` — this report.

Not touched: `tests/**`, `include/**`, `CMakeLists.txt`, or any other source
file.