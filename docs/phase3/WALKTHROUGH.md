# Phase 3 Walkthrough — Constrained Search (design §8, §10, §11)

Status: **Phase 3 COMPLETE — Units 8–11 closed.**

Test totals at Phase 3 close (each binary run firsthand after the final
REFACTOR): **139 cases / 6837 assertions, ctest 11/11, 100%** (normalize
14/63, morphemes 12/67, reading index 12/119, cache 12/117, rnn scorer
12/57, rnn step 12/67, score compat 13/321, constraint 12/5069, decoder
16/208, adapters 12/349, unknown 12/400 — full-suite ctest ≈73s).

The engine now converts live: normalize → ReadingIndex → constraint →
production scorer (§17.2 bit-exact RNN) → beam decoder → n-best candidates,
with guaranteed coverage via the §11 unknown fallback.

One deferred item remains in the TASKS ledger (not part of the units):
**§9 memoization measurement** — scheduled immediately after this close,
before Phase 4.

---

## Probes (falsification before / during TDD)

All probe sources persisted under `docs/phase3/probes/` — re-read, do not
re-probe:

- **probe_misslen** (`probe_misslen.cpp` + run log) — 252,860 known-miss
  dictionary records have DIVERGENT surface/reading codepoint counts (first:
  強じんだ 4 cps / きょうじんだ 6 cps). Grounds the Unit-10 pin
  `numCodepoints = normalize(reading).size()`: stock scores the unk
  exception by the node's INPUT SPAN (`core_types.h:86` end−start_), which
  in exact-reading mode IS the normalized reading — a surface-length wiring
  would pass a same-length record (とれる) and mis-score the divergent 75%.
