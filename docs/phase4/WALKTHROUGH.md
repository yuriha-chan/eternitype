# Phase 4 Walkthrough — jumanpp-ime

## §9 perf measurement (pre-Unit-12)

Record: docs/phase4/PERF_MEASUREMENT.md (F1–F4) — decode() cost ≈96% the
96×96 Eigen transition kernel; §19 targets failing on medium/long inputs;
batching proven bit-exact (probe_batch). Probes:
docs/phase3/probes/probe_latency{,.cpp,_run.log}, probe_batch{,.cpp,_run.log}.

## Unit 12 — batched step seam + widen stop-rule (closed 2026-12-10)

Plan: docs/phase4/IMPLPLAN-12-batched-step.md. Public API: `RnnBatchItem` +
`RnnScorer::stepBatch` (rnn_scorer.h), `BatchRequest` + virtual
`DecoderScorer::stepBatch` with a REAL loop-step() base default
(decoder.h + beam_decoder.cpp) — artificial §17.3 components unaffected;
`ProductionScorer::stepBatch` override delegates to the RNN batch and
post-passes the §11 penalty.

- **Skeleton (lead)**: headers verbatim plan §3 (BatchRequest placed
  before DecoderScorer — parameter lists need the type declared first);
  honest `{}` stubs for RnnScorer/ProductionScorer stepBatch; old decoder
  loop kept. BUILD-OK + ctest 11/11 at skeleton.
- **RED (delegate, fresh session)**: tests/rnn_step_test.cpp B-C1..C8
  (live bitwise oracle vs `step()`, no `Approx`, shared fixture),
  tests/decoder_test.cpp D-C17..C20 (BatchFakeScorer counting batch/step
  calls; D-C19/D-C20 pin expand() call counts for the stop-rule),
  tests/adapters_test.cpp A-C13/A-C14 (live stepBatch equivalence incl.
  synthetic-fragment local_score; end-to-end batched == forced-default
  decode). Observed RED matched SPEC §3 prediction exactly (6/2/1 failed
  assertions; B-C6/B-C7/D-C18/D-C20/A-C14 vacuous-pass by design).
  Lead audit: PASS, no fixes; report
  docs/phase4/Implementation_Notes.Perf_RED.md. Note: the fake family
  lives INLINE in tests/decoder_test.cpp (no decoder_test_support.hpp
  exists — an earlier summary claiming otherwise was wrong).
- **GREEN (delegate, fresh session; writer ≠ implementer)**:
  rnn_scorer.cpp (thread-local 64B-aligned BatchWorkspace; ONE
  applyParallel over the compacted known subset — unkId rows NEVER enter
  Eigen score rows, exception formula verbatim; ONE computeNewParCtx over
  ALL items), adapters.cpp (same prep as step(), single delegation,
  post-pass −unknownPenalty on synthetic ids), beam_decoder.cpp (one
  stepBatch per position in the exact enumeration order; guard/op
  order/push order/growth unchanged; widen stop-rule with
  satisfying-rerun-wins-first). Observed 20/20, 20/20, 14/14 + ctest
  11/11. **Accepted deviation**: workspace gained `ctxKnown` (K·layer) —
  required for the known-subset applyParallel (item-ordered ctx has
  interleaved unk rows in mixed batches); behavior-neutral, documented.
  Report: docs/phase4/Implementation_Notes.Perf_GREEN.md.
- **REFACTOR (lead)**: the duplicated synthetic/dictionary input prep in
  ProductionScorer::step()/stepBatch() extracted to a private
  `prepInput()` (adapters.h + adapters.cpp) — the prep is load-bearing
  (Unit-10 numCodepoints pin) and must not be able to drift. Regression
  firsthand: BUILD-OK + ctest 11/11.

## Post-Unit-12 measurement (F5)

docs/phase4/PERF_MEASUREMENT.md §F5; log
docs/phase3/probes/probe_latency_run_post12.log. Probe amendments by the
lead for honest post-timing: CountingScorer gained a stepBatch override
(delegating whole batches — otherwise the DEFAULT per-item path would
have been timed), pairs/batches counters, and a stepBatch micro-bench.

