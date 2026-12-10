# IMPLPLAN-6: RnnScorer step / finish / resolveUnknownId (design §9 + §11 unknowns)

Unit 6 of Phase 2. Predecessor: Unit 5 (load + buildVocabMap) — `src/scorer/rnn_scorer.cpp`
currently has honest stubs for the four methods this unit implements.
VERIFIED REFERENCE: `docs/phase2/probes/probe5.cpp` Part 4 (lines ~166–177 BOS,
~280–399 step/finish) — the chain matched the stock binary **diff=0 to 8 digits**
on every node + EOS, known and unknown. The implementation adapts those lines.

## §1 Objective

Implement the §9 scoring mechanics over the Unit-5-loaded RnnData:
- `initialState()` — BOS state.
- `step(from, in)` — non-destructive one-morpheme scoring + state advance
  (unknown-id exception per §11 / stock `rnn_scorer_gbeam.cc:236-242`).
- `finish(from)` — EOS score.
- `resolveUnknownId(surface)` — §11 runtime-unknown vocab resolution
  (stock unk-node key shape; unkIndex trie; miss → unkId).

## §2 Settled decisions & caller contracts

1. **Unloaded contract** (frozen header comments): all four methods are callable on a
   default-constructed (not loaded) scorer and return the empty/zero/sentinel values
   the Unit-5 stubs already return: `initialState()` → `{hidden={}, lastId=0}`,
   `step` → `{score=0, state={}}`, `finish` → `0`, `resolveUnknownId` → `-1`
   (valid ids are ≥ 0).
2. **ctxLen formula**: `ctxLen = maxentOrder − 1`, floored at 1
   (probe line 333/380: `maxentCtx > 0 ? maxentCtx : 1`). For this model
   maxentOrder=3 → ctxLen=2. Compute once at load; store in RnnData.
3. **maxent context shape**: the stock inference maxent fills ALL ctxLen slots with
   the SAME immediate previous id (`gatherPrevStateIds`, rnn_scorer_gbeam.cc:171-188)
   — replicated by `ctxIds = [from.lastId] × ctxLen`. RnnState = {hidden, lastId}
   therefore suffices for exact replication.
4. **Non-destructiveness**: `applyParallel`/`computeNewParCtx` are const and never
   write into input rows (probe-verified via memcmp, lines 322/363). The by-value
   signature makes step aliasing-free. No local renormalization, no sign flip,
   no length normalization (design §9; probe: raw score compared as-is).
5. **Unknown-id exception** (stock `rnn_scorer_gbeam.cc:236-242`): when
   `in.rnnId == unkId()` the NCE value is DISCARDED;
   `score = cfg.unkConstantTerm + cfg.unkLengthPenalty × in.numCodepoints`;
   the state STILL advances via `embeddings.row(unkId)`; `lastId' = unkId`.
6. **EOS id 0**: `finish` = the known-id scoring path with rightIds={0} and
   nceEmbeddings.row(0), WITHOUT a state advance (terminal). BOS reuses id 0
   (`lastId = 0`, embeddings.row(0) for BOS state construction).
7. **Defensive row guard** (stock-faithful, probe lines 342/355):
   row lookups use `row(id < 0 ? 0 : id)`. Caller contract says ids ≥ 0;
   the guard replicates stock's `id −1 → row 0` fallback. No error path.
8. **resolveUnknownId key shape** (stock unk-node reprOf, probe lines 289-297 +
   probe7 feature rows): iterate `hdr.fields` **in order**; the baseform slot
   (negative marker in real unk rows) → `addString(surface)`; the remaining
   fields → `addInt(posUnknownPtr)`. For this model fields = {5(baseform), 1(pos)}
   → key = surface bytes + varint(1) + varint(posUnknownPtr).
   NO speculative generality beyond the jumandic shape (rnnFieldNames()
   == {"baseform","pos"} is a model precondition, project targets jumandic only).
