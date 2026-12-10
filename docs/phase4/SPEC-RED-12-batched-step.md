# SPEC-RED — Unit 12: batched step seam + widen stop-rule (design §9, §10.3)

Binding delegation spec for the RED step of the Unit 12 TDD cycle.
Skeleton is COMPLETE and verified (BUILD-OK, ctest 11/11 green): the
public API of `IMPLPLAN-12` §3 exists verbatim, `RnnScorer::stepBatch` and
`ProductionScorer::stepBatch` are honest `{}` stubs, the
`DecoderScorer::stepBatch` base default (loop step()) is REAL, and
`beam_decoder.cpp` still runs the OLD per-pair loop with the OLD widen
policy. Your job: write the failing tests, observe them fail, and report.

Authoritative plan: `docs/phase4/IMPLPLAN-12-batched-step.md` — §6 is the
binding test matrix (case-by-case), §2 the settled contracts, §5 the
provenance pins. Read it FIRST. TDD RED rules:
`/etc/opencode/skills/TDD/RED.md`.

## 1. Scope — STRICT

- You may edit **ONLY** these three existing test files:
  - `tests/rnn_step_test.cpp` (append B-C1..B-C8)
  - `tests/decoder_test.cpp` (append D-C17..D-C20; C1–C16 must stay green)
  - `tests/adapters_test.cpp` (append A-C13, A-C14; A-C1..A-C12 + unknown-unit cases must stay green)
- You must **create** exactly one report file:
  `docs/phase4/Implementation_Notes.Perf_RED.md`
- Everything else is Lead-owned and FINAL: all headers
  (`rnn_scorer.h`, `decoder.h`, `adapters.h` — API locked at skeleton),
  all production sources, `CMakeLists.txt`, docs, probes.
- No defensive-behavior tests that cannot be rationalized from the spec.
- No score pins: every equivalence case compares LIVE `stepBatch` output
  against LIVE `step()` output (plan §5, last bullet). Fake-universe
  totals are hand-computable literals per the existing C1–C16 style.

## 2. The cases (IMPLPLAN-12 §6 verbatim — restated for convenience)

### tests/rnn_step_test.cpp — live-gated, shared fixture (all live)
- **B-C1** known-only batch N=7 == per-item `step()` bitwise (scores +
  all 96 hidden floats + lastId; element-wise `==` or memcmp).
- **B-C2** mixed known/unk batch N=6 == per-item bitwise (exception
  items in the mix; state still advances).
- **B-C3** shared-state batch (one state x 8 morphemes) == per-item bitwise.
- **B-C4** batch-size invariance: 10 items as one batch vs 7+3 split —
  identical results.
- **B-C5** N=1 batch == `step()`; empty items -> `{}` (two assertions;
  the first fails at skeleton, the second passes vacuously — that is the
  predicted honest shape, keep both).
