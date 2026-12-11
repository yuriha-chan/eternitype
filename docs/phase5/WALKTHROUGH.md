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

## Unit 16 — conversion-quality fixes (user-directed) — COMPLETE 2026-12-10

Three staged TDD cycles, all committed: Stage A EOS-free decode (`35e87ef`),
Stage B verb-stem S_local penalty (`dd5ab16`), Stage C bad-reading exclusion
(this commit). Cycle records: `Implementation_Notes.Quality{A,B,C}_{RED,GREEN}.md`;
binding plan `IMPLPLAN-16-quality-fixes.md` (§C.9 correction records).

- **Stage A** — decode() drops the finish term from end-position ranking
  (finish seam intact for direct callers); α·rnn + β·linear + γ·local ==
  Candidate.score exactly. 13 rescoped cases, RED per-case arithmetic matched.
- **Stage B** — `StemRule{pos=動詞, conjForm=語幹}` resolved programmatically
  at load; `ProductionScorer::localScoreFor` applies −stem_penalty (step +
  stepBatch); default 3.0. Grounding: probe_stemdist showed the plan's
  literal universal-flip formula (`max(stem) − min(all noun-class)`) is
  tail-dominated (`派施` −22.56 class) — lead arbitration: the meaningful
  criterion is the complaint class (はし: required 0.974, covered 3×); a
  flip-all default would demote desired mid-verb fragments (おも→思) below
  junk nouns. User confirmed 3.0 (m1433).
- **Stage C** — BadReadingFilter (union R1k|R2|R3|F4a|F4b) skips flagged
  records at ReadingIndex::build (stay in the dictionary; counted in
  metrics.badReadingFiltered); cache payload v2 + framing v2 +
  identity.filterVersion. Latin predicate per user refinement (m1424
  directive → m1459 verdicts → m1465 confirmation): F4a single-letter
  shorthands + F4b autogen-Latin surfaces excluded; hand-curated Latin
  (ASEAN/NAFTA/ｋＨｚ) KEPT — separator is provenance (自動獲得 marker),
  not lexical shape (NAFTA kept with no ナフタ; ELLE excluded despite エル).
  Morpheme gains `autogenMarker` captured at load (features kv-list,
  kAutogenMarkerKey constant).
- STOP records (both delegates kept pins honest): (1) R-B2/Ｐｉ:ぴ —
  autogen Latin → flagged, moved to R-B1 by the lead; Ｔｈｅ．．．:ザ
  correctly kept (U+FF0E ⇒ not Latin-only). (2) Count pins were the probe's
  F4-only numbers — full union = 84,735 flags / 1,068,847 distinct readings
  (base ∪ F4 disjoint; ももミンツ sole-record removal); lead corrected
  test pins + §C. Both fixes observed behind BUILD-OK gates.
- Final gates firsthand: reading_index 16/187, cache 15/162,
  score_compat 13/321, ctest 14/14 (127.84 s). Smokes: きしゃのきしゃ top-3
  記者の記者/き者の記者/来者の記者 with 0 ２−３木 candidates; はし top-1 橋.
- Deferred/accepted: RF4a/RF4b collateral (unit-suffix single letters,
  autogen Latin beyond cited verdicts) documented in refine report §7 —
  user may revisit; bracket-decoration class (Ｔｈｅ．．．-shaped entries
  outside all rules) noted for a future filterVersion bump if ever wanted.

## Unit 17 — engine Phase-A re-rank (§12) — COMPLETE 2026-12-10

Design-verbatim post-generation re-rank: decode's fixed n-best is rescored
through LinearScorer (morpheme sequences held FIXED; surfaces are never re-fed
to stock jumanpp). Documents: IMPLPLAN-17 (§9a pre-RED + §9b post-GREEN
corrections), SPEC-RED-17, SPEC-GREEN-17, Implementation_Notes.Rerank_{RED,GREEN}.

- Skeleton (lead): engine.h `linear_` member; `LinearScorer::load` in engine
  load directly after buildVocabMap; linear_scorer.cpp added to the engine,
  binary, and cli-test targets. BUILD-OK + full ctest 14/14 at skeleton.
- RED (fresh Senior-Programmer): E-C18..E-C25 added to tests/engine_test.cpp;
  observed 27 | 25 | 2, exit 2 — exactly the §6.2 prediction (E-C19
  linear_score != 0; E-C21 relay inequality). Lead audit: zero repairs
  (REQUIRE-in-loop exit-count discipline, expectedScore helper, lazy
  DirectLinearFixture, live relays with no pins — all accepted).
