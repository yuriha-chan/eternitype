# IMPLPLAN-12 — Batched step seam + widen stop-rule (Unit 12, Phase 4)

Measurement basis: docs/phase4/PERF_MEASUREMENT.md (probe_latency, probe_batch).
Design latitude: §9 (sharing/batching as a performance mechanism), §10.3
(widen is "試みる" — policy latitude), §19 (targets), §23 (scoring stays in the
scorer component; the decoder only consumes the DecoderScorer seam).

## 1. Goal

Cut decode() per-step cost ~3.5× (measured 3.5–3.8 µs → ~1.0 µs/item batched)
and remove the widen starvation multiplier (15× → ≤3×), WITHOUT changing any
observable score (bit-exactness is a hard test obligation — probe_batch proved
it achievable), so §19 targets pass on the §17.4 set (projected table in
PERF_MEASUREMENT.md).

## 2. Settled contracts (no new decisions needed downstream)

- `RnnScorer::step()` is UNTOUCHED — it remains the bit-exact reference path
  (§17.2 gate + all existing pins). `stepBatch` is a NEW parallel method whose
  contract is bitwise equality with `step()` per item.
- unkId (11) items NEVER enter the Eigen score rows: their score is the
  exception formula `cfg.unkConstantTerm + cfg.unkLengthPenalty *
  (float)in.numCodepoints` (the exact expression in step(), rnn_scorer.cpp:334).
  Their state DOES advance through the batched transition via the embeddings
  row of unkIdx (same as step()).
- Transition batching (computeNewParCtx) covers ALL items; score batching
  (applyParallel) covers the known-id subset only (probe_batch `[split]`:
  score kernel is 65 ns/item — the subset split costs nothing).
