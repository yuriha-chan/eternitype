# Phase 5 WALKTHROUGH

## Unit 15 — LinearScorer adapter (§12 Phase A) — COMPLETE 2026-12-10

- Plan: IMPLPLAN-15 (+ §9 corrections: D1 out-of-line ctor/dtor — an
  inline defaulted ctor cannot compile with an incomplete pimpl Impl;
  D2 本を読んだ = 3 nodes + EOS, the draft's "4" was the k+1 step count;
  guard-order claim corrected — L-C9/L-C10 pass under either order, the
  order is fail-fast economics, not a test-pinned contract).
- Prereq edit: Morpheme.entryPtrRaw captured at enumeration
  (morphemes.h/.cpp) — the linear kernels address entries via
  core::EntryPtr{raw}.
- Feasibility provenance: probes/probe_linear1 (single [path+EOS]-batch
  rescore; pattern rows bit-exact vs stock; scores |diff| ≤ 2.4e-7).
- RED: SPEC-RED-15, 10 cases | 9 failed at the fixture gate | 1 vacuous
  pass (L-C7) — matched §6's prediction exactly; audit accepted with
  zero repairs (delegate STOPped correctly on D1 before authoring
  tests; live raw-match probe verified all 4 gate inputs by
  entryPtrRaw).
- GREEN: SPEC-GREEN-15 (fresh session, writer ≠ implementer); 10/10,
  139 assertions, ctest 14/14. Deviations ACCEPTED at lead audit:
  (1) `pool_` member — genuine plan defect: `mgr_->core().get()` dangles
  the temporary unique_ptr; the probe kept it alive in a local, the plan
  text dropped that (D3-class authoring defect, like D1); (2) size_t
  slice offsets vs the probe's i32 (avoids -Wnarrowing); (3) p1row/p2row
  hoisted out of the connection loop and refilled per iteration
  (semantics-equal, avoids N allocations).
- Audit: direct transcription of §4 — guards 1–5 in order, *out written
  only on success, local `FeatureBuffer fb = fbuf_` copy + per-call
  valueBuffer1 zero-fill, exactly-sized Sliceables, ONE batch, BOS only
  via row constants, EOS NodeInfo{EOS,L,L}, loaded_ commit last,
  initFeatures iff patternStatic == nullptr.
- REFACTOR: no structural edit. Header "Re-entrant" comment made
  precise (sequential re-entrancy; one instance not safe for concurrent
  calls — load-time buffers are shared). p1row/p2row symmetry is
  inherent to the two-slot trigram state; extraction would be
  over-abstraction. No parallel abstractions found.
- Close regression firsthand: BUILD-OK; ctest 14/14 (103.31 s).
- En route, own commit 06abf4e: parseFiniteFloat fast-math-proof
  (P-C4 nan regression, caught by the first full post-fast-math ctest).

## Unit 16 — conversion-quality fixes (user-directed) — IN FLIGHT

User directives (2026-12-10): (1) abolish or penalize 和語動詞語幹
stem readings (走:はし, 貼:は); (2) do not assume EOS at end —
conversion segments are usually not sentence-splitted (overrides design
§10's rank-with-EOS); (3) reported garbage candidate "２−３木者の記者"
for きしゃのきしゃ. Investigation in flight
(docs/phase5/INVESTIGATE-eos-stem.md when it lands); remedies decided
from its facts. Sequencing note: IMPLPLAN-17 (engine re-rank) executes
AFTER this unit — removing the finish term from decode ranking makes
its re-sort formula α·rnn_score + β·linear + γ·local exact (its §9
escalation is closed by that change, not by folding EOS into fields).