- GREEN (fresh Senior-Programmer, writer ≠ implementer): §4.2 transcription in
  src/engine/engine.cc — β=0 early return; per-candidate scoreSequence for
  all-dictionary candidates (un-scorable ⇒ 0, candidate stays); left-to-right
  score recompute; std::stable_sort score-descending, ties keep decode order.
- Lead arbitration (§9b): the empty-input candidate. IMPLPLAN-17 §2.3/D-a pins
  "each candidate" scored (L-C8: BOS→EOS scorable); SPEC-GREEN §4.2 said
  "non-empty" — lead authoring defect. GREEN implemented the SPEC's skip; the
  lead fixed engine.cc directly (allDictionary init true; empty candidate flows
  through scoreSequence("", {})), re-verified 27/27 (1320 assertions), recorded
  in §9b + GREEN notes addendum. No other refactor needed (transcription-level).
- Final gates firsthand: full ctest 14/14 (130.88 s); smokes: --linear-weight
  0.5 JSON top-1 今日は医者に行く score −6.00992 = rnn −7.46355 +
  0.5·2.90727, linear_score relayed 2.90727; plain A-config output unchanged.

## Unit 18 — 1-mora unknown S_local surcharge (user m1591) — COMPLETE 2026-12-10

Cost-formula plan A: synthetic (1-cp fragment) unknowns now carry
local_score = −unknownPenalty × kOneMoraUnknownFactor (= 2.0f, named constant
in adapters.h; NOT a config knob; --unknown-penalty still scales the family).
Effective 1-cp unknown step ≈ −12.40 vs dictionary median −9.15 — pricier than
any typical dictionary step, still available as the deadlock-breaker.
Documents: IMPLPLAN-18 (+§9 supersession record for the old pricing text),
Implementation_Notes.UnknownMora_{RED,GREEN}.

- Lead audit of the delegate-drafted plan: decision-faithful; all four pin
  sites (adapters A-C13/A-C17, unknown U-C4/U-C6, engine E-C12) verified
  verbatim in code before skeleton.
- Skeleton (lead): kOneMoraUnknownFactor + header comment refresh only;
  BUILD-OK + full ctest 14/14 (behavior-neutral gate).
- RED (fresh delegate): exact §6 prediction — adapters 17|15|2 exit 3,
  unknown 12|10|2 exit 4, engine 27|26|1 exit 1; all discrimination checks
  passed; only the three test files touched.
- GREEN (fresh delegate): one-line localScoreFor change + stale comment
  refresh; adapters 1049 / unknown 400 / engine 1326 assertions all green;
  full ctest 14/14 (129.85 s).
- Lead REFACTOR: no edit — grep confirms no stale −unknownPenalty formula
  claims remain in src/include comments (single helper = single edit site,
  per the Unit-16 consolidation).
- Smoke firsthand: ۶۶۶ (no-match) → 1 candidate, 3 synthetic fragments,
  local_score −18.0 = 3×(−3.0×2.0), score −37.2143 = −19.2143 + −18.0.

## Unit 19 — §18 evaluation harness (accuracy + performance) — COMPLETE 2026-12-11