- Short §17.4 inputs: 1.4–36 ms (all pass 50 ms except とうきょうだいがく
  92 ms, pair-volume-bound; previously 3.6–220 ms with 3 failures).
- 19-cp long: 159 ms PASS (was 390 ms FAIL). 40-cp synthetic: 2062 ms
  (was 4889 ms), cap-bound — see the F3 correction below.
- Micro: stepBatch 1229 ns/item vs 5288 ns/call per-item adapter step
  (4.3×); 3.1× on the kernel path; real decodes gain 2.4–2.7×.
- **Correction to F3**: the pre-measurement claim "the 40-cp input
  starved at every width" was an inference from the final count only;
  post-run fin=960 + final 4 shows unique GREW per rerun (1→2→3→4), so
  the stop-rule correctly never fired for it. It is cap-bound, not
  stall-bound. The stop-rule's measured benefits: stalled universes
  (D-C19: 4 runs → 2) and rerun-satisfying inputs still winning first.

## Close report

- Upstream jumanpp feature-code changes: still 0 (build-system patch only).
- Deferred (recorded, not lost): per-step normalize caching (rejected,
  3–4%); transition pre-pruning via guard-before-batch (test-contract
  churn, out of plan §8); kana-run multi-cp unknowns (§18); clean
  engine-only RSS measurement (CLI unit); 40-cp cap-bound cost → §18
  real-sentence evaluation + §19 target revision latitude (design line
  744).
- Next: ConversionEngine (§13) → CLI (§14) → §17.4 conversion tests = MVP.

## Unit 13 — ConversionEngine public API (§13) + §17.4 conversion tests (closed 2026-12-10)

Plan: docs/phase4/IMPLPLAN-13-conversion-engine.md; RED spec
docs/phase4/SPEC-RED-13-conversion-engine.md; GREEN spec
docs/phase4/SPEC-GREEN-13-conversion-engine.md. Public API:
`ConversionEngine::load(ModelConfig{model_path, cache_path,
unknown_penalty}, ConversionEngine*)` → Status; `convert(raw, options)`
normalizes internally + always-on §11 fallback (any nonempty input ≥1
candidate) + defensive `{}`; `surfaceOf`/`readingOf` id resolution
(dictionary ids ignore `rawReading`; synthetic ids = normalized-input
fragments at `id - dictionarySize()`); `dictionarySize`/`unknownPenalty`
accessors. engine.h locked at skeleton; components load IN PLACE through
the engine's unique_ptrs (RnnScorer non-movable; failed load leaves the
engine inert).

- **Pre-validation probe (lead, before the plan)**:
  docs/phase4/probes/probe_engine.cpp + run log — the §4.2 convert
  algorithm live-validated: all 7 §17.4 inputs give 10 all-dictionary
  candidates with autocheck=1; no-match U+0660×3 → 1 all-synthetic
  candidate (local −9.0); empty/invalid-UTF-8 per contract. Full stack
  load + 10 converts ≈ 5.8 s.
- **Skeleton (lead)**: engine.h verbatim §3, honest engine.cc stubs,
  CMake target `ime_engine_test` (full 10-source stack + engine.cc).
  Typo lesson recorded: my own CMake edit said `engine.cpp` where only
  `engine.cc` exists — "Cannot find source file" names the exact path;
  check the error's own string before theorizing.
- **RED (delegate, fresh session)**: 17 cases E-C1..E-C17 — predicted
  table matched exactly (15 failed at load gates, 2 vacuous passes,
  exit=15; ctest 11/12 with engine red by design). Lead audit: PASS,
  zero delegate-repairs; the one open question (E-C17's
  `surfaceOf("", 0)` nonempty depends on record 0) settled live by the
  lead: record 0 = とれる (9 bytes, nonempty) — probe
  /tmp/opencode/probe_rec0.cpp; resolution appended to
  Implementation_Notes.Engine_RED.md §5. Sound judgment calls kept: the
  mtime-based cache-HIT proof, non-vacuity guards on equality cases,
  allDictionaryIds empty-rejection, E-C12's exact-3-fragment shape.