9. **posUnknownPtr is looked up programmatically, NEVER hardcoded**: at load(),
   walk the pos column string storage (`env->coreHolder()->dic()`
   → `fieldByName("pos")->strings` → `impl::StringStorageTraversal`) and store the
   position whose string is "未定義語" (12 bytes — CORRECTED, see §5.1: an
   earlier revision of this plan said "未知語", which does NOT occur in the
   pos column of this model; 未定義語 is the actual pos label for unknown
   words, and its position 24 matches probe7's stock unk-node pos feature).
   Verified value for this model: 24 (probe7 unk-node pos feature +
   lead probe_u6pos enumeration).
   Lookup failure (no pos field / no 未定義語) → load returns InvalidState with a
   clear message. This is a NARROW addition to load(); Unit-5 behavior otherwise
   unchanged (Unit-5 tests must stay 12/12).
10. **Unobservability note (honesty)**: on this model unkIndex NEVER hits
    (probe6/7: 44 surfaces × pos variants → 0 hits), so resolveUnknownId's
    pos-part of the key is NOT behaviorally observable — every runtime surface
    resolves to unkId (11). Tests assert the miss→unkId OUTCOME; the faithful
    key construction is correctness-by-construction, provenance probe7.
11. **resolveUnknownId does NOT normalize** (frozen header comment): caller passes
    raw surface bytes; §7 normalization is the caller's (engine's) job.
12. **Determinism**: all four methods are pure functions of (RnnData, args);
    repeated calls return bit-identical results; `from` is never modified.

## §3 Public API (FROZEN — include/jumanpp_ime/rnn_scorer.h; do not edit)

```cpp
RnnState initialState() const;                                   // {hidden(96), lastId=0}
RnnStepResult step(const RnnState& from, const RnnStepInput& in) const;
float finish(const RnnState& from) const;
int32_t resolveUnknownId(StringPiece surface) const;
// getters already implemented in Unit 5: layerSize/vocabSize/maxentOrder/
// unkId/nceConstant/nceBias/unkConstantTerm/unkLengthPenalty/eosSymbol/
// unkSymbol/rnnFieldNames
```

## §4 Algorithms (adapt probe5 verbatim; adjust to actual RnnData member names)

- `initialState()` (probe lines 166-177): ctx = zeros(L) as {ArraySlice, L, 1};
  emb0 = `embeddings.row(0)` as {row, L, 1}; out = bos buffer;
  `ParallelContextData pcd{ctx, emb0, out}; rnn.computeNewParCtx(&pcd);`
  → `{hidden=bos, lastId=0}`.
- `step(from, in)`:
  - id = in.rnnId; if id == unkId → exception score (§2.5);
    else (probe lines 331-348): ctxIds = [from.lastId] × ctxLen;
    `ParallelStepData{ ConstSliceable<i32>{ctxIds, ctxLen, 1},
                      ArraySlice<i32>{&id, 1},
                      ConstSliceable<float>{from.hidden, L, 1},
                      ConstSliceable<float>{nceEmbeddings.row(max(0,id)), L, 1},
                      MutableArraySlice<float>{&score, 1} }`
    → `rnn.applyParallel(&psd)` (score NOT negated).
  - state update (probe lines 350-361, ALWAYS, incl. unkId):
    `ParallelContextData{ {from.hidden, L, 1}, {embeddings.row(max(0,id)), L, 1}, out }`
    → `computeNewParCtx` → next.hidden; next.lastId = id.
  - return `{score, next}`.
- `finish(from)` (probe lines 377-394): same as step's scoring path with
  rightIds={0}, nceEmbeddings.row(0), NO state update → return score.
- `resolveUnknownId(surface)` (probe lines 289-297 + §2.8/§2.9):
  `core::analysis::rnn::RnnReprBuilder bldr;`
  for fld in hdr.fields (order!): baseform slot → `bldr.addString(surface)`;
  other slots → `bldr.addInt(posUnknownPtr)`.
  `unkIdx.traversal().step(bldr.repr())` == `core::dic::TraverseStatus::Ok`
  → `.value()`; else → `unkId()`.
