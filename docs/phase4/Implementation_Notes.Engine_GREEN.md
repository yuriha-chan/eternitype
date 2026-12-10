# Implementation Notes — Unit 13 GREEN (ConversionEngine, §13/design §13)

Delegation: `docs/phase4/SPEC-GREEN-13-conversion-engine.md`.
Binding implementation: `docs/phase4/IMPLPLAN-13-conversion-engine.md` §4
(probe algorithm, `docs/phase4/probes/probe_engine.cpp`).
Files written: `src/engine/engine.cc` (implementation) and this report.
No other file touched.

## 1. What was implemented

`src/engine/engine.cc` only; signatures unchanged from the FINAL header.

### 1.1 `ConversionEngine::load` (IMPLPLAN-13 §4.1) — transcribed verbatim

- Kept the two skeleton contract checks: `result == nullptr` ->
  `InvalidParameter("result must not be null")`; empty `model_path` ->
  `InvalidParameter("model_path must not be empty")`.
- In-place construction through the engine's own `unique_ptr`s in the plan's
  exact order, every step gated by `JPP_RETURN_IF_ERROR`:
  `env_->loadModel(StringPiece{path.data(), path.size()})` ->
  `MorphemeDictionary::load(env_.get(), dic_.get())` ->
  `RnnScorer::load(env_.get(), rnn_.get())` (no custom `RnnLoadConfig`) ->
  `rnn_->buildVocabMap(dic_.get(), nullptr)` ->
  `computeReadingIndexIdentity(*env_, config.model_path, &identity)` ->
  `loadOrBuildReadingIndex(config.cache_path, identity, *dic_, index_.get())`.
- `unknownPenalty_ = config.unknown_penalty`, then `loaded_ = true` last
  (commit flag; a failed load leaves the object inert).

### 1.2 `ConversionEngine::convert` (IMPLPLAN-13 §4.2) — probe verbatim

Defensive `{}` for `!loaded_`, `beam_width == 0`, `nbest == 0`; then
`normalize(reading)` and stack-local `UnknownMorphemeGenerator`
(`baseId = dic_->size()`), `ExactReadingWithFallbackConstraint`,
`ProductionScorer{*rnn_, *dic_, &gen, unknownPenalty_}`,
`DictionarySurfaces{*dic_, &gen}`, `BeamDecoder{scorer, surfaces}`, and
`decoder.decode(constraint, options)` returned directly.

### 1.3 `surfaceOf` / `readingOf` / `dictionarySize` / `unknownPenalty`
(IMPLPLAN-13 §4.3) — transcribed verbatim

Dictionary ids: `std::string(sp.data(), sp.size())` /
`normalize(std::string_view(sp.data(), sp.size()))`. Synthetic ids: 1-cp
fragment of `normalize(rawReading)` at `id - dic_->size()`; `p >= norm.size()`
returns `""`/`{}`. `dictionarySize()` = `loaded_ ? dic_->size() : 0`;
`unknownPenalty()` = `unknownPenalty_` echo.

### 1.4 Includes / boilerplate

- `engine.cc` keeps the existing `"core/env.h"` (unique_ptr destructor
  instantiation + `loadModel`) and adds `"jumanpp_ime/adapters.h"`,
  `"jumanpp_ime/constraint.h"`, `"jumanpp_ime/normalize.h"`,
  `"jumanpp_ime/reading_index_cache.h"`, `"jumanpp_ime/unknown.h"`.
  `engine.h` already supplies decoder/morphemes/rnn_scorer/reading_index.
- `~ConversionEngine() = default` stays where the skeleton had it.

### 1.5 Deviations from §4

