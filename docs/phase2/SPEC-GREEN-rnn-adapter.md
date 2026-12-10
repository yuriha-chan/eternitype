# SPEC-GREEN — Unit 5: RnnScorer load + buildVocabMap

Binding plan: `docs/phase2/IMPLPLAN-5-rnn-adapter.md` — implement per
**§2 (settled decisions), §4 (algorithm), §5 (VERIFIED ground truth)**.
Header `include/jumanpp_ime/rnn_scorer.h` is FINAL. Tests
`tests/rnn_scorer_test.cpp` are FINAL and already written (RED observed).

Verified reference: `/tmp/opencode/probe5.cpp` Part 1+2 (lines 42–177) is the
empirically bit-exact parse/init chain — mirror it; do not redesign.

## Task

Make all 12 cases (C1–C12) pass by implementing ONE file:
`src/scorer/rnn_scorer.cpp` (replace the honest stubs for `load`,
`buildVocabMap`, and the observability getters; build the private `RnnData`).

**Unit-6 methods stay honest stubs**: `initialState`/`step`/`finish`/
`resolveUnknownId` keep their current empty/zero/-1 bodies. Unit 5 tests do
not touch them; Unit 6 will RED-target them. Do not implement them now
(no speculative code).

## Hard edit-scope rules

- You may edit ONLY `src/scorer/rnn_scorer.cpp`. Everything else is FINAL:
  headers (`include/jumanpp_ime/rnn_scorer.h`, `morphemes.h`, all others),
  all test files, root `CMakeLists.txt`, any `third_party/jumanpp` file.
- No new files, no helper headers, no public API changes.
- `struct RnnScorer::RnnData` is fully yours (define it in this file).

## Implementation requirements (binding plan §4 + probe-verified specifics)

### RnnData (pimpl members)

- `core::model::ModelInfo` COPY (from `env->modelInfoCopy()`): owns the parts
  vector + comment strings; its `data` StringPieces view the env's mmap.
  Keep it in RnnData so every view stays anchored (env-outlives-scorer
  contract §2.2).
- Mirror header struct per probe lines 42–67: free
  `template <typename Arch> void Serialize(Arch&, T&)` over
  `core::analysis::rnn::RnnInferenceConfig config; i32 unkIdx;
  std::vector<u32> fields; rnn::mikolov::MikolovRnnModelHeader rnnHeader;`
  — field order at probe lines 50–67 is BINDING (nceBias, unkConstantTerm,
  unkLengthPenalty, perceptronWeight, rnnWeight, eosSymbol, unkSymbol,
  rnnFields, fieldSeparator, unkIdx, fields, layerSize, maxentOrder,
  maxentSize, vocabSize, nceLnz). Parsed via
  `util::serialization::Loader l{part->data[0]}; l.load(&hdr);`
- `core::dic::DoubleArray knownIdx_, unkIdxTrie_` (loaded from data[1],
  data[2]; `loadFromMemory(StringPiece)` returns **Status**, not bool —
  truthiness-check exactly like probe lines 119–128).
- `rnn::mikolov::MikolovRnn rnn_` + the raw slices it does NOT own:
  `embeddings` (data[4], V×L), `nceEmbeddings` (data[5], V×L) — store them
  now (ArraySlice or Sliceable; Unit 6's state updates need them; keeping
  parsed model state is not speculative).
- `RnnLoadConfig cfg_`; header strings (eosSymbol/unkSymbol/rnnFields as
  std::string copies for the getters).

### load(env, result, cfg) — §4.1

1. null env/result → InvalidParameter. (A default-constructed env has no
   parts → caught at step 2 with InvalidState.)
2. `mi.firstPartOf(core::model::ModelPartKind::Rnn)` → null → InvalidState
   "no RNN part"; `data.size() != 7` → InvalidState.
3. Parse data[0] with the mirror struct (probe verbatim); failure →
   InvalidState.
