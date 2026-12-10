# Implementation Notes — Unit 12 RED (batched step seam + widen stop-rule)

Scope executed: tests only, per `docs/phase4/SPEC-RED-12-batched-step.md` and
`IMPLPLAN-12 §6`. No production file, header, or build script was touched.

Files changed:
- `tests/rnn_step_test.cpp` — appended B-C1..B-C8 (+ local equivalence helper).
- `tests/decoder_test.cpp` — appended D-C17..D-C20, added `BatchFakeScorer`,
  added `expandCalls` to the existing `FakeConstraint`, added the
  `BatchRequest` using-declaration.
- `tests/adapters_test.cpp` — appended A-C13/A-C14, added
  `PerStepOnlyScorer`, added `<jumanpp_ime/unknown.h>` include.

## 1. What was implemented

### tests/rnn_step_test.cpp (live-gated, existing shared fixture)
- Shared oracle `checkBitwiseEqual(expected, actual)`: `score`,
  `local_score`, `state.lastId` compared with `==`; `state.hidden` size
  `REQUIRE`d equal then compared with `std::vector<float>::operator==`
  (element-wise exact over all 96 floats). No `Approx` anywhere in the new
  cases.
- Helpers `chainStates(scorer, n)` (n linked live states: entry i = state
  after i chain steps) and `statePointers(store)` (stable pointer vector).
- B-C1: 7 known `RnnStepInput`s (`kChain` ids, two repeats) from 7 linked
  states; one batch vs per-item `step()` bitwise.
- B-C2: 6 items mixing known ids with `rnnId == unkId` (11) including
  different `numCodepoints`; bitwise, plus explicit checks on unk items that
  the state still advances (96 hidden floats, `lastId == 11`).
- B-C3: one BOS state × 8 morphemes (`stateIdx` all 0) vs per-item
  `step(bos, ...)` bitwise.
- B-C4: 10 items as one batch vs a 7+3 split (same `states` vector, batch
  slices; item `stateIdx` unchanged) — split halves compared element-wise
  against the single batch.
- B-C5: two assertions: N=1 batch equals `step()` (`REQUIRE(size == 1)`,
  then bitwise), and empty items -> `{}`.
- B-C6: out-of-range `stateIdx` (1 with one state) -> `{}`; empty states
  with non-empty items -> `{}`.
- B-C7: fresh `RnnScorer` (never loaded) -> `{}` with a valid empty state.
- B-C8: 8 linked states × 300 items (round-robin stateIdx, `kChain` ids
  cycling) — the realistic position-size class; bitwise over all 300.

### tests/decoder_test.cpp (fake universes; C1–C16 untouched)
- `FakeConstraint` gained `mutable size_t expandCalls = 0;` incremented at
  the top of `expand()`. Existing cases never read it, so their behavior is
  unchanged.
- `BatchFakeScorer` (new, same anonymous namespace as the existing fakes —
  that is where the FakeScorer family lives; there is no
  `decoder_test_support.hpp`): same `pairScore` / `stepScore` / `finishScore`
  / `localScore` tables as `FakeScorer`, a shared `scored()` body, `step()`
  increments `mutable stepCalls`, an explicit `stepBatch()` override that
  increments `mutable batchCalls` and serves the same tables from
  `states[request.stateIdx]`. It is a separate struct rather than a
  derivation because the existing `FakeScorer` is `final`; deriving would
  have meant editing the existing declaration.
- D-C17: C2-style single chain (m1/m2/m3, default weights), `nbest = 1`;
  `REQUIRE(batchCalls > 0)`, `REQUIRE(stepCalls == 0)`, then the C2
  hand-computed candidate (morphemes, surface, score in the §2.3 op order,
  `rnn_score`, `linear_score == 0`, `local_score == 0`).
