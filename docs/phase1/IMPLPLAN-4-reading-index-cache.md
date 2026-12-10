# IMPLPLAN-4 — ReadingIndex cache: serialization + identity (design §6.2 last ¶)

Unit 4 of Phase 1. Closes the §6.2 requirement:
> 初回起動時に構築する実装でもよいが、最終的にはシリアライズ可能とする。
> キャッシュには元モデルの識別子、辞書のハッシュ値、正規化仕様のバージョンを保持し、不整合がある場合は再構築する。

(Build-at-first-startup is allowed, but the index must ultimately be serializable.
The cache stores the source model identifier, the dictionary hash, and the
normalization spec version; on mismatch it is rebuilt.)

Governing context: REPORT-A (docs/phase0/REPORT-A.md — model has NO checksums;
synthesize identity from file size+mtime+part comments+JPP_VERSION_STRING,
env.h:62 `modelInfoCopy() const`, env.h:70 `fillVersion(VersionInfo*) const`),
IMPLPLAN-3 (index internals: `nodes_`/`pool_`/`metrics_`, TrieNode POD,
leaf convention, `findChild`), unit-1 `kNormalizationVersion` (normalize.h).

## §2 Settled decisions

1. **Layering (design §23 spirit).** `ReadingIndex` keeps only a raw-array
   codec as two new member functions (`serializeTo` / `deserializeFrom`).
   TrieNode stays private; NO struct memcpy (padding bytes — serialize
   field-by-field). Cache policy (file framing, identity, mismatch→rebuild)
   is a separate component: `include/jumanpp_ime/reading_index_cache.h` +
   `src/dictionary/reading_index_cache.cpp`.
2. **Identity synthesis** (model file has no checksums, REPORT-A):
   - model identifier = file size + mtime(sec) + `JPP_VERSION_STRING`
     (via `env.fillVersion().binary`) + ALL model parts (kind, comment,
     Σ blob sizes, blob count) from `env.modelInfoCopy()`;
   - dictionary hash = the Dictionary part's comment (`20210915-2a1662a`
     is the dictionary version id baked into the model — the closest thing
     the shipped model has to a dict hash);
   - normalization spec version = `kNormalizationVersion` (normalize.h).
3. **Equality**: `operator==`/`!=` field-wise on `ReadingIndexIdentity`.
   The cache file embeds each identity field explicitly (canonical LE
   encoding); load parses it back into the struct and compares structs.
   `kind` is serialized as `static_cast<uint32_t>(ModelPartKind)` for
   diagnostics; equality is always same-binary so numeric enum values
   never matter.
4. **loadOrBuildReadingIndex policy (the design sentence)**: any cache
   load failure — missing file, corrupt bytes, identity mismatch — falls
   back to `ReadingIndex::build(dic, out)`. With `saveOnBuild=true`, a
   save IO failure does NOT fail the call (the in-memory index is valid;
   the cache is a subordinate optimization and `Status` carries no
   warning channel). Direct `saveReadingIndex` still surfaces errors.
5. **Empty `cachePath` = no caching**: load skipped, build runs, save
   skipped.
6. **Re-callable / atomic**: `deserializeFrom` parses and validates into
   locals, then swaps into members. `serializeTo`/`deserializeFrom`/
   `save`/`load`/`loadOrBuild` are all safe to call repeatedly.
7. **Endianness**: every field is emitted/read explicitly little-endian;
   no host-endian struct dumps. Magic: 6 ASCII bytes `JPPIME` + u32
   formatVersion = 1.
8. **Empty-index roundtrip**: an empty `nodes_` serializes as
   nodeCount=0/pool=0/zero metrics and deserializes back to a
   default-constructed-equivalent index (header invariant: empty
   `nodes_` == empty index). No normalization of the vectors.
9. **Cache-path behavioral proof** (no timing/IO-peeking in tests): a
   valid cache + EMPTY (default-constructed) `MorphemeDictionary` must
   yield a NONEMPTY index (proves cache hit); empty dic + missing cache
   must yield an empty index (proves build path). Unit-3 §2.1 guarantees
   `build(empty-dic)` → valid empty index.
10. **Test temp files**: `/tmp/opencode/jppime_cache_test_<case>_<n>.bin`;
    `std::filesystem::create_directories` on the parent; remove-if-exists
    before each use. Tests are Linux/env-specific already (mmap, model
    compile-def), consistent with prior units.
11. **Status taxonomy** (tests assert Ok vs non-Ok only): null out-params
    → `InvalidParameter`; identity mismatch / corrupt / truncated →
    `InvalidState`; IO/open/stat failures → existing jpp Status factories
    (`Status::Error()` or `InvalidState` — delegate's choice, keep
    consistent); messages via `Status::InvalidState(StringPiece)`.

