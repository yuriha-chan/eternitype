# Implementation Notes — Unit 4 GREEN (ReadingIndex cache)

Task: make all 12 cache tests (C1–C12) pass by implementing the two stub
files per `docs/phase1/SPEC-GREEN-reading-index-cache.md` and
`docs/phase1/IMPLPLAN-4-reading-index-cache.md` (§2 decisions, §3 API,
§4 byte formats).

Files edited:

- `src/dictionary/reading_index.cpp` — real `serializeTo` / `deserializeFrom`.
- `src/dictionary/reading_index_cache.cpp` — real `computeReadingIndexIdentity`,
  `saveReadingIndex`, `loadReadingIndex`, `loadOrBuildReadingIndex`.
- this note.

No header, test, `CMakeLists.txt`, or `third_party/` file was touched. The
already-real `operator==` / `operator!=` identity comparators are unchanged.

## (a) Investigation notes

Read in full: the GREEN spec, the binding plan, the RED notes, the frozen
headers `reading_index.h` / `reading_index_cache.h` / `normalize.h`,
both stub sources, the final test file, `core/env.h`,
`core/impl/model_format.h`, `util/status.hpp`, `util/string_piece.h`, and the
root `CMakeLists.txt`.

Shapes relied on:

- `ReadingIndex` members: `std::vector<TrieNode> nodes_`,
  `std::vector<MorphemeId> pool_`, `ReadingQualityMetrics metrics_`.
  `TrieNode` = `{char32_t edge; uint32_t firstChild, childCount, poolOffset,
  poolCount; bool terminal}` — 21 bytes when encoded field-by-field (the POD
  has padding, so no struct dump).
- `MorphemeId` is `uint32_t`; metrics are seven `uint32_t` fields.
- `core::VersionInfo` has `std::string binary` (JPP_VERSION_STRING);
  `JumanppEnv::fillVersion(VersionInfo*) const` and
  `modelInfoCopy() const` return/copy the model metadata.
- `core::model::ModelPart` = `{ModelPartKind kind; std::string comment;
  std::vector<StringPiece> data}`. `dataSize` is the sum of
  `StringPiece::size()`; `blobCount` is `data.size()`.
- `Status` is move-only, `Status::Ok()`, `InvalidParameter`, `InvalidState`,
  and `StatusConstructor::operator<<` for messages. `JPP_RETURN_IF_ERROR`
  is available.

## (b) Implementation summary

### `reading_index.cpp` (§4.1 codec)

- Added file-local anonymous-namespace helpers: `putU8/putU32/putU64`
  (explicit little-endian) and a `BlobReader` with a cursor, `ensure(n)`,
  `remaining()`, `readBytes`, `u8`, `u32`, `u64`. No `memcpy` of structs.
- `serializeTo`: null → `InvalidParameter`; writes `u32 payloadVersion=1`,
  `u64 nodeCount`, each node field-by-field, `u64 poolCount`, pool entries,
  then the seven metrics in the binding order. Serializes members verbatim
  with no normalization, so an empty index yields `nodeCount=0 / pool=0` and
  the stored metrics.
- `deserializeFrom`: parses into local `nodes` / `pool` / `metrics` and only
  on full success moves them into the members. Rejects short blobs and
  unknown `payloadVersion` with `InvalidState`; bounds-checks every count
  before allocating (`nodeCount` against `remaining()/21`, `poolCount`
  against `remaining()/4`) and every element read.

### `reading_index_cache.cpp` (§4.2 / §4.3 / §2.4 / §2.5)

- Added file-local LE helpers (`putU32/putU64/putI64`, `BlobReader` with
  `readBytes`), mirroring the codec helpers because the edit scope allows no
  shared helper header.
- `computeReadingIndexIdentity`: null → `InvalidParameter`; `::stat(modelPath)`
  → size/mtime, failure → `InvalidState`; `fillVersion(&v)` → `jumanppVersion
  = v.binary`; `modelInfoCopy()` → parts in model order with
  `kind=static_cast<uint32_t>(p.kind)`, `comment`, summed `dataSize`,
  `blobCount=p.data.size()`; `normalizationVersion = kNormalizationVersion`.
  Builds into a local and assigns to `*out` at the end.