Deliverable scripts (plan: IMPLPLAN-19; §9 amendment record):
`scripts/eval_gold.py` (gold parser), `scripts/eval_common.py` (shared runner
over the CLI's stdin JSONL mode), `scripts/eval_accuracy.py`,
`scripts/eval_perf.py`. Artifacts under docs/phase5/eval/: accuracy.{json,csv,md}
(schema eternitype.eval.accuracy.v1) and perf.{json,csv,md}
(eternitype.eval.perf.v1). The harness REPORTS; it never recommends (§8).

- Gold parser (audited): variants derive only from the gold file's own
  annotations — "X or Y" alternatives and "# surface form selection:" lists;
  "# vocab" items and ・-tails are never accepted. Gate totals: 7 inputs,
  7 evaluable, 11 accepted variants (8 data + 3 derived).
- Constraint-check baseline amendment (§9): the plan compared candidate
  readings to a "NFKC-normalized input", which Python cannot produce (kata→hira
  is our pipeline, not NFKC). CLI JSON now emits top-level "normalized"
  (= toUtf8(normalize(input))) and per-candidate "readings", both modes, always;
  tests/cli_test.cpp asserts their presence and count. Violations stayed 0 on
  every one of the 168 entries.
- Accuracy sweep: 4 configs (A=α1β0, B=α0β1, C=α1β1, C-stock=α0.0176β1) ×
  beams 8..256 × 7 sentences; nbest 10 plus an oracle pass at nbest 1000.
  Self-test (wrong-gold temp copy) verified the metric path. All invariants
  pass (top1≤top5≤top10≤oracle, top10⊆oracle, gold_missing==0).
- Perf sweep: 24 rows × 7 sentences, warm latency via stdin with warmup 2 and
  repeats 5; single-shot longest input for process wall / peak RSS / CPU.
  process_wall 6.9–9.5 s vs warm means 16–2936 ms (load never leaks into the
  warm span); peak RSS 541 MB baseline, 702–741 MB on the beam-128/256 widen
  rows; measure_rss.sh independently reproduced 541.5 MB / 7114.7 ms.

Measured §18 results (recorded, not acted upon): A Top-1 0.00 (0.14 at beam
256), C 0.14, C-stock 0.29 (0.43 at beam 256); oracle 0.43–0.57 for A/C/C-stock.
B (linear-only) collapses (oracle 0.00–0.14): the perceptron cannot rank OUR
kana-constrained candidate space even though it ranks stock's lattice well.
Inputs 3/4/5 are oracle_miss at nearly all settings — the known dictionary
coverage ceiling, not ranking failures. Input 2's gold appears only at beam 256
(search pruning; diagnosed in the beam investigation). Perf coverage gap
recorded: none of the seven inputs is ≤10 cp, so the 50 ms short-sentence
target is not exercised; at default settings the starved-input widen path puts
inputs 4/5 over the 200 ms long-sentence target.

## Unit 20 — measured defaults + beam diversity (IMPLPLAN-20) — COMPLETE 2026-12-11

User decisions (question tool, 2026-12-11): engine/CLI defaults = C-stock
(alpha 0.0176, beta 1.0, gamma 1.0); beam diversity = BOTH caps (exact-surface
and reading-segmentation).

Stage A (commit 8b4bc25): ConversionOptions defaults now use the named
constant kStockRnnWeight (the model's own --feature-weight-rnn). RED observed
in the CLI default case (1.0 vs 0.0176, 0.0 vs 1.0); decoder cases now set
alpha explicitly so their literal arithmetic stays independent of the
production defaults; E-C18 rescoped to "beta 0 skips the re-rank; defaults are
C-stock"; README flag table updated. Full ctest 14/14.

Stage B: per-position survivor selection in src/decoder/beam_decoder.cpp.
Hypotheses carry two FNV-1a rollups (surface prefix, boundary sequence);
the incoming pool for a position is sorted best-first and accepted greedily
under kSurfaceDiversityCap = 2 and kSegmentationDiversityCap = 8, then the
remaining slots are filled best-first (the caps never shrink the beam). The
fill pass is load-bearing: it keeps the §17.3 large-width exhaustive
equivalence intact (12 same-segmentation distinct-surface chains at width 512
must all survive). Tie-break is unchanged (total DESC, id ASC).

- RED: D-C21 (surface cap) and D-C22 (segmentation cap) written as public-API
  observables; both must fail against the bounded-heap decoder. First drafts
  were rescued by widen-on-starvation (D-C21) and by nbest > width (D-C22) —
  the final universes make the rival survive only because of the cap: 30
  same-surface chains vs one rival at width 3/nbest 2, and nine
  same-segmentation chains vs one rival at width 9/nbest 9.
- GREEN: one runSearch rewrite; an existing §17.3 case (Unit9 case 12, beam
  512 vs exhaustive) initially failed under unconditional caps — fixed by the
  fill pass, which is the design correction recorded above.
- D-C23 (diversity-rich universe unaffected) stays green before and after.
- REFACTOR (lead): `drain`/`finalPool` renamed to `survivors`/`finalSurvivors`
  (the old name described the removed heap); no other structural change.

Observed after Stage B at defaults (beam 64, no flags):
- くけいせんたくりょういき -> 矩形選択領域 (gold, rank 1)
- いるかがおよぐきれいなうみ -> ten candidates now, gold イルカが泳ぐきれいな海
  present (rank 10); top-1 is still イルカが泳ぐ切れいなう味 (probe_beam's
  saturation defect), and the linear term scores every fragmented variant
  ABOVE the gold suffix (lin -0.71 vs -3.08), so the ordering problem is
  scoring, not beam occupancy — registered as C-5 for the next unit.