## §3 API contract (FINAL headers)

`include/jumanpp_ime/reading_index.h` gains (public, on `ReadingIndex`):

```cpp
  // Unit 4: raw index codec (§6.2 serialization). Blob layout: IMPLPLAN-4 §4.1.
  // Null `out` -> Status::InvalidParameter(). Re-callable.
  Status serializeTo(std::string* out) const;
  // Corrupt/truncated/unknown-version blob -> non-Ok Status; on Ok the
  // index contents are fully replaced.
  Status deserializeFrom(std::string_view blob);
```

`include/jumanpp_ime/reading_index_cache.h` (new file):

```cpp
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/env.h"
#include "util/status.hpp"

namespace jumanpp {
namespace ime {

class MorphemeDictionary;
class ReadingIndex;

// §6.2 cache identity: model identifier + dictionary hash + normalization
// spec version, synthesized because the model file has no checksums
// (REPORT-A). Equality is field-wise; always compared same-binary.
struct ReadingIndexIdentityPart {
  uint32_t kind = 0;         // ModelPartKind as number (diagnostic only)
  std::string comment;
  uint64_t dataSize = 0;     // sum of the part's blob sizes
  uint32_t blobCount = 0;
};

struct ReadingIndexIdentity {
  uint32_t normalizationVersion = 0;   // kNormalizationVersion
  uint64_t modelFileSize = 0;
  int64_t modelMtimeSec = 0;
  std::string jumanppVersion;          // JPP_VERSION_STRING
  std::vector<ReadingIndexIdentityPart> parts;  // ALL parts, model order
};

bool operator==(const ReadingIndexIdentity&, const ReadingIndexIdentity&);
bool operator!=(const ReadingIndexIdentity&, const ReadingIndexIdentity&);

// `env` must have loadModel()'d successfully. `modelPath` is stat'ed for
// size+mtime (the path the model was loaded from). Null `out` ->
// InvalidParameter; stat failure -> non-Ok.
Status computeReadingIndexIdentity(const core::JumanppEnv& env,
                                   const std::string& modelPath,
                                   ReadingIndexIdentity* out);

// Writes magic + formatVersion + identity + payload. Null `out`-free API;
// IO errors -> non-Ok.
Status saveReadingIndex(const std::string& path,
                        const ReadingIndexIdentity& identity,
                        const ReadingIndex& index);

// Non-Ok on: missing/unreadable file, bad magic/formatVersion, corrupt or
// truncated payload, IDENTITY MISMATCH. Null `out` -> InvalidParameter.
Status loadReadingIndex(const std::string& path,
                         const ReadingIndexIdentity& expected,
                         ReadingIndex* out);

// §6.2 policy: try cache; on ANY load failure rebuild from `dic`.
// saveOnBuild=true: overwrite the cache with the rebuilt index; a save
// failure does NOT fail the call. Empty cachePath -> never touches disk.
Status loadOrBuildReadingIndex(const std::string& cachePath,
                               const ReadingIndexIdentity& identity,
                               const MorphemeDictionary& dic,
                               ReadingIndex* out,
                               bool saveOnBuild = true);

}  // namespace ime
}  // namespace jumanpp
```

## §4 Byte formats

### §4.1 ReadingIndex blob (member functions; reading_index.cpp)

All little-endian, written field-by-field (NEVER memcpy structs — TrieNode
has 3 bytes of padding):

```
u32  payloadVersion = 1
u64  nodeCount
nodeCount × { u32 edge; u32 firstChild; u32 childCount;
              u32 poolOffset; u32 poolCount; u8 terminal }
u64  poolCount
poolCount × u32                    // pool_ entries (MorphemeId)
u32 × 7 metrics, ORDER: totalEntries, missingReading, emptyReading,
      unnormalizableReading, rnnMappingFailed, duplicateReadingSurface,
      distinctReadings
```

`deserializeFrom`: bounds-check every read; unknown payloadVersion →
InvalidState; parse into locals; on full success std::move into members.
nodeCount==0 ⇒ pool must be 0 and metrics all-zero is NOT required —
whatever roundtrips is correct (serialize exactly what is there).

### §4.2 Cache file framing (reading_index_cache.cpp)

```
6 B  "JPPIME"
u32  formatVersion = 1
--- identity (canonical LE) ---
u32  normalizationVersion
u64  modelFileSize
i64  modelMtimeSec
u32  len(jumanppVersion) + bytes
u64  partCount
partCount × { u32 kind; u32 len(comment) + bytes;
              u64 dataSize; u32 blobCount }
--- payload ---
u64  payloadLen
payloadLen bytes                  // §4.1 blob
```