- Decoder observable behavior is UNCHANGED except the widen stop-rule:
  pair enumeration order, pool push order, per-pair op order
  (total' = ((hyp.total + α·res.score) + β·linear) + γ·local − tr.penalty),
  the next_state guard position (consume time, after stepBatch), sort/dedupe,
  and finish() per-item (end beam ≤ width; 65 ns raw each) are all preserved.
- Eigen buffers require 64-byte alignment (jpp asMatrix uses Eigen::Map with
  Aligned64; probe used alignas(64) statics). Dynamic workspace uses aligned
  new (std::align_val_t(64), C++17).
- Out-of-range `stateIdx` or null/not-loaded scorer → stepBatch returns {}
  (defensive-total semantics consistent with the existing step() contracts).

## 3. Public API (verbatim — headers FINAL at skeleton)

rnn_scorer.h (after RnnStepResult):
```cpp
// Unit 12 (§9 batching): one batched scoring request — score and advance
// from states[stateIdx] consuming `input`.
struct RnnBatchItem {
  uint32_t stateIdx = 0;
  RnnStepInput input;
};

// Batched equivalent of step(): results[i] is BITWISE-IDENTICAL to
// step(*states[items[i].stateIdx], items[i].input) — probe_batch-verified
// (Eigen GEMV==GEMM for this model at N=2..1000, incl. shared-state
// batches). rnnId==unkId items take the exception score (never the Eigen
// score rows) and still advance state through the batched transition.
// `states` entries may repeat (decoder: survivor x transitions).
// Empty items -> {}; out-of-range stateIdx -> {}; unloaded -> {}.
// State pointers must remain valid for the duration of the call.
std::vector<RnnStepResult> stepBatch(
    const std::vector<const RnnState*>& states,
    const std::vector<RnnBatchItem>& items) const;
```

decoder.h (inside DecoderScorer, after finish()):
```cpp
// Unit 12 (§9 batching): one per-position scoring batch. requests[i] =
// (survivor state index, morpheme). Default implementation loops step()
// — artificial components (§17.3) keep working unchanged; the production
// adapter overrides with RnnScorer::stepBatch delegation.
struct BatchRequest {  // (sibling of DecoderScorer, decoder.h)
  uint32_t stateIdx = 0;
  MorphemeId morpheme = 0;
};
virtual std::vector<RnnStepResult> stepBatch(
    const std::vector<const RnnState*>& states,
    const std::vector<BatchRequest>& requests) const;
```

## 4. Implementation algorithms (file by file)

### 4.1 src/decoder/beam_decoder.cpp — DecoderScorer::stepBatch default
```cpp
std::vector<RnnStepResult> DecoderScorer::stepBatch(
    const std::vector<const RnnState*>& states,
    const std::vector<BatchRequest>& requests) const {
  std::vector<RnnStepResult> out;
  out.reserve(requests.size());
  for (const BatchRequest& r : requests) {
    out.push_back(states[r.stateIdx] == nullptr
                      ? RnnStepResult{}
                      : step(*states[r.stateIdx], r.morpheme));
  }
  return out;
}
```
(null-state defensive branch keeps the default total.)

### 4.2 src/decoder/beam_decoder.cpp — runSearch batching
Replace the inner pair loop (lines 115–141) with:
1. Build `survStates` (one `const RnnState*` per drained hypothesis, from
   `states[hyp.rnnHandle]`) and `requests` in the SAME enumeration order as
   today (drain order × transitions order). No `states.push_back` happens
   between pointer-taking and the stepBatch call (growth only occurs when
   consuming results), so the pointers are stable.
2. One `scorer.stepBatch(survStates, requests)` call.
3. Consume results in order: per pair, apply the next_state guard
   (value==0 || > inputLength → skip) EXACTLY where it sits today (after the
   score, before the pool push), then compute total/rnn/linear/local and push
   with the same field assignments and the same `states.push_back(res.state)`
   growth as today.
Empty transitions → skip (no stepBatch call), as today.

### 4.3 src/decoder/beam_decoder.cpp — decode() widen stop-rule
```cpp
size_t width = options.beam_width;
const size_t cap = 8 * width;
size_t uniquePrev = 0;
bool first = true;
for (;;) {
  SearchResult result = runSearch(...);
  if (result.unique >= options.nbest || width >= cap) return std::move(result.top);
  if (!first && result.unique <= uniquePrev) return std::move(result.top);
  uniquePrev = result.unique;
  first = false;
  width *= 2;
}
```
Rationale: §10.3 mandates only ATTEMPTING the widening; a rerun whose unique
count did not strictly increase cannot help further (measured: the 40-cp
input returns 4 unique candidates at every width). A SATISFYING rerun
(unique >= nbest) still wins first, so growth-that-succeeds behavior is
identical to today.

### 4.4 src/scorer/rnn_scorer.cpp — RnnScorer::stepBatch
Thread-local workspace (anonymous namespace):
```cpp
struct BatchWorkspace {  // grows monotonically, reused across calls
  float* ctx = nullptr;      // N * 96  (from-state columns; ALL items)
  float* emb = nullptr;      // N * 96  (embeddings rows rnnId; ALL items)
  float* newCtx = nullptr;   // N * 96  (out states)
  float* nce = nullptr;      // K * 96  (known subset rows)
  float* scores = nullptr;   // K
  i32* ctxIds = nullptr;     // K * ctxLen
  i32* rightIds = nullptr;   // K
  size_t capItems = 0, capKnown = 0;
  ~BatchWorkspace();  // aligned delete
  void ensure(size_t nItems, size_t nKnown);  // aligned new (align_val_t(64)),
                                             // realloc only when growing
};
```
Algorithm:
1. Preconditions/defensives: `data_ == nullptr`, empty items, empty states, or
   any `stateIdx >= states.size()` → return {}.
2. Partition: `knownIdx` list = items with `input.rnnId != data_->unkIdx`;
   keep `knownOf[i]` (index into the known subset or kNone) and `knownSlot`
   back-mapping.
3. Fill buffers:
   - For every item i: `memcpy(ctx + i*96, states[i]->hidden)`;
     `memcpy(emb + i*96, embeddings + rnnId_i*96)`.
   - For every known item k (in item order): `memcpy(nce + k*96, nceEmbeddings
     + rnnId*96)`; `ctxIds[k*ctxLen + j] = states[i]->lastId` for j<ctxLen;
     `rightIds[k] = rnnId_i`.
4. ONE `applyParallel` over the known subset (ConstSliceable rowSize=96/ctxLen,
   numRows=K, exactly as scoreKnown builds its 1-row shapes — probe_batch
   layout) — if K == 0, skip the call.
5. ONE `computeNewParCtx` over ALL items (context=ctx, leftEmbeds=emb,
   newContext=newCtx).
6. Assemble results[i]:
   - score: known → `scores[knownOf[i]]`; unk → `cfg.unkConstantTerm +
     cfg.unkLengthPenalty * (float)input.numCodepoints` (the step() expression
     verbatim, rnn_scorer.cpp:334 — no reordering).
   - state.hidden = copy of `newCtx + i*96` (96 floats); state.lastId =
     `(i32)input.rnnId`.
   - local_score = 0.0f (RnnScorer level; penalties are adapter-side).

### 4.5 src/decoder/adapters.cpp — ProductionScorer::stepBatch override
1. Map requests → `RnnBatchItem`s with the SAME input prep as step()
   (synthetic ids → resolveUnknownId(fragment) + fragmentCodepoints;
   dictionary ids → m.rnnId + normalize(reading).size()), passing `states`
   through unchanged; one `rnn_->stepBatch(states, items)` call.
2. Post-pass: per request, `results[i].local_score = -unknownPenalty_` for
   synthetic ids, `0.0f` for dictionary ids.

## 5. Ground truth and provenance (pins must cite these)

- Bit-exactness at N ∈ {2,7,64,300,1000} + shared-state N=64 + all known-id
  rows: probe_batch_run.log (memcmp zero over 96 floats + scores).
- The earlier "DIFFERS" rows in the first probe_batch run were rid==11 items
  fed WITHOUT the exception — by-construction excluded here; this is the
  documented reason unk items never enter score rows.
- Component split: transition 3532 ns 1-row → 934 ns/item @ N=300 (3.8x);
  score 67 → 63 ns (irrelevant); full step ~3.5-3.8 µs ≈ 96% transition
  kernel. normalize ~149 ns/step = 3-4% (caching REJECTED).
- Widen multiplier: finishes column of probe_latency_run.log (64+128+256+512
  = 960 = 15x a 64-wide run; the 40-cp input starved at every width).
- Exception expression: rnn_scorer.cpp:333-335 (step()'s unk branch).
- Step-volume arithmetic and §19 verdicts: PERF_MEASUREMENT.md F1/F2/F3.
- No hardcoded float pins anywhere: every equivalence case compares LIVE
  stepBatch output against LIVE step() output (the §17.2-gated reference).

## 6. Test matrix (RED delegate)

tests/rnn_step_test.cpp (live-gated, shared fixture):
- B-C1 known-only batch N=7 == per-item step() bitwise (scores + all 96
  hidden floats + lastId; memcmp or element-wise ==).
- B-C2 mixed known/unk batch N=6 == per-item bitwise (exception items in the
  mix; state still advances).
- B-C3 shared-state batch (one state x 8 morphemes) == per-item bitwise.
- B-C4 batch-size invariance: 10 items as one batch vs 7+3 split — identical.
- B-C5 N=1 batch == step(); empty items -> {}.
- B-C6 out-of-range stateIdx -> {}; empty states + nonempty items -> {}.
- B-C7 unloaded scorer (fresh RnnScorer, no load) -> {}.
- B-C8 N=300 known batch == per-item (realistic position-size class).

tests/decoder_test.cpp (fake universes; existing C1-C16 must stay green):
- D-C17 batch path used: FakeScorer overriding stepBatch (serves results from
  the pair tables, counts batch calls) + step() that records any call;
  REQUIRE(batch calls > 0, step calls == 0) and the candidates' values
  match the hand-computed expectations (reuse a C2-style universe).
- D-C18 default fallback: a fake WITHOUT stepBatch override decodes correctly
  through the default loop (pin against future accidental pure-virtual).
- D-C19 stop-rule: universe with NO unique growth under widening (same
  surface via two morpheme paths); beam_width=1, nbest=2, cap 8; pin total
  constraint expand() invocations == positions x 2 runs (old policy: x 4).
- D-C20 stop-rule does not cut satisfying growth: universe satisfied at
  width 2 (unique reaches nbest on the first widen); expand invocations ==
  positions x 2 (identical to today — regression pin).

tests/adapters_test.cpp (live-gated):
- A-C13 ProductionScorer::stepBatch over a live expansion (きょう prefix
  pairs incl. a synthetic fragment id) == per-item step() loop bitwise;
  local_score = -unknownPenalty per synthetic id, 0.0f otherwise.
- A-C14 end-to-end: decode() with ProductionScorer (batched) == decode()
  with a test-local per-step wrapper forcing the default path — identical
  candidates bitwise (scores, surfaces, morphemes) on きょうはいしゃにいく
  and はし. NOTE: vacuous at skeleton (decoder still per-pair); becomes the
  load-bearing end-to-end equivalence pin after GREEN rewires the decoder.

Predicted honest RED (vs skeleton: headers + {} stubs, default stepBatch real,
decoder old loop): ime_rnn_step_test B-C1..B-C4,B-C8 fail (B-C5 partially
trivial: N=1-vs-step fails, empty->{} passes; B-C6/B-C7 pass vacuously vs
stub); ime_decoder_test D-C17 (step called) + D-C19 (4 runs) fail (D-C18,
D-C20 pass); ime_adapters_test A-C13 fails (stub {}), A-C14 passes vacuous.
Existing suites (normalize..unknown) unregressed.

## 7. Process

1. Lead: skeleton (headers verbatim §3; RnnScorer::stepBatch {} stub;
   ProductionScorer::stepBatch {} stub overriding the base default;
   DecoderScorer::stepBatch default = §4.1 REAL code; beam_decoder old loop
   kept). Verify BUILD-OK + "No tests ran" for touched suites + ctest all
   green at skeleton (existing cases unaffected).
2. RED delegate (fresh Senior-Programmer): edits ONLY the three test files +
   docs/phase4/Implementation_Notes.Perf_RED.md. Lead audit (specificity,
   vacuity, live-gating, order-independence).
3. GREEN delegate (fresh session, writer != implementer): implements ONLY the
   production files per §4 (rnn_scorer.cpp, adapters.cpp, beam_decoder.cpp).
4. Lead REFACTOR + full regression; then re-run probe_latency (post numbers
   appended to PERF_MEASUREMENT.md; ctest stays functional-only — perf is
   verified by the lead, not gated).

## 8. Out of scope (recorded, rejected by measurement/judgment)

normalize/reading-length caching (3-4% of a step); custom SIMD kernels
(forfeits Eigen-order bit-exactness); pre-pruning pairs before scoring
(unsound for n-best); finish() batching (<= width x 65 ns); thread-parallel
scoring (2 cores; single-sentence latency target); transition pre-pruning
via the next_state guard BEFORE scoring (behavior-neutral but changes fake
step-call counts — deferred to avoid test-contract churn).
