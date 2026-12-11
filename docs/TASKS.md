# Task Ledger — eternitype

Requirements: `/workspace/design.md` (実装指示書 v0.1).
MVP = Phase 4 per design §21. Phases 0–4 are the committed scope; 5–8 follow if feasible.

Legend: `[ ]` todo · `[~]` in progress · `[x]` done · `[!]` blocked (see CONSULTATION.md)
Per-unit cycle records live in `docs/phase*/WALKTHROUGH.md`, not here.

## Phase 0 — Juman++ internal investigation (§5)
- [x] Environment setup; pin Juman++ v2.0.0-rc4 (source + model) → third_party/jumanpp
- [x] Investigations A–E (model format, dictionary access, RNN internals, linear features, stock build/runtime) — docs/phase0/REPORT-{A..E}.md
- [x] Synthesis report — docs/PHASE0_REPORT.md (deliverable §22; modification scope = 0 upstream feature-code changes)

## Phase 1 — Reading index (§6, §7)
- [x] jpp add_subdirectory integration + validated patch artifact (docs/patches/)
- [x] Unit 1: normalizer (§7)
- [x] Unit 2: MorphemeDictionary enumeration (§6.1)
- [x] Unit 3: ReadingIndex trie + prefix/exact search (§6.2)
- [x] Unit 4: index serialization + cache identity (§6.2)

## Phase 2 — RNN adapter (§9)
- [x] Unit 5: RnnScorer::load + buildVocabMap
- [x] Unit 6: state/step/finish + resolveUnknownId
- [x] Unit 7: §17.2 score-compat gate vs stock (MANDATORY) — bit-exact, satisfied

## Phase 3 — Constrained search (§8, §10, §11)
- [x] Unit 8: ExactReadingConstraint (§8)
- [x] Unit 9: beam decoder over input positions (§10, §17.3 oracle folded into tests)
- [x] Unit 10: production adapters (scorer/surfaces over live components)
- [x] Unit 11: unknown-word fallback + configurable penalty (§11; C-4 resolved as composite constraint)

## Phase 4 — N-best + CLI (§13, §14) → MVP — COMPLETE 2026-12-10
- [x] §9 memoization/perf measurement — docs/phase4/PERF_MEASUREMENT.md (batching bit-exact, 3.5×; widen multiplier identified)
- [x] Unit 12: perf — batched step seam (RnnScorer::stepBatch + default DecoderScorer::stepBatch + ProductionScorer override + BeamDecoder per-position batching) + widen stop-rule — plan docs/phase4/IMPLPLAN-12-batched-step.md; F5 post numbers in docs/phase4/PERF_MEASUREMENT.md (§17.4 short inputs ≤36 ms)
- [x] Unit 13: ConversionEngine public API (§13) + §17.4 conversion tests — IMPLPLAN-13; 17/17 green, ctest 12/12; cycle in docs/phase4/WALKTHROUGH.md
- [x] Unit 14: CLI eternitype (§14) + engine-only RSS script — IMPLPLAN-14; 13/13 green, ctest 13/13; peak RSS 545.5 MB (PERF_MEASUREMENT §F6)

## Phase 5 — Linear model integration (§12)
- [x] Unit 15: LinearScorer adapter + §17.2-style live gate — IMPLPLAN-15; 10/10 (139 assertions), ctest 14/14; fast-math CLI parse regression fixed en route (commit 06abf4e)
- [x] Unit 16: conversion-quality fixes (user-directed 2026-12-10): EOS-free segment ranking (35e87ef); verb-stem S_local penalty, default 3.0 (dd5ab16); bad-reading record exclusion R1k|R2|R3|F4a|F4b (84,735 records)
- [x] Unit 17: engine-layer Phase-A re-rank wiring (§12; β≠0 re-rank via LinearScorer, β=0 skip) — IMPLPLAN-17 + §9a/§9b; RED 27|25|2 exact, GREEN 27/27, ctest 14/14
- [x] Unit 18: 1-mora unknown S_local surcharge ×kOneMoraUnknownFactor=2.0 (user m1591) — IMPLPLAN-18; RED exact (exits 3/4/1), GREEN one-line localScoreFor change, ctest 14/14
- [x] Unit 19: A/B/C model comparison harness (§18) — scripts/eval_{gold,common,accuracy,perf}.py + docs/phase5/eval/*; CLI JSON normalized/readings fields; 168 accuracy entries (A 0.00 / C 0.14 / C-stock 0.29 Top-1), 24 perf rows, RSS 541 MB baseline
- [x] Unit 20: measured defaults (C-stock alpha=0.0176/beta=1.0 via kStockRnnWeight) + per-position beam diversity caps (surface 2, segmentation 8, fill-pass keeps §17.3 exactness) — IMPLPLAN-20; ctest 14/14
- [ ] Phase B: incremental search-time features (if feasible)

## Phase 6 — Context (§15)
- [x] Unit 21: closed-set conjugation-form penalties (top-100 lexemes; verdicts 2/4/10, licence bigrams, host restrictions) — IMPLPLAN-21; ctest 15/15; eval delta: A top1 0.00→0.14, C 0.14→0.29, C-stock 0.29 (docs/phase5/eval/post21)
- [ ] ConversionSession: commit-driven state carryover, EOS handling

## Phase 7 — Prediction (§16.1)
- [ ] PrefixReadingConstraint with generation limits

## Phase 8 — Error correction (§16.2)
- [ ] FuzzyReadingConstraint with edit-distance state + penalties

## Cross-cutting
- [x] Evaluation scripts (§18): scripts/eval_{gold,common,accuracy,perf}.py — docs/phase5/eval/
- [x] Benchmark scripts (§19): scripts/eval_perf.py + scripts/measure_rss.sh
- [x] README with build/run instructions (§22) — commit 66f679a
- [x] License record (§22) — Apache-2.0 (0dd2315, corrected attribution)