- **GREEN (delegate, fresh session; writer ≠ implementer)**: engine.cc =
  §4 transcription (load order env→dic→rnn→vocabMap→identity→
  loadOrBuild with commit-flag last; convert = defensive `{}` →
  normalize → stack-local composite → decode; helpers verbatim).
  Observed: 17 cases / 663 assertions, exit=0, wall ≈16.7 s; ctest 12/12
  (three engine loads total: fixture + E-C4's A and B; no OOM; A/B
  candidate vectors identical — cache round-trip proven). No STOP rules
  triggered. Report: Implementation_Notes.Engine_GREEN.md. Plan's
  "13/13" target-count slip corrected in IMPLPLAN-13 §9.
- **REFACTOR (lead)**: no code edit — rationale recorded (shallow
  type-divergent duplication only; stale stub-comment removal upheld).
  Regression firsthand: ctest 12/12 (82.4 s).
- **§17.4 conversion tests state**: the E-suite IS the §17.4 gate at
  engine level — every coverable input's candidates pass the design-line-698
  auto-check (readings-concat == normalized input; surfaces-concat ==
  candidate surface; ids within the synthetic id space).

## Unit 14 — CLI `jumanpp-ime` (design §14) + engine-only RSS vehicle

CLOSED 2026-12-10 (= Phase 4 CLOSED = MVP complete). Plan:
docs/phase4/IMPLPLAN-14-cli.md (§9 = post-RED corrections); specs
SPEC-RED-14-cli.md / SPEC-GREEN-14-cli.md.

- Skeleton (lead): cli.h FINAL (CliArgs + parseCliArgs + runCli over
  injected streams; argv[0]-skip contract pinned at audit time), thin
  REAL main.cpp (exit 0 / 1 usage / 2 load failure), CMake targets
  `jumanpp-ime` + `ime_cli_test`, scripts/measure_rss.sh (getrusage
  vehicle — /usr/bin/time absent in env).
- RED (delegate, fresh session): 13 cases = P-C1..P-C5 pure parse +
  R-C1..R-C8 live runCli (istringstream/ostringstream; expectations
  relayed in-test from engine.convert — no pins). Observed honest RED
  firsthand: 13 | 1 vacuous pass (P-C4) | 12 failed, exit=12, ctest
  12/13 — the §3 prediction exactly. Notes:
  Implementation_Notes.Cli_RED.md. Sound judgment calls: splitLines
  empty→0 (keeps R-C7 honest against a no-output stub); P-C4 = EIGHT
  inputs (the spec's "(7)" counted flag groups); R-C6
  REQUIRE-per-sub-run holding the exit=12 shape.
- RED audit (lead): PASS, zero test repairs; audit resolution appended
  to the RED notes §4. One plan-side gap found and fixed pre-GREEN: the
  argv[0]-skip contract was never stated in prose — pinned in
  IMPLPLAN-14 §4.1 + cli.h; JSON key spellings + the `"morphemes": [`
  literal declared contract (§9); SPEC's 7→8 input count corrected.
- GREEN (delegate, fresh session; writer ≠ implementer): cli.cpp =
  §4.1/§4.2 transcription — strtol/strtod full-string + ERANGE +
  isfinite(double AND float-narrowed) validation; one writeJsonString
  for EVERY JSON string (`"` → `\"`, `\` → `\\`, <0x20 → `\u00xx`
  lowercase); pretty single-shot vs compact JSONL stdin; flush per
  block; re-entrant. One build iteration only (move-only Status needed
  non-const locals). Observed firsthand: 107 assertions / 13 cases /
  exit 0; full ctest 13/13 (94.7 s). Forecast slip recorded and
  arithmetic-verified: 39 was the RED count — at GREEN the early
  REQUIRE gates open and the R-case CHECK loops run (per-case sum
  12+12+2+8+2+13+9+23+7+5+7+3+4 = 107).
- REFACTOR (lead): no structural edit — rationale: shared escaping +
  morpheme helpers already extracted; the pretty/compact pair each
  mirror their frozen contract layout (needles verifiable in place);
  the stale stub header was already replaced by GREEN.
- Close-out: measure_rss.sh run — peak RSS 545.5 MB engine-only cold,
  resolving the probe-inflated 803/986 MB caveat (PERF_MEASUREMENT
  §F6); smoke = 10 candidates, top-1 今日は医者に行く (evidence only).
  Full regression firsthand: ctest 13/13 (94.68 s).
