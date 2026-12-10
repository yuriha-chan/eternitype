# Implementation Notes — Unit 9 Beam Decoder (RED)

Scope: RED phase of IMPLPLAN-9. Files created/edited (only these):
- `tests/decoder_test.cpp` — 14 TEST_CASEs (C1–C14) + the three §5 fake
  component families.
- `tests/exhaustive_decoder.hpp` — §17.3 reference decoder (header-only,
  inline, test-only).
- `docs/phase3/Implementation_Notes.Decoder_RED.md` — this report.

No model symbols, no `JumanppEnv`, no `ReadingIndex`, no jpp symbols: the
target runs entirely on fakes, so `ime_decoder_test` needs only
`test_main` + `decoder_test` + `beam_decoder.cpp`.

## 1. STOP-RULE FINDING (escalation): C4 contradicts §2.11 widen-on-starvation

**C4's "Width 1 → 1 candidate (A-path)" does not follow from §6 + §2.11.**
§6 says the default for every case is `nbest=10` unless stated; C4 states only
the two widths. §2.11 then mandates: if unique candidates `< nbest`, rerun the
whole search with `width *= 2` up to `cap = 8 * initial_width`. With
`beam_width=1`, `nbest=10`, cap = 8:

- width 1 pass: unique = 1 (A-path only) → rerun
- width 2: both A and B paths fit → unique = 2 → rerun (2 < 10)
- width 4, width 8: unique = 2, then `width >= cap` → return

so `decode({beam_width=1, nbest=10})` returns **two** candidates,
`[BE 9.4, AE 4.6]` — not one candidate `AE 4.6`. The §6 C4 numbers themselves
(4.6 and 9.4) are correct; only the candidate-count/identity of the *first*
decode is unreachable through the public API when nbest stays at 10.

Verification (independent of the stub): I simulated the §4 pseudocode plus the
§2.11 widen loop for exactly the C4 tables in a throwaway program outside the
repo (`/tmp/opencode/c4sim.cpp`). Output:

```
nbest=10, beam_width=1:
width 1 -> 1 candidate(s): [AE 4.6000]
width 2 -> 2 candidate(s): [BE 9.4000] [AE 4.6000]
width 4 -> 2 candidate(s): [BE 9.4000] [AE 4.6000]
width 8 -> 2 candidate(s): [BE 9.4000] [AE 4.6000]
```

The plan's "1 candidate AE" is exactly the *first* width-1 pass, before
widening; the public `decode()` does not expose a single pass.

Per the STOP rule I did **not** change the expectation. `tests/decoder_test.cpp`
currently encodes C4 literally as §6 states (narrow decode = `beam_width=1`
with the default `nbest=10`; wide decode = `beam_width=8`). Consequence: C4
will also fail at GREEN unless the plan is amended.

Candidate resolutions for Lead (in order of cost):

1. **Set `nbest=1` on C4's narrow decode only** (keep `nbest=10` on the wide
   decode). Verified by the same simulation: `nbest=1` → width-1 pass has
   unique 1 ≥ 1, no widening → exactly `[AE 4.6000]`; wide decode
   (`nbest=2` or `10`) → `[BE 9.4000] [AE 4.6000]`. This reproduces every
   explicit number and ordering in §6's C4 with no implementation change.
2. Amend C4 to assert the widened behavior (2 candidates, top BE at width 1
   too) — but then the case no longer demonstrates the beam trap at all,
   because widening compensates; the case's stated purpose is lost.
3. Amend §2.11 (e.g. widen only from 0 completions) — a real design change,
   and it would break C6's stated widen scenario.

I recommend (1). If Lead picks it, the edit is one line
(`narrow.nbest = 1;`) and the rest of C4 is already correct.

No other §5/§6 fact showed an internal inconsistency.

## 2. Fake universes as implemented (§5 families)

`FakeScorer : DecoderScorer`
- `initialState()` → `RnnState{}` (`hidden` empty, `lastId = 0`).
- `step(from, m)`: `pairScore[{(int32_t)from.lastId, m}]` if present, else
  `stepScore[m]`, else `0.0f`; returned state copies `from.hidden` and sets
  `lastId = (int32_t)m`.