- `load()` addition (§2.9): after existing Unit-5 parsing, resolve and store
  `posUnknownPtr` via the pos-column StringStorageTraversal
  (`field->strings` → `impl::StringStorageTraversal trav{...}; while
  (trav.next(&sp)) { if (sp == "未定義語")
  posUnknownPtr = trav.position(); }`). Missing → `InvalidState`.
  Reference: Unit-2's enumeration code in src/dictionary/morphemes.cpp uses the
  same traversal API.

## §5 Verified ground truth (probe5/7 firsthand; do NOT re-probe)

| Item | Value |
|---|---|
| layerSize L | 96 |
| maxentOrder / ctxLen | 3 / 2 |
| unkId | 11 |
| BOS hidden first-3 | 0.191751, 0.151541, 0.295400 |
| step chain ids (きょうはいしゃにいく) | 4104, 5, 59415, 4, 581 |
| chain scores (default cfg) | −5.1157427, 0.86072397, −15.420717, −0.39882088, −5.0748315 |
| finish after chain (EOS) | −3.7481403 |
| unk step {11, cps=9} default cfg | −29.844357 (= −3.4748116 + (−2.9299495)×9) |
| finish after unk | −2.6697848 |
| override cfg {nceBias=−7.5, unkConstantTerm=−1.25, unkLengthPenalty=−0.5}: step{11,4} | −3.25f EXACT |
| resolveUnknownId: all runtime surfaces | 11 (unkIndex 0 hits on this model) |
| posUnknownPtr ("未定義語" pos-column position) | 24 (implementation detail; not API-observable) |
| numCodepoints for known ids | ignored (exception path only) |

All float pins are f32 printed to 8 (score) / 6 (BOS) digits; assert with
`Catch::Detail::Approx(...).epsilon(1e-4)` (relative), except the exact-f32
pins (C8) which use `==`.

## §5.1 Provenance correction record (lead, after GREEN)

The original §2.9 specified the pos-column lookup literal as "未知語". That
was a lead authoring error: 未知語 never occurs in the pos column of this
model (it is the unk node's BASEFORM label, 未知語:\<script class\>, visible in
stock output). The pos-column label for unknown words is 未定義語, at position
24 — the same value probe7 pinned from the stock unk-node pos feature. The
GREEN delegate hit the literal, verified it empirically (pos column
enumeration: 16 values, 24 = 未定義語), and used 未定義語 without altering the
pinned value or any key/score construction; the lead re-verified firsthand
(probe_u6pos: 未定義語@24, 未知語 absent, exit 0). Plan corrected in §2.9/§4/§5.
Note for future readers: the posUnknownPtr VALUE (24) is the observable,
provenance-backed fact; the string is just the lookup key for that value.
The value itself is behaviorally unobservable in tests on this model
(unkIndex never hits, so resolveUnknownId always returns unkId regardless) —
faithfulness of the key construction rests on probe6/7 provenance and the
programmatic lookup, not on test outcomes.

## §6 Test matrix C1–C12 (tests/rnn_step_test.cpp, NEW file + ime_rnn_step_test)

Fixture: lazy shared — one `core::JumanppEnv` (loadModel(JUMANPP_IME_TEST_MODEL)),
one default-cfg `RnnScorer` (load), one override-cfg scorer
({−7.5, −1.25, −0.5}) — NO dic/buildVocabMap needed (ids pinned directly).
Per-case `REQUIRE(fx.loadOk)` / `REQUIRE(fx.overrideOk)` preconditions
(Unit-5 precedent: no stored mapStatus required). C1 uses a local
default-constructed scorer (fixture-free). All cases order-independent.

