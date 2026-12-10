# SPEC-GREEN — Unit 4: ReadingIndex cache (serialization + identity)

Binding plan: `docs/phase1/IMPLPLAN-4-reading-index-cache.md` — implement per
**§2 (settled decisions), §3 (API contract, FINAL), §4 (byte formats)**.
Tests `tests/reading_index_cache_test.cpp` are FINAL and already written (RED observed).

## Task

Make all 12 cases (C1–C12) pass by implementing the two stub files:

1. `src/dictionary/reading_index.cpp` — append the `ReadingIndex` member codec:
   `serializeTo(std::string*) const` / `deserializeFrom(std::string_view)` per §4.1.
2. `src/dictionary/reading_index_cache.cpp` — replace the four honest-stubs:
   `computeReadingIndexIdentity` / `saveReadingIndex` / `loadReadingIndex` /
   `loadOrBuildReadingIndex` per §4.2/§4.3 and §2.4/§2.5.
   The identity comparators (`operator==`/`!=`) are already REAL — do not touch them.

## Hard edit-scope rules

- You may edit ONLY the two files above. Everything else is FINAL:
  headers (`include/jumanpp_ime/reading_index.h`, `reading_index_cache.h`,
  `normalize.h`, `morphemes.h`), all test files, root `CMakeLists.txt`, any
  `third_party/jumanpp` file.
- No new public API, no new files, no helper headers.
- Read `include/jumanpp_ime/reading_index.h` for the exact member names
  (`nodes_`, `pool_`, `metrics_`, the private `TrieNode` POD) and
  `include/jumanpp_ime/reading_index_cache.h` for the frozen signatures.
- §4.1 field ORDER for TrieNode and metrics is BINDING (cache files must be
  readable by this code only, but keep the documented order anyway).

## Implementation requirements (from the binding plan)

- Every integer is written/read explicitly little-endian, field-by-field.
  NEVER `memcpy` structs — `TrieNode` has padding bytes.
- `serializeTo`: null out → `Status::InvalidParameter()`; else write
  payloadVersion(=1), nodeCount, each TrieNode field-by-field, poolCount,
  pool entries, then the 7 metrics in §4.1 ORDER (totalEntries,
  missingReading, emptyReading, unnormalizableReading, rnnMappingFailed,
  duplicateReadingSurface, distinctReadings). Serialize exactly what the
  members hold — NO normalization of any kind (§2.8: empty `nodes_`
  roundtrips as nodeCount=0/pool=0).
- `deserializeFrom`: bounds-check EVERY read against the blob size;
  blob.size()<4 or unknown payloadVersion → `Status::InvalidState(...)`;
  parse completely into LOCALS; only on full success `std::move` into
  members (atomic; re-callable; on failure the index is unchanged).
- `computeReadingIndexIdentity` (§4.3): null out → InvalidParameter;
  `VersionInfo v; env.fillVersion(&v);` → `jumanppVersion = v.binary`;
  `env.modelInfoCopy()` → parts in model order
  {kind=static_cast<uint32_t>(p.kind), comment, dataSize=Σ p.data[i].size(),
  blobCount=p.data.size()}; stat(modelPath) → modelFileSize/modelMtimeSec;
  stat failure → non-Ok; `normalizationVersion = kNormalizationVersion`
  (from `jumanpp_ime/normalize.h`).
- `saveReadingIndex` (§4.2 framing): magic `JPPIME` (6 ASCII bytes),
  u32 formatVersion=1, identity fields in §4.2 order, u64 payloadLen,
  payload bytes (from `index.serializeTo`). Write with `std::ofstream`
  binary; ANY open/write failure → non-Ok (this is how C12(d) passes:
  missing parent dir must fail). Message strings are free-form.
- `loadReadingIndex`: null out → InvalidParameter; read whole file binary
  (ifstream+istreambuf_iterator); missing/unreadable → non-Ok; short file /
  bad magic / bad formatVersion → non-Ok; parse identity (bounds-checked);
  compare with `expected` → mismatch → non-Ok (mention identity mismatch
  in the message); parse payloadLen + bounds-check; then
  `out->deserializeFrom(payload)` and return its Status.
- `loadOrBuildReadingIndex` (§2.4/§2.5): null out → InvalidParameter;
  empty cachePath → build only, never touch disk; else `loadReadingIndex`
  and on ANY non-Ok → `ReadingIndex::build(dic, out)` (the existing unit-3
  implementation — call it, do not reimplement). saveOnBuild=true after a
  build → `saveReadingIndex(...)`; its failure MUST be IGNORED (in-memory
  index is valid; C12(f) depends on this: Ok + 1,151,411 readings despite
  unwritable path). Never save on a cache hit.
- Status taxonomy §2.11: nulls → InvalidParameter; corrupt / truncated /
  unknown version / identity mismatch → InvalidState; IO failures → any
  consistent non-Ok. Tests assert Ok vs non-Ok only.
- No printf/cerr debugging in committed code; no `assert` reliance
  (Release build); no static/global mutable state.

## STOP condition

If a test expectation looks WRONG while implementing (e.g. §4 format makes
a case unsatisfiable, or a ground-truth value disagrees), STOP and report
your analysis instead of editing tests or the plan.

## Build & verify (working commands)

```bash
export PATH="$HOME/.local/bin:$PATH"
cmake --build build/ime -j 2 && echo BUILD-OK
./build/ime/ime_cache_test; echo exit=$?
ctest --test-dir build/ime; echo ctest=$?
```

Expected: BUILD-OK; `ime_cache_test` → 12 cases, 0 failed (≈50 assertions),
exit 0; ctest **4/4** (units 1–3 must still pass — if any regresses, your
edit broke something: STOP and report). Runtime ≈25s total is normal
(model load + dictionary enumeration + index build in the shared fixture).
A stale binary after a FAILED build would give a FALSE green — never trust
a test run unless BUILD-OK printed.

## Report

Write `docs/phase1/Implementation_Notes.ReadingIndexCache_GREEN.md`
(investigation notes, deviations with reasons, GREEN-run record) and give
the in-chat counts: cases passed/failed, assertions, ctest result.