- D-C18: the plain `FakeScorer` (no `stepBatch` override) decodes the same
  C2-compatible universe through the `DecoderScorer::stepBatch` default and
  must produce the identical hand-computed candidate. Pins the default
  against an accidental pure-virtual and becomes the default-path regression
  after GREEN.
- D-C19: length-2 universe with two morpheme paths (`mA`, `mB`) sharing one
  surface "S" then a single `mEnd` "E"; `beam_width=1`, `nbest=2`, cap 8.
  Verified shape at skeleton: `result.size() == 1`, surface "SE" (dedupe
  keeps the best path). Policy pin: `expandCalls == inputLength() * 2`
  (two runs: width 1 then 2; the old policy runs widths 1,2,4,8).
- D-C20: length-2 universe with distinct surfaces A/B at position 0 and one
  `mEnd` "E"; `beam_width=1`, `nbest=2`, cap 8. Width 1 gives one unique
  surface, the first widen reaches 2. Pin: `result.size() == 2`, ranked
  "BE" (1.5 + 0.2 − 0.4) then "AE" (0.5 + 0.2 − 0.4) with hand-computed
  totals, and `expandCalls == inputLength() * 2` (identical to today).

### tests/adapters_test.cpp (live-gated)
- `PerStepOnlyScorer` (anonymous namespace): forwards `initialState`/`step`/
  `finish` to a wrapped `DecoderScorer` and deliberately declares no
  `stepBatch`, forcing the base default.
- A-C13: `input = normalize("きょう")` (asserted 3 cp); live dictionary
  transitions from `ExactReadingConstraint::expand(initial())` (84
  transitions on the shipped model) plus synthetic ids from an
  `UnknownMorphemeGenerator` over the same input (`baseId == dict.size()`,
  penalty 2.5). Two from-states (BOS and a live step off BOS) with repeated
  and distinct `stateIdx`; one `stepBatch` vs per-item `step()` for every
  field, plus `local_score == -unknownPenalty` for synthetic ids and `0.0f`
  otherwise.
- A-C14: `decode()` with `ProductionScorer` vs `decode()` with
  `PerStepOnlyScorer(production)` on きょうはいしゃにいく and はし, default
  `ConversionOptions`; candidates compared on surface, morphemes, score,
  rnn/linear/local. Vacuous at skeleton (decoder still per-pair), the
  end-to-end pin after GREEN.

## 2. Observed RED vs SPEC §3 prediction

Build gate: `cmake --build build/ime -j 2` -> BUILD-OK (only deprecation
warnings from third-party `assert.h`). All runs were made after that gate.

`ime_rnn_step_test` — EXIT=6 (Catch2 v2 exits with the failed-assertion
count):
```
test cases: 20 | 14 passed | 6 failed
assertions: 84 | 78 passed | 6 failed
B-C1 0 == 7    B-C2 0 == 6    B-C3 0 == 8    B-C4 0 == 10
B-C5 0 == 1    B-C8 0 == 300 (0x12c)
```
Prediction: B-C1..B-C4, B-C8 fail; B-C5 first assertion fails; B-C6/B-C7
pass vacuously. **Match.** B-C6/B-C7 pass through the `{}` stub, and B-C5's
second assertion (`empty items -> {}`) passes vacuously; the case aborts at
B-C5's first `REQUIRE`, as predicted. Each failing case aborts at the batch
size guard (`0 == N`), so the element-wise oracle itself is unexercised at
skeleton — after GREEN these become the load-bearing comparisons.

`ime_decoder_test` — EXIT=2:
```
test cases: 20 | 18 passed | 2 failed
assertions: 225 | 223 passed | 2 failed
D-C17  REQUIRE(scorer.batchCalls > 0)  -> 0 > 0
D-C19  CHECK(constraint.expandCalls == constraint.inputLength() * 2) -> 8 == 4
```
Prediction: D-C17 (step called, batch not) + D-C19 (x4 runs) fail; D-C18,
D-C20 pass; C1–C16 stay green. **Match.** D-C19's `8 == 4` is exactly the old
four-width policy (widths 1,2,4,8 × 2 positions); its non-count assertions
(`size == 1`, surface "SE") passed, confirming the universe really has no
unique growth. D-C17 aborts at its first `REQUIRE`, so `stepCalls` is
inferred, not printed: the old per-pair loop would make 3 step calls
(3 pairs × width 64, `nbest=1` -> one run); after GREEN the same universe
makes exactly one batch call.