- **B-C6** out-of-range stateIdx -> `{}`; empty states + nonempty items -> `{}`.
- **B-C7** unloaded scorer (fresh `RnnScorer`, no load) -> `{}`.
- **B-C8** N=300 known batch == per-item (realistic position-size class).
- Bitwise comparison helper: compare `score`, `local_score`,
  `state.lastId`, and every `state.hidden[i]` element-wise with `==`
  (or memcmp over the vector's data). Do NOT use Approx anywhere in
  these cases.

### tests/decoder_test.cpp — fake universes
- **D-C17** batch path used: extend the FakeScorer family (in
  `tests/decoder_test_support.hpp` if that is where the family lives;
  otherwise in the same place the existing fakes are defined — match
  house style) with a fake that overrides `stepBatch` (serves results
  from the existing pair tables, counts batch calls) and whose `step()`
  records any call. Decode a C2-style universe;
  REQUIRE(batch calls > 0), REQUIRE(step calls == 0), and the
  candidates' values match the hand-computed expectations.
- **D-C18** default fallback: a fake WITHOUT a `stepBatch` override
  decodes correctly through the `DecoderScorer::stepBatch` default
  (pin against future accidental pure-virtual). At skeleton this case
  passes through the old per-pair loop — expected pass, keep it; it
  becomes load-bearing after GREEN.
- **D-C19** stop-rule: universe with NO unique-surface growth under
  widening (same surface reachable via two morpheme paths);
  `beam_width=1`, `nbest=2`, cap 8; REQUIRE total `constraint.expand()`
  invocations == positions x 2 (old policy: x 4).
- **D-C20** stop-rule does not cut satisfying growth: universe satisfied
  at width 2 (unique reaches nbest on the first widen); expand
  invocations == positions x 2 (identical to today — regression pin).

### tests/adapters_test.cpp — live-gated
- **A-C13** `ProductionScorer::stepBatch` over a live expansion
  (きょう prefix pairs incl. a synthetic fragment id) == per-item
  `step()` loop bitwise; `local_score == -unknownPenalty` per synthetic
  id, `0.0f` otherwise.
- **A-C14** end-to-end: `decode()` with `ProductionScorer` (batched) ==
  `decode()` with a test-local per-step wrapper forcing the default path
  — identical candidates (scores, surfaces, morphemes) on
  きょうはいしゃにいく and はし. NOTE: vacuous at skeleton (the decoder
  still uses the per-pair path); becomes the load-bearing end-to-end
  equivalence pin after GREEN. Write it NOW exactly as specified.

## 3. Predicted honest RED (IMPLPLAN-12 §6 — your observation must match)

- `ime_rnn_step_test`: B-C1..B-C4, B-C8 fail; B-C5 fails its first
  assertion; B-C6, B-C7 pass vacuously vs the `{}` stub.
- `ime_decoder_test`: D-C17 fails (step called, batch not), D-C19 fails
  (x 4 runs); D-C18, D-C20 pass. C1–C16 stay green.
- `ime_adapters_test`: A-C13 fails (stub `{}`), A-C14 passes vacuous.
  A-C1..A-C12 + unknown cases stay green.
- Catch2 v2: exit code = failed-ASSERTION count (not case count); a case
  aborts at its first failed REQUIRE (RED assertion counts < GREEN
  counts are normal and expected).

## 4. Standing rules (violations are escalated incidents)

1. Every live pin must name its provenance (input + which stock/live
   node produced it). The live model and the `step()` path are the
   arbiters.
2. NEVER modify production code or adjust a test expectation to make
   an observation convenient. If a planned expectation is unreachable
   through the public API, STOP and report it in the notes (with a
   concrete reproduction of why) — the Lead amends the plan.
3. If the build fails for a reason inside your test code, fix your code.
   If it fails for a reason in the skeleton/production files, STOP and
   report verbatim.
4. English only in all communication and comments; Japanese appears
   only as quoted test data.
5. Gate every observation on build success (a failed ninja build leaves
   a STALE binary that passes — false green).

## 5. Verify — house commands

```bash
export PATH="$HOME/.local/bin:$PATH"
cd /workspace/jumanpp-ime
if cmake --build build/ime -j 2 2>/tmp/opencode/u12_build.log; then echo BUILD-OK; else echo BUILD-FAILED; grep -n "error" /tmp/opencode/u12_build.log | head -40; fi
# (BUILD-OK gate, then:)
./build/ime/ime_rnn_step_test; echo "rnn_step EXIT=$?"
./build/ime/ime_decoder_test; echo "decoder EXIT=$?"
./build/ime/ime_adapters_test; echo "adapters EXIT=$?"
```

Record the observed per-binary output (passed/failed counts, exit codes)
in the report.

## 6. Report — docs/phase4/Implementation_Notes.Perf_RED.md

1. What you implemented per case (one line each, B-C1..B-C8, D-C17..C20,
   A-C13/A-C14), including the fake-family extensions.
2. Observed RED output per binary + comparison against §3's prediction
   (call out any deviation and why).
3. Judgment calls and open questions (e.g. vacuity rationale, live id
   choices, fixture reuse).
4. Anything you could not complete honestly (STOP rule) — verbatim
   evidence.
