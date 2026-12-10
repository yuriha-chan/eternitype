# SPEC-GREEN: Unit 6 — RnnScorer step / finish / resolveUnknownId

Binding spec for the GREEN (implementation) pass of Unit 6. RED is complete
and audited: `tests/rnn_step_test.cpp` (12 cases, FINAL — do not touch),
observed honest RED 12 cases | 1 passed | 11 failed, exit 29.

## Objective

Implement, in `src/scorer/rnn_scorer.cpp` ONLY:

1. `RnnState RnnScorer::initialState() const`
2. `RnnStepResult RnnScorer::step(const RnnState&, const RnnStepInput&) const`
3. `float RnnScorer::finish(const RnnState&) const`
4. `int32_t RnnScorer::resolveUnknownId(StringPiece) const`
5. Two NARROW additions inside `RnnScorer::load()`:
   a. `ctxLen` (see below) — computed and stored in `RnnData`.
   b. `posUnknownPtr` — resolved programmatically (see below) and stored in
      `RnnData`. Lookup failure → `load` returns `InvalidState` with a clear
      message.

## Editing scope — STRICT

- You may edit ONLY `/workspace/jumanpp-ime/src/scorer/rnn_scorer.cpp`.
- The header `include/jumanpp_ime/rnn_scorer.h` is FROZEN (all method
  declarations exist; new data goes into the pimpl `RnnData` struct, which
  lives in the .cpp).
- Tests, CMakeLists, the plan, and everything under `third_party/` are
  out of scope. No upstream jpp edits.

## Binding references (read first)

- `docs/phase2/IMPLPLAN-6-rnn-step.md` — §2 settled decisions, §4 algorithms
  (the binding text), §5 verified ground truth.
- `docs/phase2/probes/probe5.cpp` Part 4 (BOS ~lines 166–177; step/finish
  ~lines 280–399; resolveUnknownId key build ~lines 289–297) — the chain that
  matched the stock binary **bit-exactly (diff=0 to 8 digits)**, known and
  unknown. Adapt those lines; adjust names to the existing `RnnData` members.

## Required behavior (mirror of IMPLPLAN-6 §4; probe5 is the arbiter)

