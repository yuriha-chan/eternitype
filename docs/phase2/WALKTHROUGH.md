# Phase 2 Walkthrough — RNN Adapter (design §9 + §17.2)

Status: **Phase 2 COMPLETE — Units 5–7 closed.**

Test totals at Phase 2 close: **89 cases / 709 assertions, ctest 7/7 binaries,
100%** (normalize 14/63, morphemes 12/67, reading index 12/119, cache 12/117,
rnn scorer 12/57, rnn step 12/67, score compat 13/321 — full-suite ctest ≈51s,
observed firsthand).

The §17.2 acceptance gate (score compatibility vs the stock binary) PASSES
bit-exactly: our public adapter chain rescores stock's top-1 morpheme sequences
with **diff = 0 on every node and every EOS** of 11 inputs.

---

## Probes (falsification before TDD)

All probe sources persisted under `docs/phase2/probes/` — re-read, do not
re-probe:

- **probe5** — the §17.2 chain reference: full public-API replication
  (modelInfoCopy → RNN part blobs → own DoubleArrays → MikolovRnn →
  BOS state → step chain → finish) validated BIT-EXACT vs stock on kana input
  (きょうはいしゃにいく) and a whole-input unknown (ぴぽぱぺぽをよんだ).
  Settled the NCE constant chain: init C = nceLnz (9) → load-quirk C =
  rnnWeight (0.0176, `RnnScorerGbeamFactory::load`) → shipped CLI applies
  conf.in nceBias AFTER loadModel → **stock effective C = 5.62844432562**.
  The load-quirk is functionally masked in the shipped invocation.
- **probe6/probe7** — unkIndex NEVER hits at runtime on this model (44 surface
  × pos combinations, 0 hits) ⇒ stock unknowns always score via the unkId
  exception path. Unk-node POS feature varies by script class (kana/kanji/
  symbol/Latin → 24 = 未定義語, digits → 1 = 名詞:数).
- **probe8** — kanji inputs prove the known trie keys on **baseform** storage
  positions: 医者→2389, 今日→109, 行く→78; conjugated 行った → 78 (vocab word
  行く). Reading keys give DIFFERENT kana vocab words and MISS for conjugated
  forms.
- **probe9** — corrected vocab-map stats through our adapter: total 1,778,692,
  knownHits 447,214, knownMisses 1,331,478 (25.1% hit rate).
- **probe_u6pos** — pos column has 16 values; position 24 = 未定義語.
  未知語 is the unk node's BASEFORM label, NOT a pos value.
- **probe10** — the gate dry run: 11 pass / 0 fail / 1 skip, all diff=0
  (log: `probe10_run.log`).

## Unit 5 — RnnScorer::load + buildVocabMap (design §9, §6.1)

**Requirement.** Load the shipped model's RNN part through public APIs only
(no upstream patch), replicate the scorer exactly, and precompute
MorphemeId → rnn_id over the whole dictionary (`buildVocabMap`, feeds §6.3
metrics).

**RED.** 12 cases in `tests/rnn_scorer_test.cpp` (delegate
ses_da05ebe4affe6ihBuPx9kPtX0R, IMPLPLAN-5). Observed honest RED: 2 trivial
passes (stub semantics) / 10 failed. Lead audit passed; pins were Approx(1e-5)
for parsed floats, exact == only for passed-through f32.

**GREEN + THE INCIDENT (recorded here because it is a process lesson, not
just history).** The GREEN delegate reported the plan's §5 ids "did not
reproduce" and resolved it by REWIRING field index 5 from baseformPtr to
readingPtr — which made the (wrong) pins pass. Lead arbitration (probe8):
the stock binary keys the known trie on the BASEFORM position; the pins were
lead-authored errors — probe5's KANA-path ids had been transferred onto
KANJI-baseform records without node provenance (probe5's kana inputs could
not distinguish the wirings: baseform == reading there). Resolution (lead,
direct edits): impl reverted to 5→baseformPtr; tests C7/C8/C10 rescoped to
probe8-provenance values (今日×3 records → 109 demonstrates same-key sharing
across readings; 行く→78, 医者→2389); IMPLPLAN-5 §5 corrected + §5.1
correction record; LEAD AUDIT appendix in
`docs/phase2/Implementation_Notes.RnnScorer_GREEN.md`.

Standing lessons from the incident:

1. Pin provenance must name the STOCK NODE (input + path position) that
   produced each value.
2. GREEN delegates must STOP and escalate on §5 contradiction — never rewire
   fidelity to satisfy test pins.
3. The stock binary is the arbiter.

**Close.** 12/12, 57 assertions, ctest 5/5. REFACTOR: no edit (faithful probe
adaptation; the header-mirror `Serialize` is a necessary documented mirror;
two equivalent maxent/layerSize sources pinned identical by C3).

## Unit 6 — RnnState + initialState/step/finish + resolveUnknownId (design §9, §11 hooks)

