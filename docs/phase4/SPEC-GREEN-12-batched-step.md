# SPEC-GREEN — Unit 12: batched step seam + widen stop-rule (design §9, §10.3)

Binding delegation spec for the GREEN step of the Unit 12 TDD cycle.
RED is complete and lead-audited: the three new suites fail honestly
against the skeleton exactly as IMPLPLAN-12 §6 predicted
(ime_rnn_step_test 6 failed assertions; ime_decoder_test 2;
ime_adapters_test 1; every other suite green). Your job: make them
pass with the MINIMUM implementation per the rules below — WITHOUT
changing any observable score. Bit-exactness vs the existing per-item
`step()` path is a hard obligation (probe_batch-verified achievable).

Authoritative plan: `docs/phase4/IMPLPLAN-12-batched-step.md` — §2
settled contracts, §4 file-by-file algorithms (binding), §5 provenance.
Provenance artifact with the PROVEN buffer layout and Eigen call shapes:
`docs/phase3/probes/probe_batch.cpp` (+ run log beside it) — read it.

## 1. Scope — STRICT

- You may edit **ONLY** these three production files:
  - `src/scorer/rnn_scorer.cpp` — implement `RnnScorer::stepBatch`
    (replaces the skeleton `{}` stub) per plan §4.4.
  - `src/decoder/adapters.cpp` — implement `ProductionScorer::stepBatch`
    (replaces the skeleton `{}` stub) per plan §4.5.
  - `src/decoder/beam_decoder.cpp` — rewire `runSearch` per plan §4.2
    and add the widen stop-rule per plan §4.3.
- Everything else is Lead-owned and FINAL: all headers (API locked),
  all test files (RED, audited), `CMakeLists.txt`, docs, probes.
- The `DecoderScorer::stepBatch` base default (§4.1) is ALREADY REAL in
  `beam_decoder.cpp` — do not modify it.
- Replace the two skeleton stub comment blocks with short honest
  comments describing the implemented algorithm.
- No new files, no new public members, no logging, no speculative code.
  New private helpers inside the three TUs are acceptable when they keep
  duplicated logic textually identical (e.g. the step()/stepBatch() input
  prep in adapters.cpp).
- If a test seems wrong, STOP and report — tests are RED-final and
  audited; never adjust a test to make an implementation convenient.

## 2. Settled contracts (IMPLPLAN-12 §2 — deviations are incidents)

1. `RnnScorer::step()` is UNTOUCHED — the bit-exact reference path.
2. `stepBatch` results[i] must be BITWISE-IDENTICAL to
   `step(*states[items[i].stateIdx], items[i].input)` per item.
3. unkId (11) items NEVER enter the Eigen score rows: their score is the
   exception formula VERBATIM as in step()
   (`cfg.unkConstantTerm + cfg.unkLengthPenalty * (float)in.numCodepoints`,
   the expression at rnn_scorer.cpp:333-335 — no reordering). Their state
   DOES advance through the batched transition via the embeddings row of
   unkIdx.
4. Score batching (applyParallel) covers the known subset only;
   transition batching (computeNewParCtx) covers ALL items. K == 0 →
   skip the applyParallel call.
5. Eigen buffers require 64-byte alignment: aligned
   `new (std::align_val_t(64))` / `delete (std::align_val_t(64), p)`
   (probe_batch used alignas(64) statics; dynamic workspace per plan §4.4).
6. Decoder observable behavior UNCHANGED except the widen stop-rule:
   pair enumeration order, per-pair float op order
   `total' = ((hyp.total + α·res.score) + β·linear) + γ·local − tr.penalty`,
   the next_state guard position (consume time, AFTER the batch call,
   before the pool push), `states.push_back(res.state)` growth, push
   order, sort/dedupe, and finish() per-item are all preserved.
7. Defensives: `data_ == nullptr`, empty items, empty states, or any
   `stateIdx >= states.size()` → return `{}`.
8. RnnScorer-level `local_score` is 0.0f (penalties are adapter-side,
   plan §4.4 step 6; the RnnStepResult default is already 0.0f).

## 3. File-by-file (IMPLPLAN-12 §4 condensed — the plan text governs)

### 3.1 src/scorer/rnn_scorer.cpp — RnnScorer::stepBatch (plan §4.4)