- **probe_unkdist** (`probe_unkdist.cpp` + run log) — n=1845 dictionary
  step scores from BOS over the 7 §17.4 inputs: min −18.12, p10 −12.71,
  p25 −10.81, p50 −9.15, p75 −7.15, p90 −6.08, max −1.99. A 1-cp unknown
  exception = −6.4048 (2-cp −9.33, 3-cp −12.26; unkLengthPenalty −2.9299/cp).
  Conclusion: unpenalized 1-cp unknowns would OUTSCORE the typical dictionary
  step (§11's 過度に優先 concern is real); default penalty 3.0 puts them at
  ≈ −9.40, just below the dictionary median band. Directional probe (BOS +
  one mid-chain context); the penalty stays the design's tuning knob.

## Unit 8 — ExactReadingConstraint (design §8)

**Requirement.** Constraint state = input consumption position; transitions
= ReadingIndex matches at that position (consuming length(reading(m))
codepoints); accepting only at input end; penalty 0 for all transitions
(unknown penalty is §11's business); caller-normalized input.

**RED.** 12 cases in `tests/constraint_test.cpp` (delegate
ses_da009cfc7ffeD04P21rWf6Vt6Y, IMPLPLAN-8). Observed honest RED: 5
vacuous stub passes / 7 failed; C10 (live-index oracle equality over
ぴぽぱぺぽをよんだ offsets) resolved WITHIN its stated uncertainty — the
live index matches at 6 of the 9 interior offsets.

**GREEN + STOP-rule pin correction.** The delegate correctly stopped at
C4's lead-authored pin `next_state <= 6`: はいしゃ is 4 CODEPOINTS (ゃ is
distinct per §7), so the live offset-3 match はいしゃ legitimately reaches
next_state 7. Pin corrected to <= 7 + IMPLPLAN-8 §5.1 record; implementation
NOT rewired (the standing rule: live index first, never hand-count Japanese
for pins). Final 12/12, 5069 assertions — the large count is C10's
per-offset oracle equality cross-checks.

**REFACTOR.** No edit — 45-line thin adapter; speculative callback/caching
forms rejected. Rationale in
`docs/phase3/Implementation_Notes.Constraint_GREEN.md`.

## Unit 9 — Beam decoder (design §10, §17.3)

**Requirement.** Beams keyed by input position (not morpheme count);
Hypothesis backpointers; fixed float op order
`total' = ((total + α·rnn) + β·linear) + γ·local − penalty`; EOS α-weighted;
dedupe identical surfaces keeping the best; widen on nbest starvation
(×2, cap 8×initial); results approximate by design.

**RED.** 14 cases + the §17.3 exhaustive reference decoder
(`tests/exhaustive_decoder.hpp`, DFS over the fake universe with the same
op order and sort). Observed honest RED: 13 failed / 1 trivial pass, exit
13 — exactly §7's prediction. Delegate STOP-rule escalation on C4 was
CORRECT: with default nbest=10, §2.11 widen-on-starvation makes the
width-1 single-candidate expectation unreachable through the public API
(widening recovers the pruned better path). Lead arbitration (independent
simulation + re-derivation from the §6 tables): narrow decode narrowed to
nbest=1 so widening legitimately never fires — the beam-trap demonstration
survives. IMPLPLAN-9 §6 amended + §9 correction record. This was the third
lead-authored-pin incident of the same category (未定義語/未知語, はいしゃ
codepoints, C4 narrow decode): pins must be derived from live behavior,
not from plan arithmetic.

**GREEN.** Fresh session (writer ≠ implementer). 14/14, 196 assertions,
ctest 9/9. Lead audit: §4-verbatim, per-position expand-once sound (all
beams[k] members have state value k), guard-before-pool-push so pruned
transitions leak no state, deterministic bounded cuts via id-tie min-heap,
no hash containers.

**REFACTOR.** No edit, rationale recorded — every candidate change touches
a settled decision: sharing completion code with the oracle would break
§17.3 independence; guard-before-step deviates from §4's own sequence;
lazy state slots optimize the deferred memoization scope.

## Unit 10 — Production adapters (design §10 seams over live Units 2/5/6)

**Requirement.** DecoderScorer/SurfaceLookup as thin delegations over
RnnScorer + MorphemeDictionary; the load-bearing derivation
`numCodepoints = normalize(reading).size()` (input-span rule, above);
no caching, no logging; live delegation-equality tests (no score pins —
values are §17.2-gated).

**RED + the substitution-blindness fix.** Delegate observed the predicted
12|3|9. Lead audit found C4 VACUOUS against a stub: its firstKnownMiss
record とれる has surface == reading in codepoints, so a surface-length
adapter would pass it. Fixed by selecting the first DIVERGENT miss
(REQUIREs divergence) — grounded by probe_misslen's 252,860-record count.
This is the recurring specificity check: a guard must distinguish the
implementation under test from plausible wrong wirings, not merely fail
against an inert stub.

**GREEN.** 12/12, 349 assertions, exit 0; §4 direct transcription verified
at audit (no parallel abstractions, dictionary path byte-equivalent).
**REFACTOR.** Stale stub header rewritten (post-GREEN falsehood) — the only
warranted edit. Regression ctest 10/10 firsthand.

## Unit 11 — Unknown-word fallback (design §11; C-4 resolved)

**Requirement.** Coverage-guaranteeing fallback: surface = reading = input
fragment, is_unknown, minimum 1-char consumption; configurable penalty;
stock unknown handling for the RNN score.

**C-4 ruling (CONSULTATION.md Resolved).** The fallback integrates as a
composite Constraint — `ExactReadingWithFallbackConstraint` emits
dictionary transitions first, fallback transitions last; the decoder
interface is UNCHANGED (§10.2's constraint stays the sole transition
source; §23 satisfied — new input mode = new Constraint class, stock
unknown scoring stays in RnnScorer). The penalty rides S_local: the
adapter's unknown path returns `local_score = −unknownPenalty`
(design §3 names 未知語処理 as the S_local term); `Transition.penalty`
stays 0.0f, reserved for §16 constraints. Default 3.0f, data-grounded by
probe_unkdist; configurable via ProductionScorer ctor (scoring param in
the scoring component). Kana-run multi-cp unknown transitions (§11
必要に応じて = optional) DEFERRED with rationale: 1-cp chains guarantee
coverage, concatenate to identical surfaces (dedupe keeps the best), and
differ from multi-cp only in segmentation/score aggregation — revisit at
§18 evaluation.

**RED.** 12 cases in `tests/unknown_test.cpp` + D-C15/D-C16 in
`tests/decoder_test.cpp` (delegate ses_d9fb000b4ffehrzFZUK1xEmi04,
IMPLPLAN-11). Observed honest RED: unknown 12|4|8 (exit 9 — U-C5 carries
two failed assertions), decoder 16|14|2 (exit 3); shapes exactly §7 (the
plan's exit-code wording was amended: Catch2 v2 exit = failed-ASSERTION
count). Delegate repairs ALL ACCEPTED at lead audit: U-C8's
fallbackAvailable witness (the bare all-dictionary assertion would pass
vacuously against a stub that emits no fallback), U-C5's fragment-content
assertion, the mixed-input case gated by live `pureDecode(mixed).empty()`,
D-C16 asserting raw local accumulation at γ=0. D-C15/D-C16 op-order
literals hand-verified (γ=2 → 8.75, γ=0 → 2.75, raw local 3.0 both).

**GREEN.** Fresh session (ses_d9fa6a1c7ffeUOX2odvyHpR0et), writer ≠
implementer. Observed firsthand: unknown 12/12 (400 assertions), decoder
16/16 (208), adapters 12/12 (349 — regression), all exit 0. Lead audit
PASSED: fragment table via `toUtf8(input.substr(i,1))` into a stable
vector; exactly one 1-cp fallback transition per position < length, none
at end, penalty 0; composite union in the documented stable order; adapter
unknown path = `resolveUnknownId(fragment)` + `fragmentCodepoints` →
rnn step → `local_score = −unknownPenalty` (dictionary path
byte-equivalent); decoder wiring-only — `local = res.local_score` feeds
the pre-designed γ·local slot, op order UNCHANGED,
`next.local = hyp.local + res.local_score` is raw γ-independent
accumulation, `candidate.local_score` = raw sum, linear slot still 0.0f.

**REFACTOR (lead).** The audit found one defect class: stale stub
comments contradicting the implemented code — rewritten in
`src/constraint/unknown.cpp` (header + union site) and
`src/decoder/adapters.cpp` (header + both branch sites). Regression:
ctest 11/11 firsthand (72.91s).

---

## Phase 3 close report

- **Deliverable state:** the §8/§10/§11 search stack is complete and
  live-verified: exact-reading constrained decoding with unknown coverage
  over the real jumandic model, n-best output with dedupe/widen, and the
  §17.3 oracle-vs-beam equivalence locked in the decoder test suite. The
  §17.2 bit-exactness of the underlying scorer is unchanged (gate re-run
  green in the final regression).
- **Upstream feature-code changes: 0** — still only the CMake
  add_subdirectory patch (docs/patches/).
- **Test architecture:** the decoder is tested against artificial
  components (§17.3) and the adapters/constraint/unknown units against the
  live model with structural or oracle-equality assertions; no ranking or
  score values are pinned in any Phase-3 test (§14 honored).
- **Known deferred items:** §9 memoization measurement (next task,
  scheduled in TASKS.md); per-step normalize caching (same measured-perf
  scope); kana-run multi-cp unknowns (revisit at §18); linear/local
  placeholder wiring in the decoder awaits Phase 5 / §16.