4. Load both DoubleArrays; failure → InvalidState.
5. Slices with `>=` sanity (§2.9) vs the §5 sizes (73 / 1819648 / 318464 /
   36864 / 60188544 / 60188544 / 160000000):
   `rnnMatrix` = data[3] as float[**L*L**] — the blob is truly 96² (36864 B);
   probe line 134 used L*V, which only worked because JPP_DCHECK is
   compiled out in Release — use the CORRECT L*L length.
   `maxentW` = data[6] as float[maxentSize].
   `MikolovRnn::init(rnnHeader, rnnMatrix, maxentW)` returns Status and
   REQUIRES 64-byte alignment of both pointers — the mmap blob starts are
   4096-aligned, so direct views pass (probe-verified). Never copy blobs.
6. C-chain IN ORDER (probe lines 144–152): init sets C=nceLnz(=9); then
   `if (hdr.config.rnnWeight.defined()) rnn_.setNceConstant(...)` (the
   load-quirk, 0.0176); then `rnn_.setNceConstant(cfg.nceBias)` — the
   effective constant. Store cfg echoes (§2.3: cfg.unkConstantTerm /
   cfg.unkLengthPenalty override blob values = CLI-equivalent).
7. Move the RnnData into `result->data_` (single ownership; no statics).
8. Null-`env`-with-model nuance: do NOT call `env->coreHolder()` — the RNN
   part needs modelInfoCopy only.

### buildVocabMap(dic, stats) — §4.2

1. null dic → InvalidParameter; `data_ == nullptr` → InvalidState.
2. Precompute the feature-index → Morpheme member table ONCE (§2.4):
   jumandic row order 0=surfacePtr, 1=posPtr, 2=subposPtr, **3=conjFormPtr,
   4=conjTypePtr**, 5=baseformPtr, 6=readingPtr. hdr.fields = {5,1} →
   members {baseformPtr, posPtr}.
3. Per record i in [0, dic->size()): fresh `RnnReprBuilder b;` then for
   each field `b.addInt(<ptr value>)` (values are i32 storage positions,
   ≥ 0 by construction); `auto t = knownIdx_.traversal();`
   `t.step(b.repr()) == TraverseStatus::Ok` → id = `t.value()`,
   hits++ ; else id = `unkIdx` (the parsed header value, 11), misses++.
   Then `dic->setRnnId(i, static_cast<uint32_t>(id))`.
4. `stats` (if non-null): total = dic->size(), hits/misses as counted.
   Re-runnable: everything per-run is local; no global state.
   Runtime: 1.78M records × (varint key + trie step) ≈ seconds — normal.

### Getters (§3 contract)

Values from the parsed header / cfg when `data_` is present; 0/""/empty when
`data_` is null. `nceConstant()` must return `rnn_.nceConstant()` (effective
C = cfg.nceBias after the chain), `nceBias()`/`unkConstantTerm()`/
`unkLengthPenalty()` are cfg echoes. `layerSize/vocabSize/maxentOrder` from
`rnnHeader`/`rnn_.modelHeader()`; `unkId()` = parsed unkIdx (11);
`eosSymbol()`/`unkSymbol()`/`rnnFieldNames()` return the stored strings
({"baseform","pos"}).

## STOP condition

If a §5 ground-truth value disagrees with what the model yields (e.g. a C7/C8
scan finds the wrong rnnId, layerSize ≠ 96), STOP and report your analysis —
do NOT edit tests, the plan, or ground truth.

## Build & verify (working commands)

```bash
export PATH="$HOME/.local/bin:$PATH"
cmake --build build/ime -j 2 && echo BUILD-OK
./build/ime/ime_rnn_test; echo exit=$?
ctest --test-dir build/ime; echo ctest=$?
```

Expected: BUILD-OK; `ime_rnn_test` → 12 cases, 0 failed (≈40 assertions),
exit 0; ctest **5/5** (units 1–4 must still pass — a regression there is a
STOP condition). A stale binary after a FAILED build gives a FALSE green —
never trust a test run unless BUILD-OK printed. Total ctest runtime ≈1–2 min
is normal (five fixtures loading the 408MB model + a full-dictionary
vocab map).

## Report

Write `docs/phase2/Implementation_Notes.RnnScorer_GREEN.md` (investigation
notes, deviations with reasons, GREEN-run record — include the observed
`knownMisses` count, which §6 C9 deliberately does not pin) and give the
in-chat counts: cases passed/failed, assertions, ctest result.
