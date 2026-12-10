# Implementation Notes — Unit 6 GREEN (RnnScorer step/finish/resolveUnknownId)

Binding spec: `docs/phase2/SPEC-GREEN-rnn-step.md`.
Scope: `src/scorer/rnn_scorer.cpp` only. Header, tests, CMake, third_party untouched.

## Final counts

- `./build/ime/ime_rnn_step_test`: **12/12 cases, 67 assertions, all passed, exit 0**.
  (The spec estimated 58 assertions; the FINAL test file performs 67. No test
  edits were made.)
- `ctest --test-dir build/ime`: **6/6 passed** (units 1–6; ~47 s total).
  Unit-5 `ime_rnn_test` stays green (12 cases).
- Both runs gated on a successful `cmake --build ... && echo BUILD-OK`.

## RnnData members added

- `size_t ctxLen = 1;` — set in `load()` to `maxentOrder − 1`, floored at 1.
  **Observed value for this model: 2** (maxentOrder = 3).
- `i32 posUnknownPtr = -1;` — set in `load()` from the pos-column string
  storage. **Observed value: 24.**

## Implementation summary

- `initialState()`: zeros(L) context + `embeddings` row 0 → `computeNewParCtx`
  → `{hidden = out, lastId = 0}` (stock `computeBosState(0)`; BOS reuses id 0).
- `step()`: unk exception `unkConstantTerm + unkLengthPenalty * numCodepoints`
  (NCE discarded) when `id == unkId()`; otherwise `applyParallel` with
  ctxIds = `lastId × ctxLen`, rightIds = {id}, nce row = `nceEmbeddings` row
  `max(0,id)`, score used raw. State always advances via
  `computeNewParCtx` with `embeddings` row `max(0,id)`; `from` never modified.
- `finish()`: same scoring path with id 0 / `nceEmbeddings` row 0, no state
  update.
- `resolveUnknownId()`: iterate `data_->fields` in order; per parallel
  `rnnFieldNames[i]`, `"baseform"` → `addString(surface)`, otherwise
  `addInt(posUnknownPtr)`; `unkIdxTrie` Ok → value, else `unkId()`.
- Unloaded contract preserved: null `data_` returns empty state / 0 / 0 / −1
  exactly as the previous stubs.

## Deviations and adaptations (with evidence)

1. **pos-column literal: `未定義語`, not `未知語`.** The spec says the pos
   storage string is `未知語`; that string does not occur in the pos column of
   this model, so a literal implementation makes `load()` fail and all
   fixture cases collapse on `loadOk`. Enumerating the pos column with
   `StringStorageTraversal` shows 16 values, with position **24 =
   `未定義語`** (12 bytes); `未定義語` is thus the actual pos value used for
   unknown words, and matches the pinned 24 (probe7 unk-node pos feature).
   (`未知語` only exists in the unrelated `features` field storage at position
   488539, which is not the pos column.) The lookup was changed to
   `未定義語`; the pinned value 24 reproduces exactly and no key construction
   or fidelity was altered. The `load()` failure message uses the same
   literal.
2. **Row extraction shape.** `RnnData::embeddings` / `nceEmbeddings` are flat
   `util::ArraySlice<float>` (Unit 5 layout), not the probe's
   `ConstSliceable`. Rows are built as
   `ArraySlice<float>{slice, row * L, L}`; identical memory, same
   RowSize=L/1-row shape.
3. **Field-name dispatch guard.** Names come from `data_->rnnFieldNames`
   (parallel to `data_->fields`, as established by
   `RnnIdResolverBuilder::resolveFields` which pushes `fieldNums` in name
   order). If a name index were absent the field is treated as non-baseform
   and gets `addInt(posUnknownPtr)`; this is a bounds guard only, not extra
   generality.
4. **File header comment** updated: the old line claiming the Unit-6 methods
   "remain honest stubs" is no longer true; it now points to probe Part 4.

No printf/assert introduced; `load()` reports only through `Status`.
No changes to which fields form the lookup key or to score arithmetic.