1. **Stale stub comments removed.** The skeleton file header sentences
   ("HONEST STUBS at skeleton stage ... not implemented until Unit 13
   GREEN") and the per-function `// HONEST STUB...` comments are gone: after
   this change they would state the opposite of the code. All other existing
   comments were preserved (binding-plan line, `core/env.h` rationale,
   `RnnLoadConfig defaults == jumandic.conf.in`). No code/behavior deviation.
2. **`ExactReadingWithFallbackConstraint` receives `norm` by value** — its
   constructor takes `std::u32string`, so `{*index_, norm, gen}` copies
   `norm`; this is the probe's exact form and §4.2's verbatim text. The
   generator and the constraint each own a copy; both use the same normalized
   codepoints.
3. No comment was added to the new code, per the no-comments rule; the only
   new comments are the preserved plan/`RnnLoadConfig` ones.

There is **no algorithmic deviation** from §4.1–§4.3.

## 2. Observed outputs (verbatim)

### 2.1 Build gate + suite

Command:

```
export PATH="$HOME/.local/bin:$PATH" && cmake --build build/ime -j2 && echo BUILD-OK && ./build/ime/ime_engine_test; echo exit=$?
```

Output tail (the only build warning is the pre-existing third-party
`util/assert.h` `std::uncaught_exception` deprecation, unrelated to this
change):

```
[1/2] Building CXX object CMakeFiles/ime_engine_test.dir/src/engine/engine.cc.o
...
[2/2] Linking CXX executable ime_engine_test
BUILD-OK
16:03:19.234 T src/core/analysis/rnn_scorer_gbeam.cc:440 Loaded RNN model header: nce_bias=5.62844 scale=0.0176
16:03:24.912 T src/core/analysis/rnn_scorer_gbeam.cc:440 Loaded RNN model header: nce_bias=5.62844 scale=0.0176
16:03:31.022 T src/core/analysis/rnn_scorer_gbeam.cc:440 Loaded RNN model header: nce_bias=5.62844 scale=0.0176
===============================================================================
All tests passed (663 assertions in 17 test cases)

exit=0
```

Three RNN-model load headers = fixture engine + E-C4's engines A and B,
exactly as expected. No OOM, no E-C4 convert-equality failure (A and B
produced identical candidate vectors).

### 2.2 Wall time (standalone run)

```
exit=0 wall_ms=16658
===============================================================================
All tests passed (663 assertions in 17 test cases)
```

≈16.7 s wall, inside the plan's ≈15–25 s budget.

### 2.3 Full regression

Command:

```
export PATH="$HOME/.local/bin:$PATH" && ctest --test-dir build/ime
```

Tail (verbatim):

```
 2/12 Test  #2: ime_morphemes_test ...............   Passed   15.64 sec
      Start  3: ime_reading_index_test
 3/12 Test  #3: ime_reading_index_test ...........   Passed    6.10 sec
      Start  4: ime_cache_test
 4/12 Test  #4: ime_cache_test ...................   Passed   28.10 sec
      Start  5: ime_rnn_test
 5/12 Test  #5: ime_rnn_test .....................   Passed    1.77 sec
      Start  6: ime_rnn_step_test
 6/12 Test  #6: ime_rnn_step_test ................   Passed    0.11 sec
      Start  7: ime_score_compat_test
 7/12 Test  #7: ime_score_compat_test ............   Passed    5.69 sec
      Start  8: ime_constraint_test
 8/12 Test  #8: ime_constraint_test ..............   Passed    5.44 sec
      Start  9: ime_decoder_test
 9/12 Test  #9: ime_decoder_test .................   Passed    0.01 sec
      Start 10: ime_adapters_test
10/12 Test #10: ime_adapters_test ................   Passed    6.55 sec
      Start 11: ime_unknown_test
11/12 Test #11: ime_unknown_test .................   Passed    6.63 sec
      Start 12: ime_engine_test
12/12 Test #12: ime_engine_test ..................   Passed   14.53 sec

100% tests passed out of 12

Total Test time (real) =  90.59 sec
ctest_exit=0
```

**12/12 targets, not 13/13.** The configure registers 12 ctest targets
total; this is the same bookkeeping discrepancy already recorded in
`Implementation_Notes.Engine_RED.md` §2 (plan says 13, disk has 12, engine
target is #12). All 12 pass, including `ime_engine_test` (14.53 s). No
CMakeLists change was made (out of scope); reported for the Lead.

## 3. Judgment calls and open questions for the Lead audit

1. **ctest target count 12 vs 13** — as above. All targets green, so this is
   a documentation/count mismatch, not a regression. STOP rule not triggered
   (nothing failed; no weakening, no workaround).
2. **Comment removal (deviation 1.5.1)** — the stub-state comments were
   false after GREEN. If the Lead wants the skeleton rationale kept in the
   file, it should be restored in the REFACTOR step; the behavior does not
   depend on it.
3. **`norm` copies** — two copies per `convert` (generator + constraint) as
   in the probe; no aliasing/lifetime risks. Not optimized, per "do not
   invent".
4. **E-C4 memory** — two full engines plus the fixture engine were alive at
   different points (fixture is lazy; E-C4 loads A then B in one case). The
   run completed without OOM. No measurement beyond the successful run was
   added (out of scope).
5. **User-visible behavior confirmed live** (§5 ground truth): E-C1
   `dictionarySize() == 1778692` / penalty echo; E-C12 no-match one synthetic
   candidate with `local_score == -9.0f`; E-C13 empty input one empty
   candidate; E-C10/E-C6 dictionary-only candidates present; E-C16 invalid
   UTF-8 total function — all passed in the suite, so no contradiction with
   §5 was observed.
6. **No new contracts or open questions from the code.** The header was
   complete; no other file needed changing.