- `finish(s)` → `finishScore[s.lastId]` else `0.0f`.
- Tables: `std::map<std::pair<int32_t, MorphemeId>, float> pairScore`,
  `std::map<MorphemeId, float> stepScore`, `std::map<int32_t, float> finishScore`.

`FakeSurfaces : SurfaceLookup`
- `std::map<MorphemeId, std::string> byId`; miss → empty `string_view`.
- View points into the map node (stable across lookups).

`FakeConstraint : Constraint`
- `size_t length`, `std::map<uint64_t, std::vector<Transition>> transitions`,
  `uint64_t acceptValue`.
- `initial()` = `{0}`; `expand(s)` = map lookup else `{}`; `accepting(s)` =
  `s.value == acceptValue`; `inputLength()` = `length`.

Concrete universes (ids chosen by me where §6 leaves them open — all scores
are from §6 verbatim):

| Case | length / accept | transitions | step scores | pair scores | finish | surfaces | options |
|---|---|---|---|---|---|---|---|
| C1 | 0 / 0 | none | — | — | `[0]=0.75` | — | default |
| C2 | 3 / 3 | 0→1 m1, 1→2 m2, 2→3 m3 (ids 1,2,3) | m1 1.5, m2 −0.25, m3 2.0 | — | m3 −0.5 | き/ょう/は | default |
| C3 | 1 / 1 | 0→1 mA(7), mB(8) | 0.5 / 1.5 | — | 7 −0.7, 8 −0.8 | あ/い | default |
| C4 | 2 / 2 | 0→1 mA(10), mB(11); 1→2 mEnd(12) | 5.0 / 1.0 / — | (10,12) 0.2, (11,12) 9.0 | 12 −0.6 | A/B/E | narrow: width 1; wide: width 8 (both nbest=10 as written — see §1) |
| C5 | 2 / 2 | 0→1 mA(20), mB(21); 1→2 mEnd(22) | 2.0 / 1.0 / 0.1 | — | flat 0 | か/か/く | default |
| C6 | 2 / 2 | 0→2 mX1(30), mX2(31), mY(32) | 3.0 / 2.9 / 1.0 | — | flat 0 | S/S/T | width 2, nbest 2 |
| C7 | 1 / 1 | 0→1 mA(7), mB(8) | 1.0 / 1.0 | — | 7 +0.3, 8 −0.3 | A/B | default |
| C8 | C2 universe | — | — | — | — | — | α = 3.0 |
| C9 | C2 universe, T(1) penalty 2.5 | — | — | — | — | — | default |
| C10 | 6 / 6 | i→i+1 ids 21..26 | each 0.1 | — | 26 −0.3 | あいうえおか | default |
| C11 | 3 / 3 | none | — | — | — | — | default |
| C12 | 4 / 4 | 0→1 a1(101),a2(102),a3(103); 1→2 b1(111),b2(112); 2→3 c1(121),c2(122); 3→4 d1(131),d2(132) | 1.0/0.8/0.5, 1.2/0.4, 0.9/0.3, 0.7/1.1 | — | flat 0 | a1,a2,a3,b1,b2,c1,c2 distinct; d1=d2="終" | width 512, nbest 10 |
| C13 | C12 universe | — | — | — | — | — | width 2, nbest 10; oracle `nbest=1000` |
| C14 | C2 universe | — | — | — | — | — | default, decoded twice |

Expectations are literal left-to-right float expressions in the §2.3 op order,
compared with `==` (no `Approx`); e.g. C2:
`(((0.0f + 1.0f*1.5f) + 1.0f*(-0.25f)) + 1.0f*2.0f) + 1.0f*(-0.5f)`.
`β`/`γ` terms are omitted from the expressions because the plan fixes
`linear = local = 0.0f`, and `x + 0.0f` is value-exact for every total used
here (all are nonzero); C5 keeps an explicit `+ 1.0f*0.0f` EOS term, which is
the same float value as the algorithm's `0.0 + 0.0`.

