# Implementation Notes — Unit 6 RED (RnnScorer step / finish / resolveUnknownId)

Scope: `tests/rnn_step_test.cpp` only (all 12 cases C1–C12 per
IMPLPLAN-6 §6). No production source touched. Honest RED against the
Unit-6 stubs already present in `src/scorer/rnn_scorer.cpp`.

## Observed test output (honest RED)

Command: `cmake --build build/ime --target ime_rnn_step_test` → **BUILD-OK**,
then `./build/ime/ime_rnn_step_test`.

```
test cases: 12 |  1 passed | 11 failed
assertions: 58 | 29 passed | 29 failed
EXIT=29
```

Exactly the §7 expectation: C1 passes trivially (stubs already satisfy the
unloaded contract); C2–C12 fail.

Regression: `ctest --test-dir build/ime` → **5/6 pass**, only
`ime_rnn_step_test` fails by design (no WILL_FAIL hacks).

## Per-case failure mode (stub behavior)

- **C1** PASS — unloaded contract: empty hidden/0 state, score 0, finish 0,
  resolveUnknownId −1.
- **C2** REQUIRE `bos.hidden.size() == 96` → `0 == 96`.
- **C3** `r.score` `0.0f == Approx(-5.1157427)`; REQUIRE hidden size `0 == 96`.
- **C4** five `r.score` pins `0.0f == Approx(...)` (−5.1157427, 0.86072397,
  −15.420717, −0.39882088, −5.0748315); `finish` `0.0f == Approx(-3.7481403)`;
  `state.lastId` `0 == 581`.
- **C5** `r1.score` / `r2.score` `0.0f == Approx(-5.1157427)` (hidden-equality
  and s0-unchanged checks pass vacuously on the empty stub state).
- **C6** `shortCps.score` `0.0f == Approx(-5.1157427)`; `longCps.state.lastId`
  `0 == 4104` (the exact score-equality and second-lastId check pass on the
  stub).
- **C7** `r.score` `0.0f == Approx(-29.844357)`; REQUIRE hidden size `0 == 96`.
- **C8** `nceConstant() == -7.5f` passes (load honored the cfg);
  `r.score` `0.0f == -3.25f`; REQUIRE hidden size `0 == 96`.
- **C9** all four surfaces `resolveUnknownId(...)` `-1 == 11` (4 failures).
- **C10** all four `first == expected` `-1 == 11` (repeat-call equality passes;
  stub is deterministic).
- **C11** REQUIRE `first.hidden.size() == 96` → `0 == 96`.
- **C12** `f1` `0.0f == Approx(-3.7481403)`; `state.lastId` `0 == 581`
  (f2==f1 and non-destructiveness pass on the empty state).

## Encoding of §5 pins

- BOS hidden[0..2] `0.191751 / 0.151541 / 0.295400` →
  `Approx(...).epsilon(1e-4)`.
- Chain scores and EOS `-3.7481403` → `Approx(...).epsilon(1e-4)`.
- Unk step `-29.844357` and post-unk finish `-2.6697848` →
  `Approx(...).epsilon(1e-4)`.
- C8 override step `-3.25f`, and `nceConstant() == -7.5f` → **exact `==`**
  (exact-f32 pins, per §5).
- C6 known-id score equality between the cps=2 and cps=9 calls → **exact `==`**
  (identical ops on the known path), matching §6.
- Non-destructiveness / reproducibility (C5, C11, C12) and determinism
  (C12 `f2 == f1`) → exact `std::vector<float> ==` / `float ==`.
- `lastId` values (`0`, `4104`, `11`, `581`) and `hidden.size()==96` → exact
  integer checks.
- C9 asserts literal `11` (§6); C10 asserts against the `unkId()` getter per
  §6 wording.

## Fixture construction

- Lazy static singleton (`shared()`), matching the Unit-5 precedent.
- One `jumanpp::core::JumanppEnv` with `env.loadModel(JUMANPP_IME_TEST_MODEL)`.
- Default-cfg scorer via `RnnScorer::load(&env, &scorer)`.
- Override scorer via `RnnScorer::load(&env, &overrideScorer, {-7.5f, -1.25f,
  -0.5f})`.
- No `MorphemeDictionary` / `buildVocabMap` — ids pinned directly from the
  probe5 chain `{4104,2},{5,1},{59415,2},{4,1},{581,2}`.
- Per-case preconditions `REQUIRE(fx.loadOk)` / `REQUIRE(fx.overrideOk)`.
- C1 uses a local default-constructed `RnnScorer` and never touches the
  fixture.
- Unknown surfaces are held as a `jumanpp::StringPiece[]` initialized from
  string literals (StringPiece has no `const char*` constructor; the literal
  array constructor is the correct route). "𠮷" is passed as raw UTF-8 bytes.

## Judgment calls

- **C6 strengthening.** §6 C6 literally specifies only the exact equality
  `step(...,{4104,2}).score == step(...,{4104,9}).score`. Under the
  zero-returning stubs that equality passes vacuously, which would contradict
  §7's expected "11 failed". To keep C6 a genuine test of the known-id path and
  preserve an honest RED, I additionally check the first call against the §5
  first-step pin (`Approx(-5.1157427)`) and `longCps.state.lastId == 4104`.
  This only adds checks; no §5 value was altered and no test was weakened.
- **C5/C11/C12 partial vacuous passes.** Some exact vector-equality /
  determinism checks pass on the stub's empty state; the cases still fail via
  the size/pin checks. They remain meaningful once the implementation exists.