`ime_adapters_test` — EXIT=1:
```
test cases: 14 | 13 passed | 1 failed
assertions: 482 | 481 passed | 1 failed
A-C13 0 == 87   (84 live dictionary transitions + 3 explicit requests)
```
Prediction: A-C13 fails on the stub `{}`, A-C14 passes vacuously, A-C1..A-C12
+ unknown cases stay green. **Match.**

`ctest` (all 11 targets): 8 passed, 3 failed — the failures are exactly
`ime_rnn_step_test`, `ime_decoder_test`, `ime_adapters_test` (the three
edited suites); normalize/morphemes/reading_index/cache/rnn/score_compat/
constraint/unknown stayed green. No deviation from the SPEC §3 prediction.

## 3. Judgment calls and open questions

- **Fake family extension.** The FakeScorer family is defined inline in
  `tests/decoder_test.cpp` (no `decoder_test_support.hpp`), so
  `BatchFakeScorer` was added there. It duplicates the table members instead
  of deriving from `FakeScorer` because `FakeScorer` is declared `final`;
  duplicating keeps every existing declaration untouched. The scoring body is
  factored into `scored()` inside the new struct only.
- **D-C17 options.** Used `nbest = 1` so one run suffices and the case stays
  about the path (batch vs per-pair) rather than about widening. The assertion
  is `batchCalls > 0` (not `== 1`) so it does not over-constrain the number of
  widen reruns. The hand-computed candidate values are the C2 values, which
  are unaffected by `nbest`.
- **Expand counting** in D-C19/D-C20 counts `expand()` only (`accepting()` is
  not counted). "positions" is `constraint.inputLength()`; the old and new
  policies both call `expand` once per non-empty beam position per run.
- **D-C19 universe size.** Chose length 2 (not 1) so the count is
  distinguishable from a degenerate single-position case and so a stray extra
  run is visible as 12 or 16 rather than 4 vs 2.
- **B-C8 state construction.** 300 items read from 8 linked states
  (round-robin) rather than 300 distinct chained states: same position-size
  class, exercises shared-state batches, and caps the live `step()` oracle
  cost. The oracle still calls `step()` for all 300 items after GREEN.
- **B-C2 unk assertions.** Beyond bitwise equality, the case explicitly
  checks that unk items still advance state (96 floats, `lastId == 11`);
  this is rationalized by §2 (state advances through the batched transition)
  and does not pin a score.
- **A-C13 request shape.** The synthetic ids are appended explicitly
  (`{0, gen.baseId()}`, `{1, gen.baseId()}`) rather than relying on fallback
  constraints, because the production adapter's synthetic branch is keyed on
  `id >= dic.size()` and does not need a composite constraint. The
  dictionary transitions come from the live `ExactReadingConstraint`, so the
  batch exercises real pair shapes (multi-cp readings). Request count is
  model-dependent (87 today) but the case never pins that literal.
- **A-C14 wrapper lifetime.** `PerStepOnlyScorer` holds a pointer to the
  `ProductionScorer`; both outlive the decoders (all locals in the case).
  `DictionarySurfaces` is shared by both decoders so surface materialization
  is identical by construction.
- No hardcoded float pins were added for live paths; the only literals are
  fake-universe arithmetic in the C1–C16 house style.

## 4. STOP-rule escalations

None. Every planned expectation was reachable through the public API; no
production file needed changing and no test expectation was adjusted to make
an observation convenient.