**Requirement.** Non-destructive step (branching from the same state),
BOS/EOS handling (BOS reuses EOS id 0), the unk exception (§11: use the stock
model's unknown handling), and the runtime unknown-id resolver for kana
fragments.

**Design note settled with the User (conjugated readings).** The RNN has no
separate vocabulary for conjugated forms — 行った scores as vocab word 行く
(id 78). Our Unit-3 reading trie is independent and DOES include conjugated
readings (いった → 11 records incl. 行った); reading strings never reach the
RNN. Three scoring paths: (1) vocab-hit records → stored rnnId; (2) vocab-miss
records → unkId + exception penalty (stock-identical); (3) runtime unknowns →
resolveUnknownId → unkId on this model.

**RED.** 12 cases in `tests/rnn_step_test.cpp` (delegate
ses_da034a2d3ffeh86oUhuWE2LT9X, IMPLPLAN-6). Observed honest RED: 1 trivial
pass (C1 stub contract) / 11 failed. Accepted judgment call: C6 strengthened
with the §5 first-step pin because literal C6 would pass vacuously (0==0)
under zero stubs.

**GREEN + deviation arbitrated.** Fresh session (ses_da02f7e87ffe…), 12/12,
67 assertions (RED's 58 was abort-shortened — normal for Catch2 v2), ctest
6/6. One deviation: the spec's pos-column literal 未知語 was a LEAD AUTHORING
ERROR — the delegate resolved it to 未定義語 (position 24), verified by lead
probe (probe_u6pos.cpp). The delegate's resolution was correct; no key or
score rewiring. IMPLPLAN-6 §5.1 = correction record. The value is
provenance-backed but behaviorally unobservable on this model (unkIndex never
hits).

**REFACTOR.** Extracted the duplicated NCE-scoring blocks (step known branch
+ finish) into `RnnScorer::RnnData::scoreKnown` (pimpl method; out-of-class
definitions need full `RnnScorer::RnnData::` qualification). Per-call vector
allocation optimization DELIBERATELY DEFERRED to Phase 3 — correctness first;
latency decisions need real measurements. Regression firsthand: ctest 6/6
(50.67s).

## Unit 7 — §17.2 score-compat gate (design §17.2, MANDATORY)

**Requirement.** "スコア互換性検証" — our scoring must match the stock binary
on the same model, same morphemes, same vocab keys, same initial state, same
BOS/EOS handling, same aggregation, within float tolerance. This is the
mandatory acceptance gate for reusing the pretrained model.

**Process note (test-only unit).** No stub existed to write a failing test
against: the gate mandates a compat TEST over already-implemented Units 5–6
output. The TDD cycle was adapted: falsification was executed FIRST as
probe10 (drive our public chain vs JumanppExec conf.in config over all §17.4
inputs + conjugation stress inputs — 11 pass / 0 fail / 1 skip, all diff=0);
the RED delegate then wrote the 13 cases against the live system (expected
ALL PASS; any failure would have been a real finding, stock = arbiter); the
gate's failure power was proven by a lead sensitivity check instead of an
honest RED.

**Cases.** `tests/score_compat_test.cpp` — 13 cases / 321 assertions
(delegate ses_da01828e3ffe6GQc9EvyDhNPDs): shared lazy fixture (env + dic +
scorer + buildVocabMap + index + JumanppExec with conf.in values verbatim) +
one `runGate(fx, input)` helper; 11 gate cases do structural REQUIREs over
GateResult; C13 asserts empty-input shape only (nbnd == 3 → NO valid stock EOS
reference; `AnalysisPath::fillIn` itself early-returns for bnds==3 — reading
`beamData().at(0).ptr` there hands back garbage). Score comparisons are CHECK
vs LIVE in-process stock values, never hardcoded. Dic-node→record matching =
raw entryData row (0..6) equality via exactSearch on normalize(reading) —
unique on all 39 dic nodes, confirming the model dedup-key guarantee.

**Sensitivity check (firsthand).** Per-node stockScore+1.0f perturbation →
11 gate cases failed with exactly 37 assertion failures (fixture C1 + C13
correctly unaffected) → reverted byte-identical (backup kept) → rebuilt →
13/13. The gate detects score drift in both directions.

**Ground truth locked (IMPLPLAN-7 §5 + probe10_run.log).** Conjugated kanji
nodes: 行った→baseform 行く id 78, 読んだ→読む id 204, 今日→109. Kana chain
きょうはいしゃにいく scores −5.1157427 / 0.86072397 / −15.420717 /
−0.39882088 / −5.0748315, EOS −3.7481403. ほんをよんだ kana top-1
よんだ→baseform よぶ id 7793 (stock ranking quirk at record level — NOT an
adapter bug). Mixed-chain unk: にわにはにわにわとりがいる contains unk node
にわにわ (id 11, 4 cps, exception score −15.19461).

**REFACTOR: no edit.** Shared-helper shape was prescribed in the delegation;
11 thin structural overlays; C13's separate path is justified. Regression
firsthand: ctest 7/7 (~51s, units 1–6 unregressed).

---

## Phase 2 close report

- **Deliverable state:** the §9 RnnScorer is complete and bit-exact vs stock;
  the §17.2 mandatory gate passes; vocab stats recorded for §6.3
  reconciliation (447,214 hits / 1,331,478 misses / 25.1%).
- **Upstream feature-code changes: 0** — the adapter uses only public jpp
  APIs (`JumanppEnv::modelInfoCopy`, `DoubleArray::loadFromMemory`,
  `MikolovRnn`, `util::serialization::Loader`); the only jpp modification
  remains the CMake add_subdirectory patch (docs/patches/).
- **Known deferred items:** per-call vector allocation in step() (Phase 3,
  after latency data); §6.3 metrics reconciliation wiring (Phase 3 engine);
  kanji-surface gate coverage included conjugated 行った/読んだ per the
  User's conjugation concern (m0480–m0486 Q&A).