- **Unloaded contract (keep the stubs' observable behavior)**: when `data_` is
  null, the four methods return exactly what the current stubs return —
  `initialState` → empty hidden + lastId 0; `step` → score 0 + empty state;
  `finish` → 0; `resolveUnknownId` → −1. C1 pins this; do not break it.
- **ctxLen** = `maxentOrder − 1`, floored at 1 (= 2 for this model). Compute at
  load, store in `RnnData`.
- **initialState()**: context = zeros(L) as a 1-row ConstSliceable; emb =
  `embeddings.row(0)` as a 1-row ConstSliceable; `ParallelContextData pcd{ctx,
  emb, out}; rnn.computeNewParCtx(&pcd);` → `{hidden = out (L floats), lastId
  = 0}`. This replicates stock's `computeBosState(0)` — BOS reuses EOS id 0.
- **step(from, in)**:
  - id = `in.rnnId`.
  - Unknown exception (id == `unkId()`, stock `rnn_scorer_gbeam.cc:236-242`):
    score = `cfg.unkConstantTerm + cfg.unkLengthPenalty * in.numCodepoints`
    (the NCE value is DISCARDED — do not call applyParallel).
  - Otherwise: ctxIds = array of `ctxLen` copies of `from.lastId`;
    `ParallelStepData` nvals=1 {contextIds(ctxLen×1), rightIds={id},
    context = {from.hidden, L, 1}, nceEmbeds = {nceEmbeddings.row(id), L, 1},
    scores = {&score, 1}} → `rnn.applyParallel(&psd)`. Score is used as-is:
    NO sign flip, NO length normalization, NO local renormalization.
  - State update — ALWAYS (including the unknown case): row guard
    `max(0, id)`; `ParallelContextData{ {from.hidden, L, 1},
    {embeddings.row(max(0,id)), L, 1}, out }` → `computeNewParCtx` →
    next.hidden = out; next.lastId = id.
  - `from` is NEVER modified (applyParallel/computeNewParCtx are const on
    `MikolovRnn`; probe verified non-destructiveness via memcmp). The by-value
    return makes the result aliasing-free. C5/C12 assert this.
- **finish(from)**: the known-id scoring path with rightIds = {0} and
  nceEmbeds = {nceEmbeddings.row(0), L, 1}; NO state update; return score.
- **resolveUnknownId(surface)**: `core::analysis::rnn::RnnReprBuilder bldr;`
  iterate the parsed header's `fields` IN ORDER; for each field decide by its
  NAME: name == "baseform" → `bldr.addString(surface)`; any other name →
  `bldr.addInt(posUnknownPtr)`. Then `unkIdx.traversal().step(bldr.repr())`:
  `core::dic::TraverseStatus::Ok` → `.value()`; else → `unkId()`. Do NOT
  normalize the surface (caller contract, IMPLPLAN-6 §2.11). Do NOT add
  speculative generality beyond the jumandic {baseform, pos} shape (§2.8) —
  the name dispatch above is the intended shape.
- **load() addition (posUnknownPtr)**: after the existing Unit-5 parsing,
  walk the pos column string storage: `env->coreHolder()->dic()` →
  `fieldByName(StringPiece("pos"))` → its `.strings` →
  `core::dic::impl::StringStorageTraversal`; iterate positions; the position
  whose string is "未知語" (UTF-8 bytes) → `posUnknownPtr`. Missing pos
  field, or no such string → `InvalidState` with a clear message. Expected
  observed value for this model: 24 (never hardcode it — always the programmatic
  lookup). Usage precedent for the traversal API: the enumeration code in
  `src/dictionary/morphemes.cpp`. NOTE: this must run inside `load()` while
  `env` is in scope.

## Critical constraints

- Unit-5 behavior must not change: `ime_rnn_test` (12 cases) must stay green.
- `RnnData` already owns the parsed header (config/fields/names), the known and
  unk `DoubleArray`s, embeddings and nceEmbeddings slices, and the `MikolovRnn`
  instance (C-chain: init nceLnz → load-quirk rnnWeight → effective
  `cfg.nceBias`). Reuse them; add only `ctxLen` and `posUnknownPtr`.
- No printf/assert reliance; the only error channel is `Status` in `load()`.
- Release-safe: no DCHECK reliance (`JPP_DCHECK` compiles out; do not build
  correctness on it — the Unit-5 `L×L` slice lesson).
- `StringPiece` has no plain `const char*` constructor — wrap as needed.
- If any test expectation will not reproduce empirically: STOP, leave your
  best faithful implementation, and report the discrepancy. NEVER rewire the
  lookup or adjust fidelity to make pins pass (Unit-5 incident lesson: the
  stock binary is the arbiter).

## Build / verify (fresh shell each time; PATH export REQUIRED)

```
export PATH="$HOME/.local/bin:$PATH" && cd /workspace/jumanpp-ime
cmake --build build/ime --target ime_rnn_step_test > /tmp/opencode/u6green_build.log 2>&1 && echo BUILD-OK || (echo BUILD-FAILED; tail -30 /tmp/opencode/u6green_build.log)
./build/ime/ime_rnn_step_test; echo "EXIT=$?"     # expect 12/12, 58 assertions, exit 0
ctest --test-dir build/ime                         # expect 6/6 (units 1-6 green)
```

ALWAYS gate test runs on actual build success — a failed build leaves a
stale binary that can pass (false green).

## Report

`docs/phase2/Implementation_Notes.RnnStep_GREEN.md` + an in-chat summary:
final counts (12/12 + ctest 6/6), the members added to `RnnData`, the observed
`posUnknownPtr` value (expect 24), the observed ctxLen, any deviations from
this spec and why.