- **C1 unloaded contract** (LOCAL scorer, no fixture): initialState →
  hidden.empty() && lastId==0; step → score==0 && state.hidden.empty();
  finish → 0; resolveUnknownId("x") == −1.
- **C2 BOS state**: initialState: hidden.size()==96, hidden[0..2] ≈ pins,
  lastId==0.
- **C3 first step**: step(BOS, {4104, 2}): score ≈ −5.1157427,
  state.hidden.size()==96, state.lastId==4104.
- **C4 full chain + EOS**: BOS → {4104,2} → {5,1} → {59415,2} → {4,1} →
  {581,2}: five score pins (§5), then finish ≈ −3.7481403; final
  state.lastId==581.
- **C5 determinism + non-destructiveness**: r1=step(s0,{4104,2}) twice:
  r1.score≈r2.score≈pin; r1.state.hidden == r2.state.hidden (exact vector ==);
  s0 unchanged (s0.hidden == fresh initialState().hidden, s0.lastId==0).
- **C6 numCodepoints ignored for known ids**:
  step(s0,{4104,2}).score == step(s0,{4104,9}).score (exact; identical ops).
- **C7 unk exception default cfg**: step(BOS,{11,9}): score ≈ −29.844357,
  state.hidden.size()==96 (state advanced), state.lastId==11; then
  finish(state) ≈ −2.6697848.
- **C8 override cfg exact**: on override scorer: nceConstant() == −7.5f (cfg
  plumbed), step(BOS,{11,4}).score == −3.25f EXACT, state.hidden.size()==96.
- **C9 resolveUnknownId misses → 11**: surfaces: "ぴぽぱぺぽをよんだ",
  "xyz", "𠮷" (raw UTF-8 bytes), "" (empty) → each == 11.
- **C10 consistency + unkId agreement**: every C9 surface: result == unkId()
  getter and repeated call gives the same value.
- **C11 initialState reproducible**: two calls: identical hidden (exact
  vector ==), size 96, lastId 0.
- **C12 finish deterministic + non-destructive**: build the C4 chain state;
  copy it; f1=finish(state) ≈ −3.7481403; f2=finish(state) == f1 (exact);
  state unchanged (hidden bit-equal to the copy, lastId==581).

## §7 RED protocol

- Skeleton (Lead): tests/rnn_step_test.cpp = include shell only;
  CMake target `ime_rnn_step_test` (test_main + rnn_step_test + rnn_scorer.cpp
  + morphemes.cpp; links jpp_core jpp_jumandic jpp_rnn; NO utf8proc;
  JUMANPP_IME_TEST_MODEL def). Verify: build 0, "No tests ran", ctest 6/6.
- RED delegate edits ONLY tests/rnn_step_test.cpp. Expected honest RED:
  **11 fail (C2–C12) / 1 trivial pass (C1)** — the stubs already satisfy C1
  by contract. ctest 5/6 during honest RED IS BY DESIGN (do NOT add
  WILL_FAIL hacks; Unit-4 precedent). BUILD-OK gate mandatory
  (`cmake --build ... && echo BUILD-OK` — stale-binary false-green guard).
- Report → docs/phase2/Implementation_Notes.RnnStep_RED.md + in-chat counts.
- STOP if any §5 ground truth looks wrong; no silent expectation edits.

## §8 Out of scope (later units)

- Unit 7: §17.2 full-sequence compat gate vs the stock path (JumanppExec,
  fillTop1, raw forPtr scores) over the §17.4 inputs.
- Linear/perceptron scores (Phase 5); §15 session commit (Phase 6).
- RnnState sharing/dedup hooks for beam search (Phase 3 integration; §9
  sharing = byte equality of hidden+lastId — memcmp-friendly by design).
- step() allocation optimization (per-call vectors) — REFACTOR decision
  point after GREEN; correctness first.
- §6.3 rnnMappingFailed metric reconciliation (Phase 3 wiring).