Thread-local `BatchWorkspace` in the anonymous namespace, growing
monotonically, reused across calls, aligned:
`ctx` (N·96 from-state columns), `emb` (N·96 embeddings rows rnnId),
`newCtx` (N·96 out states), `nce` (K·96 known-subset rows), `scores` (K),
`ctxIds` (K·ctxLen), `rightIds` (K). Algorithm:
1. Defensives (§2.7) → `{}`.
2. Partition: `knownIdx` = items with `input.rnnId != data_->unkIdx`;
   keep `knownOf[i]` (known-subset slot or kNone).
3. Fill: per item i, memcpy ctx from `states[i]->hidden`, emb from the
   embeddings row of `input.rnnId`; per known item k (item order):
   memcpy nce from the nceEmbeddings row, fill `ctxIds` with
   `states[i]->lastId` × ctxLen, `rightIds[k] = rnnId`.
4. ONE `applyParallel` over the known subset (ParallelStepData:
   ctxIds rows K × ctxLen, rightIds K, ctx rows K, nce rows K, scores K)
   — the exact shapes probe_batch used; skip if K == 0.
5. ONE `computeNewParCtx` over ALL items (ParallelContextData: context
   rows N, leftEmbeds rows N, newContext rows N).
6. Assemble: score = known ? scores[knownOf[i]] : exception formula;
   state.hidden = copy of newCtx row i, state.lastId = (i32)input.rnnId;
   local_score = 0.0f.
`ctxLen` = `max(maxentOrder−1, 1)` as in step()/scoreKnown.

### 3.2 src/decoder/adapters.cpp — ProductionScorer::stepBatch (plan §4.5)

1. Map requests → `RnnBatchItem`s with the SAME input prep as step()
   (synthetic ids ≥ dic_->size(): `resolveUnknownId(fragment(idx))` +
   `fragmentCodepoints(idx)`; dictionary ids: `m.rnnId` +
   `normalize(reading).size()`), `states` passed through UNCHANGED; ONE
   `rnn_->stepBatch(states, items)` call.
2. Post-pass: `results[i].local_score = -unknownPenalty_` for synthetic
   ids; `0.0f` for dictionary ids.

### 3.3 src/decoder/beam_decoder.cpp — runSearch batching (plan §4.2)

Replace the inner pair loop:
1. Build `survStates` (one `const RnnState*` per drained hypothesis,
   from `states[hyp.rnnHandle]`) and `requests` (BatchRequest{drain index,
   tr.morpheme}) in the SAME enumeration order as today (drain order ×
   transitions order). Empty transitions → skip the whole position (no
   stepBatch call), exactly as today.
2. ONE `scorer.stepBatch(survStates, requests)` call.
3. Consume results in the same order: apply the next_state guard
   (value==0 || > inputLength → skip) EXACTLY where it sits today (after
   the score, before the pool push), then compute total/rnn/linear/local
   and push with the same field assignments and the same
   `states.push_back(res.state)` growth.

LIFETIME WARNING (verified against the current code): `states` grows at
consume time via `push_back`, which REALLOCATES. Therefore
`survStates`/`states[hyp.rnnHandle]` pointers are valid ONLY between
their construction and the first `push_back` in the consume loop. Build
the request list, make the call, then never dereference survStates
again — the returned results are already materialized. (This is why the
plan puts the guard at consume time: results are already computed.)

### 3.4 src/decoder/beam_decoder.cpp — decode() widen stop-rule (plan §4.3)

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
A SATISFYING rerun (unique ≥ nbest) still wins first; the stop-rule only
ends a non-growing rerun early (§10.3 mandates merely ATTEMPTING).

## 4. Verify — gate every observation on build success

```bash
export PATH="$HOME/.local/bin:$PATH"
cd /workspace/jumanpp-ime
if cmake --build build/ime -j 2 2>/tmp/opencode/u12g_build.log; then echo BUILD-OK; else echo BUILD-FAILED; grep -n "error" /tmp/opencode/u12g_build.log | head -40; fi
./build/ime/ime_rnn_step_test; echo "rnn_step EXIT=$?"
./build/ime/ime_decoder_test; echo "decoder EXIT=$?"
./build/ime/ime_adapters_test; echo "adapters EXIT=$?"
ctest --test-dir build/ime 2>&1 | tail -4
```

Expected: all three binaries exit 0 (every case green); full ctest 11/11.
A failed ninja build leaves a STALE binary that passes — always gate.

## 5. Report — docs/phase4/Implementation_Notes.Perf_GREEN.md

1. What you implemented per file (one block each), including the
   workspace layout and any private helper you extracted.
2. Observed GREEN output per binary (cases/assertions/exit) + full
   ctest result.
3. Deviations from plan §4 (if any — none expected) and judgment calls.
4. STOP-rule escalations with verbatim evidence (if any).