`loadReadingIndex`: read whole file (ifstream, binary); validate magic +
formatVersion; parse identity; compare with `expected` → mismatch →
non-Ok (message mentions identity mismatch); parse payloadLen and bounds;
`index->deserializeFrom(payload)`.

### §4.3 computeReadingIndexIdentity

```
VersionInfo v; env.fillVersion(&v);          // v.binary == JPP_VERSION_STRING
auto info = env.modelInfoCopy();              // parts, model order
for each part p: { kind=static_cast<uint32_t>(p.kind); comment=p.comment;
                   dataSize=Σ p.data[i].size(); blobCount=p.data.size(); }
stat(modelPath) -> { modelFileSize=st_size; modelMtimeSec=st_mtime }
normalizationVersion = kNormalizationVersion
```

## §5 Ground truth (VERIFIED; do not re-probe)

| Fact | Value | Source |
|---|---|---|
| model file size | 427,018,240 B | stat (tests compute it live via `std::filesystem::file_size(JUMANPP_IME_TEST_MODEL)`, do NOT hardcode) |
| jumanppVersion | `"2.0.0-rc4"` | generated core_version.h:10 (via fillVersion().binary) |
| parts count | 3, order: Dictionary, Perceptron, Rnn | REPORT-A:9 |
| Dictionary part comment | `20210915-2a1662a` | REPORT-A:9 |
| Perceptron part comment | `K:20210809-0011280 L:20210116-10aab9fb F:20171214-9d125cb` | REPORT-A:9 |
| RNN part comment | empty | REPORT-A:9 |
| parts 0,1 dataSize / blobCount | > 0 each | REPORT-A:9 |
| kNormalizationVersion | 1 | normalize.h (unit 1) |
| distinct readings (real build) | 1,151,411 | unit-3 §5 ground truth |
| empty-dic build | numReadings()==0, valid | unit-3 §2.1 |
| `MorphemeDictionary{}` (default) | size 0, valid for build | morphemes.h |

## §6 Test matrix (tests/reading_index_cache_test.cpp; Catch2 v2)

Shared lazy const fixture (unit-3 pattern; Catch2 v2 runs sequentially):
`env` + `dic` + `identity` + `idx` (built from real model) built ONCE.
Identity/dic/index const refs. Each case needing files uses a fresh
temp path (§2.10) and removes it first. All multi-result comparisons are
order-independent (sort id vectors / compare as sets). C1 needs no
fixture beyond env+path (it IS the fixture builder); corruption cases
rewrite files as needed.

- **C1 identity content** — `computeReadingIndexIdentity(env, MODEL, &id)`:
  Ok; `normalizationVersion == kNormalizationVersion` (==1);
  `jumanppVersion == "2.0.0-rc4"`; `modelFileSize ==
  std::filesystem::file_size(MODEL)`; `modelMtimeSec > 0`;
  `parts.size()==3`; parts[0]: kind==0, comment=="20210915-2a1662a",
  dataSize>0, blobCount>0; parts[1]: comment=="K:20210809-0011280
  L:20210116-10aab9fb F:20171214-9d125cb", dataSize>0; parts[2]:
  comment.empty(); (kind==2).
- **C2 determinism** — second computation == first (`operator==`, also
  `!=` negated). [Trivially passes vs stub — accepted, documented.]
- **C3 member roundtrip** — `idx.serializeTo(&blob)` Ok, blob nonempty;
  fresh `ReadingIndex r; r.deserializeFrom(blob)` Ok;
  `r.numReadings()==idx.numReadings()`; `r.metrics()==idx.metrics()` —
  field-by-field comparison helper (no operator== on metrics; compare the
  7 fields); `r.exactSearch(U"はし")` == same id SET as `idx`; sorted
  vector equality.
- **C4 file roundtrip** — save(fixture) → load → Ok; numReadings ==
  1,151,411; metrics 7-field equality; `exactSearch(U"はし")` set-equal;
  `commonPrefixSearch(U"はしっこ", 0)` count == 3 (unit-3 truth).
- **C5 empty-index roundtrip** — default `ReadingIndex` → save → load →
  `empty()==true`, `numReadings()==0`.
- **C6 identity mismatch rejected** — save with fixture identity; load
  with tampered copy (`modelFileSize += 1`) → non-Ok. [Trivial pass vs
  stub — accepted.] Also tamper `normalizationVersion = 999` variant →
  non-Ok.
