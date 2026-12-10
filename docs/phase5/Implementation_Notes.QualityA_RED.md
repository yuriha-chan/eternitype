# Implementation Notes — Unit 16 Stage A RED (no-EOS conversion ranking)

Delegate: Senior Programmer. Scope: `tests/decoder_test.cpp` +
`tests/exhaustive_decoder.hpp` only. Implementation (`src/decoder/beam_decoder.cpp`)
left unmodified — `candidate.score = hyp.total + alpha * scorer.finish(...)`
still present at `:182`.

## Gate result — NO DEVIATION

BUILD-OK (`cmake --build build/eternitype -j 2`, log `/tmp/opencode/build_16a.log`).

`eternitype_decoder_test` (direct run, log `/tmp/opencode/decoder_16a.log`):
- Predicted: 20 cases | 7 passed | 13 failed | exit 18.
- Observed: **20 cases | 7 passed | 13 failed | exit 18**
  (assertions: 233 | 215 passed | 18 failed).

Full `ctest --test-dir build/eternitype` (log `/tmp/opencode/ctest_16a.log`):
- Predicted: 13/14 green, only decoder red.
- Observed: **93% (13/14)**; only `eternitype_decoder_test` failed. All other
  targets green, including `score_compat` and `linear`.

## Per-case failed-assertion breakdown — matches §6.1 exactly

| Case | Failed asserts | Source lines |
|---|---|---|
| Unit9 case 1 | 1 | 204 |
| Unit9 case 2 | 1 | 241 |
| Unit9 case 3 | 2 | 275, 278 |
| Unit9 case 4 | 3 | 315, 324, 327 |
| Unit9 case 7 | 2 | 426, 428 |
| Unit9 case 8 | 1 | 462 |
| Unit9 case 9 | 1 | 495 |
| Unit9 case 10 | 1 | 539 |
| D-C15 | 1 | 777 |
| D-C16 | 1 | 821 |
| D-C17 | 1 | 861 |
| D-C18 | 1 | 900 |
| D-C20 | 2 | 980, 983 |

Sum = 18 = exit code. Every failure is the expected
`observed-includes-finish != EOS-free-literal` (e.g. `1.3f == 1.7f`,
`0.3f == 0.7f`).

## Unchanged (byte-identical) cases confirmed

Unit9 5, 6, 11, 12, 13, 14 and D-C19 — none edited; all pass at RED (12/13/14
pass because their finish map is empty or the check is same-implementation).

## Judgment calls

1. Case 2, D-C17 and D-C18 carried the *identical* three-line score expression;
   a single `replaceAll` rewrote all three to the identical new two-line form
   `(((0.0f + 1.0f * 1.5f) + 1.0f * (-0.25f)) + 1.0f * 2.0f)`. No semantic
   difference; only line-wrapping changed.
2. Case 1: kept `finish0 = 0.75f` and its `finishScore[0]` decoy; only the score
   CHECK changed to `0.0f` (D-e: decoys retained).
3. All nonzero `finishScore` decoys retained in `FakeScorer`/`BatchFakeScorer`.
4. Oracle: removed only the accepting-state `alpha * scorer.finish(rnn)` term
   (§4.2); `dfs` still uses `alpha`/`scorer`/`rnn` in the step recursion, so no
   unused-parameter change.

## STOP status

No STOP. No §6.1 literal contradicted the fake universe; all literals are exact
arithmetic from the fake universes in the §2.3 op order.
