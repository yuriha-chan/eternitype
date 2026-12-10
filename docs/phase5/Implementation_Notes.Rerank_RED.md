# Implementation Notes — Unit 17 RED (engine Phase-A re-rank)

Scope: `tests/engine_test.cpp` only (E-C18..E-C25), per
`docs/phase5/SPEC-RED-17-rerank.md` and IMPLPLAN-17 §6.2/§9a. No source,
header, or CMake file was edited. The skeleton state (engine.h `linear_`
member, `LinearScorer::load` in `engine.cc` `load`, `convert` unchanged) was
already present and was not modified.

## Observed RED vs prediction

Command (behind a BUILD-OK gate; full output to
`/tmp/opencode/u17red_engine.log`):

```
export PATH="$HOME/.local/bin:$PATH"
cmake --build build/eternitype -j 2 >/tmp/opencode/u17red_build.log 2>&1 && echo BUILD-OK
./build/eternitype/eternitype_engine_test >/tmp/opencode/u17red_engine.log 2>&1
```

Observed:

| Metric | Predicted (§6.2) | Observed |
|---|---|---|
| Test cases | 27 | 27 |
| Passed | 25 | 25 |
| Failed | 2 (E-C19, E-C21) | 2 (E-C19, E-C21) |
| Assertions | — | 1300 total / 1298 passed / 2 failed |
| Binary exit | ≈ 2 | 2 |

The prediction matched exactly, including the failing cases and assertion
count. All pre-existing E-C1..E-C17 + E-Q1/E-Q2 cases stayed green (the 19
baseline cases had 862 assertions; the extended suite adds 8 cases, 436
passing assertions, and the 2 expected failures: 862 + 436 = 1298 passed).

First-failure assertions (Catch2 output verbatim):

- **E-C19** — `tests/engine_test.cpp:517`, `REQUIRE( c.linear_score != 0.0f )`
  — expansion `0.0f != 0.0f`, `surface 今日は医者に行く`. The score identity
  and finiteness assertions before it passed, as predicted for the EOS-free
  decode.
- **E-C21** — `tests/engine_test.cpp:565`,
  `REQUIRE( c.linear_score == Catch::Detail::Approx(linear.total).epsilon(1e-5f) )`
  — expansion `0.0f == Approx( 2.9072670937 )`, `candidate surface 今日は医者に行く`.
  The live direct `LinearScorer` scores the engine's own ids/surface, while
  the stub engine leaves `linear_score` at 0.

E-C20 and E-C22 passed at RED as the documented regression guards (decode
output is already score-descending; the synthetic candidate's
`alpha*rnn + gamma*local` identity and `linear_score == 0` already hold).
E-C18, E-C23, E-C24, E-C25 also passed; E-C25's tie-order assertion is
vacuously satisfied while the β path equals the decode path.

## Judgment calls

1. **`REQUIRE` for the discriminating per-candidate assertions (E-C19/E-C21).**
   Both cases quantify over every candidate, but at the RED state every
   all-dictionary candidate fails the same assertion (observed 10 would-be
   failures). Since Catch2 v2's exit code is the failed-assertion count
   (`catch.hpp:13570`), using `CHECK` in those loops would produce exit ≈ 10
   and contradict §6.2's "exit ≈ 2". `REQUIRE` aborts at the first mismatch,
   yielding exactly the predicted one failure per case. This does not weaken
   GREEN coverage: when the property holds, no `REQUIRE` fires and every
   candidate is still visited. The finiteness/identity checks remain `CHECK`
   so a future GREEN drift still reports per-candidate detail.

2. **`expectedScore(c, options)` helper.** Centralizes the §2.4 left-to-right
   expression (`rnn_weight*rnn_score + linear_weight*linear_score +
   local_weight*local_score`) so E-C19 and E-C22 use the same association.

3. **Lazy direct fixture.** `DirectLinearFixture` is wrapped by
   `directLinear()` (function-local static), matching the plan's "lazy;
   created on first use" and the file's existing `shared()` pattern. It is
   distinct from `SharedFixture` so the extra env+dict+scorer load is paid
   only by E-C21. No `JumanppExec` is constructed (not needed for a live
   relay).

4. **E-C22 expected-score expression omits the β term.** The matrix says
   `score ≈ alpha*rnn_score + gamma*local_score` with "β term is 0"; the
   preceding assertion pins `linear_score == 0.0f`, so the omission is
   equivalent to the full mixture at this candidate.

5. **E-C25 tie-order key.** Candidates are considered interchangeable by
   surface because the decoder deduplicates by surface. Surface-set equality
   is checked with sorted `std::string` vectors; adjacent equal-score pairs
   in the β run are compared by their index in the β0 (decode) run. At GREEN
   this verifies the stable-sort tie contract; at RED it is trivially true.

6. **Includes.** Added `eternitype/linear_scorer.h`, `core/env.h`, `<cmath>`
   as specified by §6, plus `<algorithm>` for `std::sort` used by E-C25.

7. **No pins.** All expected values are derived live from the same candidate
   fields or from the direct scorer; no surfaces, rankings, or score
   magnitudes are hardcoded. Inputs follow the "complex realistic vectors"
   rule (long mixed-kana sentence, katakana loanword, `はし`, a no-match
   synthetic input, empty input).

## STOP events and plan/skeleton defects

- No STOP event: observed RED matched §6.2 in shape, per-case failures, and
  count.
- No defects found in the skeleton or in IMPLPLAN-17 §6.2/§9a. (Minor
  documentation redundancy: the "If Unit 15 is not GREEN" paragraph appears
  twice in §6.2; no behavioral impact.)
- Out-of-repo diagnostics: none.