- **C7 loadOrBuild cache HIT** — pre: save(fixture) under path. Then
  `loadOrBuildReadingIndex(path, identity, MorphemeDictionary{} /*EMPTY
  dic*/, &out, /*saveOnBuild=*/false)` → Ok AND
  `out.numReadings()==1,151,411` (nonzero ⇒ cache path, NOT build —
  the empty dic build would give 0; §2.9 proof). Metrics 7-field equality
  with fixture.
- **C8 loadOrBuild cache MISS, no save** — nonexistent path + EMPTY dic +
  saveOnBuild=false → Ok; `out.numReadings()==0` (build path on empty
  dic); file still does NOT exist.
- **C9 loadOrBuild miss → build + save** — nonexistent path + REAL dic +
  saveOnBuild=true → Ok; numReadings==1,151,411; metrics == fixture;
  file now EXISTS and `loadReadingIndex(path, identity, &re)` Ok with
  `re.numReadings()==1,151,411`.
- **C10 corrupt cache → rebuild + overwrite** — write garbage (e.g. 64
  bytes 'x') to path; loadOrBuild(path, identity, REAL dic, true) → Ok,
  metrics == fixture; then DIRECT `loadReadingIndex(path, identity, &re)`
  → Ok (garbage was overwritten with a valid cache).
- **C11 mismatched cache → rebuild + reframe (design §6.2 sentence)** —
  save cache under identity A(fixture); loadOrBuild(path, identity
  B=A with `modelFileSize+=1`, REAL dic, true) → Ok, metrics == fixture;
  direct load with B → Ok (file reframed under B); direct load with A →
  non-Ok.
- **C12 errors and edges** — (a) `computeReadingIndexIdentity(env,
  MODEL, nullptr)` → non-Ok; (b) `loadReadingIndex(nonexistentPath,
  identity, &out)` → non-Ok [trivial vs stub]; (c) `loadReadingIndex(
  path, identity, nullptr)` → non-Ok; (d) `saveReadingIndex(
  "/nonexistent-dir-xyz/f.bin", identity, idx)` → non-Ok (missing parent
  dir); (e) truncation: save real cache, read back, drop last 100 bytes,
  rewrite, `loadReadingIndex` → non-Ok [trivial vs stub]; (f)
  `loadOrBuildReadingIndex("/nonexistent-dir-xyz/f.bin", identity, REAL
  dic, &out, /*saveOnBuild=*/true)` → **Ok** with numReadings==1,151,411
  (build succeeds; save failure tolerated per §2.4).

## §7 RED protocol

- Delegate edits ONLY `tests/reading_index_cache_test.cpp` (12 cases
  above; Catch2 v2; case names quoted; order-independent comparisons).
- Lead-owned skeleton (already committed by Lead): header + cache header
  FINAL, stub implementations, CMake target `ime_cache_test` (links
  jpp_core jpp_jumandic utf8proc_static + compile def
  JUMANPP_IME_TEST_MODEL), tests file = include shell only.
- Stub semantics (honest-RED; Lead-written):
  - `ReadingIndex::serializeTo`: null → InvalidParameter; else Ok,
    writes payloadVersion(1) ONLY (nodeCount=0, pool=0, zero metrics).
  - `ReadingIndex::deserializeFrom`: blob.size()<4 → InvalidState; else
    InvalidState ALWAYS (all payloads rejected).
  - `computeReadingIndexIdentity`: null → InvalidParameter; else Ok with
    ALL-ZERO fields, empty strings, empty parts.
  - `saveReadingIndex`: Ok, NO disk IO.
  - `loadReadingIndex`: null → InvalidParameter; else InvalidState.
  - `loadOrBuildReadingIndex`: null → InvalidParameter; else
    InvalidState.
- Expected honest RED: FAIL C1 (zeroed fields), C3, C4, C5 (stub
  deserialize rejects), C7, C8, C9, C10, C11, C12(d,f) — ≈10 cases.
  Trivially PASS (documented, acceptable): C2, C6, C12(a,b,c,e).
  Honest RED must be OBSERVED (build gated on BUILD-OK; run binary;
  report counts + which cases pass/fail and why each trivial pass is
  trivial).
- §7-style STOP: if any ground truth in §5 looks wrong while writing
  tests (e.g. version string differs), STOP and report instead of
  editing expectations.
- Report → docs/phase1/Implementation_Notes.ReadingIndexCache_RED.md
  (investigation + RED-run sections) + in-chat case counts.

## §8 Out of scope (later units/phases)

- Engine-level cache wiring (ConversionEngine::load, §13/Phase 3) — this
  unit provides the pieces only.
- Any compression of the cache file; checksums of the payload (identity
  check + framing lengths suffice per design).
- CMake cache-dir conventions, CLI flags for cache paths (Phase 4 CLI).