## 3. Reference decoder (`tests/exhaustive_decoder.hpp`)

`jumanpp::ime::test::exhaustiveDecode(constraint, scorer, surfaces, options)`:
- DFS from `constraint.initial()` / `scorer.initialState()` with
  `total = rnnScore = 0.0f`, empty chain.
- At every accepting state push `{chain, concat(surfaces), total + α*finish(rnn), rnnScore}`,
  then keep expanding (plan §4 note: harmless under §8 DAGs).
- Per transition: `res = step(rnn, m)`, recurse with
  `(total + α*res.score) - tr.penalty` and `rnnScore + res.score`.
- Sort by `(total DESC, morpheme-sequence lexicographic ASC)`; keep the first
  occurrence per surface; stop at `nbest` (checked before each insert, so
  `nbest=0` yields `{}`). `linear_score`/`local_score` fixed to `0.0f`.

## 4. Judgment calls (plan silent)

1. Concrete morpheme ids/surfaces for cases where §6 names only symbols:
   C2/C8/C9/C14 ids 1/2/3, C3/C7 ids 7/8, C4 10/11/12, C5 20/21/22,
   C6 30/31/32, C10 21–26, C12/C13 101–132. Fixed ids were used wherever §6
   states them (C3/C7 7 and 8, C10 21–26, C4 10/11/12).
2. C2/C8/C9/C14 use the §6 surfaces き/ょう/は verbatim; C10 uses
   あいうえおか verbatim; C4/C5/C6/C12/C13 surfaces were free, chosen as above
   (d1/d2 both "終" per §6).
3. C6's `finish` is "flat 0": no `finishScore` entries at all, so `finish()`
   returns 0.0f; the expected expressions spell the EOS term as `1.0f*0.0f`.
4. Extra assertions beyond the letter of §6 (all behavioral, public API only):
   `linear_score`/`local_score` == 0 in C1/C2; `surface` checks in C3/C4/C5/
   C6; `rnn_score` equality in C12/C13 (same op order, so bitwise-valid);
   C9 also asserts `rnn_score` (the penalty must not touch the raw RNN sum).
   C11 asserts only the empty result, as specified.
5. C13 validity map is built with `ConversionOptions{nbest=1000}` (a small
   helper `oracleOptions(1000)`), and a candidate is looked up by exact
   `morphemes` sequence; then `score`/`surface`/`rnn_score` are compared
   bitwise.
6. Deterministic tie-break: the oracle sorts by `(total desc, chain lex asc)`
   — identical to §2.10, so C12's order comparison is meaningful even where
   totals tie (the universe does contain tie candidates).

## 5. Observed RED (verbatim)

Build-OK gate: `cmake --build build/ime --target ime_decoder_test` completed
with no errors (one pre-existing third-party `uncaught_exception` deprecation
warning from `util/assert.h` only), and only then was the binary run.

`./build/ime/ime_decoder_test` on the honest stub (`decode()` → `{}`):

```
test cases: 14 | 1 passed | 13 failed
assertions: 14 | 1 passed | 13 failed
EXIT=13
```

Per case: C1–C10, C12, C13, C14 FAIL; C11 (`{}` == expected `{}`) PASSES.
This matches the §7 prediction exactly (13 fail / 1 trivial pass). C12's
`INFO` shows `beam size: 0 oracle size: 10`, i.e. the reference decoder runs
and produces the 10 top candidates expected from 12 unique surfaces capped at
`nbest=10`.

Full suite: `ctest --test-dir build/ime` →
`89% tests passed, 1 tests failed out of 9`, failing only `ime_decoder_test`;
units 1–8 stay green (8/9 by design during honest RED).

## 6. Deviations from the plan

- None in the test content, with the single exception documented in §1
  (C4's first decode is encoded literally as §6 states and is therefore not
  GREEN-reachable under §2.11; resolution is escalated, not patched).
- No lead-owned file was modified.
