# Implementation Notes — Unit 12 GREEN (batched step seam + widen stop-rule)

Binding inputs: `docs/phase4/SPEC-GREEN-12-batched-step.md`,
`docs/phase4/IMPLPLAN-12-batched-step.md` (§2 contracts, §4 algorithms),
`docs/phase3/probes/probe_batch.cpp` (proven layout / Eigen call shapes).

Only three production files were edited. No headers, tests, CMake, or docs
other than this note. `RnnScorer::step()` and
`DecoderScorer::stepBatch` (the real base default) were not touched.

## 1. What was implemented (per file)

### src/scorer/rnn_scorer.cpp — `RnnScorer::stepBatch`

Anonymous-namespace thread-local `BatchWorkspace` (`g_batchWorkspace`),
growing monotonically and reused across calls. Every buffer is allocated with
`::operator new(count, std::align_val_t(64))` and freed with the matching
`::operator delete(ptr, std::align_val_t(64))` so `Eigen::Map<Aligned64>`
(`mikolov_rnn_impl.h::asMatrix`) stays valid. Layout (element capacities,
so a layer-size change on a reused thread is handled by the same growth path):

- `ctx`     `N*layer`  item-order from-state columns (ALL items)
- `emb`     `N*layer`  item-order `embeddings[rnnId]` rows (ALL items)
- `newCtx`  `N*layer`  item-order next-state output (ALL items)
- `ctxKnown` `K*layer` compacted known-subset from-state columns
- `nce`     `K*layer`  compacted known-subset `nceEmbeddings[rnnId]` rows
- `scores`  `K`        known-subset scores
- `ctxIds`  `K*ctxLen` known-subset context ids (all slots = `lastId`)
- `rightIds` `K`       known-subset right ids

Algorithm:

1. Defensives: `data_ == nullptr`, empty items, empty states, or any
   `stateIdx >= states.size()` → `{}`.
2. Partition: `knownOf[i]` = compacted known slot for items with
   `input.rnnId != unkIdx`, else `-1`; `knownCount` = K.
3. Fill per item: `ctx`/`emb` (emb row uses the same `id < 0 ? 0 : id`
   clamp as `step()`); per known slot: `ctxKnown`, `nce`, `ctxIds` (ctxLen
   copies of `from.lastId`), `rightIds`.
4. ONE `applyParallel` over the known subset only, with the exact
   `ParallelStepData` shapes probe_batch used (`ConstSliceable` rowSize
   `layer`/`ctxLen`, numRows K); skipped when K == 0.
5. ONE `computeNewParCtx` over ALL items (`context=ctx`, `leftEmbeds=emb`,
   `newContext=newCtx`).
6. Assemble: known → `scores[knownOf[i]]`; unk → the `step()` exception
   expression verbatim
   (`cfg.unkConstantTerm + cfg.unkLengthPenalty * (float)numCodepoints`,
   no reordering); `state.hidden` copied from `newCtx + i*layer`;
   `state.lastId = (int32_t)input.rnnId`; `local_score = 0.0f`.

### src/decoder/adapters.cpp — `ProductionScorer::stepBatch`

Maps each `BatchRequest` to an `RnnBatchItem` with the same input prep as
`step()` (synthetic ids ≥ `dic_->size()`: `resolveUnknownId(fragment(idx))` +
`fragmentCodepoints(idx)`; dictionary ids: `m.rnnId` +
`normalize(reading).size()`), passes `states` through unchanged, makes ONE
`rnn_->stepBatch(states, items)` call, then post-passes
`local_score = -unknownPenalty_` for synthetic ids and `0.0f` otherwise.
The prep expressions are textually identical to `step()`.

### src/decoder/beam_decoder.cpp — `runSearch` batching + `decode()` stop-rule

`runSearch` inner loop: for each position the drained hypotheses are scanned
in the original order to build `survStates` (`&states[hyp.rnnHandle]`, one per
drain entry) and `requests` (`{drainIndex, tr.morpheme}` in
drain-order × transitions-order). ONE `scorer.stepBatch(survStates, requests)`
call. Results are consumed by replaying the same drain × transitions
enumeration with a running `resultIndex`, so the `next_state` guard stays at
the same place (after the score/total computation, before the pool push) and
the `total' = ((hyp.total + α·res.score) + β·linear) + γ·local − tr.penalty`
op order, field assignments, `hyps.rbush_back`, `beams[..].push`, and
`states.push_back(res.state)` growth are all unchanged. `survStates` is never
dereferenced after the batch call (the `states.push_back` reallocation hazard
is avoided; results are already materialized). Empty transitions still skip
the position with no `stepBatch` call.

`decode()` widen stop-rule implemented exactly as plan §4.3: a satisfying
rerun (`unique >= nbest`) or `width >= cap` returns first; otherwise a rerun
whose `unique` did not strictly grow returns early; otherwise width doubles.

## 2. Observed GREEN output

Gate: `cmake --build build/ime -j 2` → BUILD-OK (fresh binaries).

- `ime_rnn_step_test`: All tests passed — 1753 assertions in 20 test cases;
  EXIT=0.
- `ime_decoder_test`: All tests passed — 233 assertions in 20 test cases;
  EXIT=0.
- `ime_adapters_test`: All tests passed — 1004 assertions in 14 test cases;
  EXIT=0.
- `ctest --test-dir build/ime`: **100% tests passed, 11/11**.

## 3. Deviations / judgment calls

- **Extra workspace buffer `ctxKnown`.** Plan §4.4 enumerates `ctx`, `emb`,
  `newCtx`, `nce`, `scores`, `ctxIds`, `rightIds` and describes the score
  pass as "`ctx` rows K". With the mandated known-subset-only `applyParallel`
  (unk items never enter the Eigen score rows), the known from-state rows of
  an item-ordered `ctx` are not contiguous whenever the batch mixes known and
  unk items (e.g. B-C2), and `applyParallel` needs K contiguous rows paired
  with the K `nce` rows. `ctxKnown` is that compacted K-row buffer.
  Chosen over reordering `ctx`/`emb`/`newCtx` (which would have forced an
  item→packed-row remap and deviated from the literal `newCtx + i*layer`
  assembly) because it keeps the rest of the algorithm textually per plan.
  No behavioral change; bit-exactness is unaffected.
- No other deviations. The widen stop-rule, `applyParallel`/`computeNewParCtx`
  call count, unk exception expression, and consume-time guard are per plan.

## 4. STOP-rule escalations

None. Tests behaved exactly as the audited RED predicted; no test was
modified.
