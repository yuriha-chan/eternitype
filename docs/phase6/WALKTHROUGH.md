# Phase 6 — Walkthrough

## Unit 21 — closed-set conjugation-form penalties (2026-12-11)

Plan: `docs/phase6/IMPLPLAN-21-form-legality.md` (§10 RED record, §11 GREEN
record). RED/GREEN delegate specs and notes: `SPEC-{RED,GREEN}-21-*.md`,
`Implementation_Notes.FormLegality_{RED,GREEN}.md`. Data:
`docs/phase5/illegit-forms.{json,md}` → `src/dictionary/form_table_data.cpp`
via `scripts/gen_form_table.py`.

### What the unit adds

The user's requirement was that unnatural form sequences such as the split
`着れい` must not be produced. Measurements (`INVESTIGATE-pair.md`,
`INVESTIGATE-formtable.md`) showed neither model term can supply the rule: the
RNN key is form-blind (`(baseform, pos)`), and the linear term's per-form
separation does not survive chain composition. The chosen mechanism is an
engine-side closed set: 100 conjugatable lexemes (2,488 records) whose cells
carry a verdict — `legit`, `discouraged` (2.0), `suppressed` (4.0), `illegit`
(10.0) — plus per-row licence bigrams and 29 lexeme-level host restrictions
with 632 record attachments.

`FormLegality` (pure lookup over the generated table) is passed to the decoder
together with `DictionaryCells`; the penalty enters the existing γ·local term
per transition, so `Candidate.local_score` is the raw (γ-independent)
accumulation and the pinned op order is untouched. Both constructor arguments
are optional and defaulted; when null the decoder arithmetic is byte-identical
to the pre-unit behaviour, which is why every earlier suite passed unchanged.

### Cycle notes

- Skeleton before RED: frozen public API (`form_legality.h`, decoder ctor args,
  `DictionaryCells`, CMake target `eternitype_form_legality_test`), stubs
  returning legit/zero. Build green, ctest 15/15.
- RED: form_legality 9|2|7, decoder 37|29|8, engine 28|27|1; ctest 12/15.
  Corrections CR-13..CR-16 (vacuous-at-RED cases; live width 512/256;
  bad-candidate selection by record pair; E-Q2's stem record not in the table).
- GREEN: implementation transcribed §4 directly; two frozen expectations were
  unreachable once the penalty was in place, and both were rescoped by the lead
  rather than worked around (CR-17, CR-18 in §11):
  - the live differential presupposed the pathological chain survives; the
    prohibitive host penalty evicts it at expansion, so the live case now
    asserts eviction plus an unpenalised clean gold parse;
  - E-C18's strict `score == expectedScore` identity is an associativity
    artefact that appears only when `local != 0`; it now uses the same 1e-4
    tolerance as E-C19.
- REFACTOR: the `surface()` call feeding `surfaceHash` reuses the value already
  computed for the licence match.

### Observed effect

`いるかがおよぐきれいなうみ` at default settings: the former top-1
`イルカが泳ぐ切れいなう味` no longer appears in the top 10; the pathological
`切れ(63236) → い(58)` chain is absent at every width probed (up to beam 512 /
nbest 2000), while the clean `イルカが泳ぐきれいな海` parse is returned
unpenalised.

Full §18 sweep after the unit (`docs/phase5/eval/post21/`, same 24 rows × 7
sentences; the pre-unit table stays at `docs/phase5/eval/accuracy.*`). Only
input 2 changed in the A/C configs:

| config | Top-1 (beam 8..256) | Top-5 | ranking failures |
|---|---|---|---|
| A (α1 β0) | 0.00 → **0.14** at every beam | 0.43 → 0.57 | 5 → 4 |
| C (α1 β1) | 0.14 → **0.29** at every beam | 0.43 → 0.57 | 4 → 3 |
| C-stock | 0.29 → 0.29 | 0.43 → 0.57 | 3 → 3 |
| B (β1 only) | 0.00 unchanged | 0.14 → 0.00 at beam 64 | 2 → 2 |

- A: input 2's gold moves from rank 6 to rank **1** at every beam
  (`イルカが泳ぐきれいな海`); C: rank 9 → **1**. The unpenalised gold was
  always generated; the pathological chain was holding the top slot.
- C-stock: input 2's gold moves rank 10 → 4–6 (top-5 at beams 8–64 and 256)
  but Top-1 is `イルカがおよぐキレイな海` — with the RNN weight at 0.0176 the
  linear term's preference for kana-copy surfaces decides, the residual
  variant/realisation class already recorded after Unit 20.
- **B at beam 64 (linear-only): input 7's gold leaves the top 10 — a decoder
  n-best truncation artifact, not a penalty on the gold.** Verified with the
  live probe `docs/phase6/probes/probe_b7.cpp` (+ run log): every record of the
  gold chain (`し` / `たが` / `、` / `うまく` / `いか` / `なかった` / `。`) is
  `legit`, `local_score == 0.0`, no host row; the same holds for the
  `うまくいか無かった。` realisation. The cause is structural: in a
  `rnn_weight == 0` config the decoder's own score is `α·rnn + γ·local`, i.e.
  only the local term, because the linear term is added by the engine's
  post-decode re-rank (design §12 Phase A). All unpenalised candidates tie at
  0, so the decoder's `nbest` cut is decided by the morpheme-chain tie-break.
  The form penalties changed which hypotheses survive the width-64 beam, and
  the gold landed at decoder-list position 11 (instrumented copy:
  `width=64 unique=40 … rank=11`), outside the `nbest=10` cut; at the same
  width with `nbest=40` it is returned at engine rank 5, and at beams 128/256
  the row is unchanged. Consequence for reading the harness: β-only numbers
  reflect a score-blind decoder truncation, not linear-ranking quality, and
  should not be used to judge the linear model.

### Gates

- `scripts/gen_form_table.py` → 2488 / 29 / 632 / 144, `--check` exit 0.
- `eternitype_form_legality_test` 9 cases / 3179 assertions, exit 0.
- `eternitype_decoder_test` 37 cases / 274 assertions, exit 0.
- `eternitype_engine_test` 28 cases / 1384 assertions, exit 0.
- Full `ctest` 15/15 (130.21 s), observed firsthand after the last edit.