- `saveReadingIndex`: calls `index.serializeTo`, then writes
  `"JPPIME"`, `u32 formatVersion=1`, identity fields in §4.2 order
  (length-prefixed version string, `u64 partCount`, per-part
  `{u32 kind, length-prefixed comment, u64 dataSize, u32 blobCount}`),
  `u64 payloadLen`, payload. Builds the whole buffer first, then a binary
  `std::ofstream`; open/write/close failures each return non-Ok.
- `loadReadingIndex`: null → `InvalidParameter`; reads the whole file with
  `ifstream` + `istreambuf_iterator`; validates magic and `formatVersion`;
  parses the identity with bounds checks; compares with `expected`
  (`operator!=`) and returns a non-Ok message mentioning identity mismatch;
  parses `payloadLen` with a bounds check; delegates to
  `out->deserializeFrom(payload)` and returns that Status.
- `loadOrBuildReadingIndex`: null → `InvalidParameter`; empty `cachePath`
  → `ReadingIndex::build(dic, out)` only; otherwise try `loadReadingIndex`
  and on success return Ok without saving; on any load failure call
  `ReadingIndex::build`, and when `saveOnBuild` is true, attempt
  `saveReadingIndex` whose Status is discarded (best-effort).

## (c) Deviations / judgment calls

The spec/plan were followed as written. Choices where they were silent:

1. **Empty-trie invariant on deserialize.** §4.1 states `nodeCount==0 ⇒ pool
   must be 0`; `deserializeFrom` rejects a blob with zero nodes and a
   non-empty pool (`InvalidState`). This preserves the header invariant that
   empty `nodes_` means an empty index. No test constructs such a blob, and
   the empty-index roundtrip stores pool=0, so nothing observable changes.
2. **Non-Ok code for `stat` failure.** §2.11 allows any consistent non-Ok;
   `computeReadingIndexIdentity` uses `InvalidState`.
3. **Count bounds are necessarily conservative.** Bounds such as
   `nodeCount > remaining()/21` are necessary conditions, not exact-fit
   checks; subsequent element reads and (for the identity) the final payload
   length check catch any residual shortfall. Exact-length equality is not
   enforced because the spec does not require rejecting trailing bytes.
4. **Helper duplication.** Both translation units carry small anonymous-
   namespace LE reader/writer helpers; the edit scope forbids a shared
   helper header, so this is intentional.
5. **`saveReadingIndex` buffer-then-write.** The cache file is assembled in
   memory and written once; this makes short writes detectable via the
   stream state after `write`/`close`.
6. **Comment cleanup.** The stub-state banners inside the two edited sources
   (which described the honest-RED stub behavior) were replaced with neutral
   descriptions of the implemented behavior. No unrelated comments were
   removed.

No STOP condition was triggered: every §5 ground-truth value matched
(version `2.0.0-rc4`, model size from live `file_size`, three parts with the
documented kinds/comments, `kNormalizationVersion==1`, `distinctReadings ==
1151411`, empty-dic build == 0).

## (d) GREEN run record

Commands (gated on BUILD-OK):

```bash
export PATH="$HOME/.local/bin:$PATH"
cmake --build build/ime -j 2 && echo BUILD-OK
./build/ime/ime_cache_test; echo exit=$?
ctest --test-dir build/ime; echo ctest=$?
```

Results:

- Build: **BUILD-OK** (only pre-existing `std::uncaught_exception`
  deprecation warnings from third-party `assert.h`; no errors).
- `./build/ime/ime_cache_test`:
  `All tests passed (117 assertions in 12 test cases)`, **exit=0**
  → 12 passed / 0 failed.
- `ctest --test-dir build/ime`: **4/4 passed** — `ime_normalize_test`,
  `ime_morphemes_test`, `ime_reading_index_test`, `ime_cache_test`;
  `ctest=0`; total wall time 46.75 s.

The assertion count (117) is higher than the plan's rough "≈50" estimate
because each `CHECK` counts individually, including the seven-field metrics
helper invoked several times across C3/C4/C7/C9/C10/C11. All assertions
pass; the case count (12) and failure count (0) match the acceptance
criteria exactly. Units 1–3 show no regression.
