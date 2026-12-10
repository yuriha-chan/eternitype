# Implementation Notes — Unit 4 RED (ReadingIndex cache)

Task: TDD RED for `ReadingIndex` cache serialization + identity
(IMPLPLAN-4-reading-index-cache.md §5/§6). The only file edited apart from
this note is `tests/reading_index_cache_test.cpp`. Headers, stubs,
`CMakeLists.txt`, and the test file's include shell were left untouched.

## (a) Investigation notes

Read in full: IMPLPLAN-4 (binding §2 decisions, §3 API, §4 byte formats,
§5 ground truth, §6 matrix, §7 RED protocol), the include shell, the frozen
headers `include/jumanpp_ime/reading_index.h` and
`include/jumanpp_ime/reading_index_cache.h`, the stub implementations
`src/dictionary/reading_index_cache.cpp` and
`src/dictionary/reading_index.cpp`, `include/jumanpp_ime/morphemes.h`,
`include/jumanpp_ime/normalize.h`, `third_party/jumanpp/src/core/env.h`,
`third_party/jumanpp/src/util/status.hpp`,
`third_party/jumanpp/src/util/string_piece.h`, the root `CMakeLists.txt`,
and the prior unit-3 RED notes/test for conventions.

API shapes relied on:

- `ReadingIndex::serializeTo(std::string*) const` / `deserializeFrom(std::string_view)`.
- `ReadingIndex::metrics()` returns `const ReadingQualityMetrics&`; that type
  has no `operator==`, so equality is a 7-field helper.
- `ReadingIndex::exactSearch(std::u32string_view)` returns
  `std::vector<MorphemeId>`; result order is unspecified (header comment), so
  set equality is done by sorting both vectors.
- `ReadingIndex::commonPrefixSearch(std::u32string_view, size_t)`.
- `ReadingIndex` is non-copyable/non-movable; it is always constructed in
  place (fixture member or local).
- `MorphemeDictionary{}` default-constructs to size 0 and is accepted by
  `build` / `loadOrBuild` (unit-3 §2.1).
- `Status` is move-only with `isOk()`; only Ok vs non-Ok is asserted, per
  §2.11.
- `JumanppEnv::loadModel` takes `StringPiece`. `StringPiece` accepts string
  literals by array reference and containers by `data()/size()`, but not a
  `const char*`; the model path constant is therefore a `std::string`.

Fixture design (§6 preamble, "built ONCE"):

- A single function-local `LoadedEnv` holds the one `JumanppEnv` and loads
  `JUMANPP_IME_TEST_MODEL` on first use.
- `SharedFixture` (also a function-local static) references that same env,
  then does `MorphemeDictionary::load`, `computeReadingIndexIdentity`, and
  `ReadingIndex::build` once. `ok` records success.
- C1/C2/C5/C6/C8 use only the model-only `LoadedEnv` (loadModel), never the
  full fixture, so stub-only/error cases do not force the expensive
  dictionary enumeration + index build. C3/C4/C7/C9/C10/C11/C12 use the full
  fixture. This keeps one model load for the whole binary while still
  satisfying "cases needing only stubs must not force a fixture build".

Judgment calls (spec silent):

- C1/C2/C5/C6/C8 compute identity locally from the shared env. C6's matrix
  line says "save with fixture identity"; the locally computed identity is
  the same value (it is also the fixture's identity input/oracle) and avoids
  forcing the full fixture for a stub-only case.
- C6 saves a default-constructed (empty) `ReadingIndex` together with the
  real identity: the identity check happens before payload parsing in the
  spec'd `loadReadingIndex`, so the payload contents are irrelevant to the
  mismatch assertions.
- C12 uses `CHECK` for every sub-part (explicitly permitted for C12), so the
  expected (d)/(f) failures do not abort the case before (e) is observed.
- C12(e) tolerates the RED stub's no-op `saveReadingIndex`: if the saved file
  is absent it writes back an empty file before loading. In GREEN the save
  produces a real cache, only the last 100 bytes are dropped, and the load
  must reject the truncation.
- Metrics equality uses a helper issuing one `CHECK` per field (all seven
  mismatches remain visible); this matches the accepted prior-unit style.
- Temp files: `/tmp/opencode/jppime_cache_test_<label>_<n>.bin`, parent
  created via `std::filesystem::create_directories`, stale file removed with
  `std::filesystem::remove(path, error_code)`.

Ground truth taken verbatim from §5: model size is read live via
`std::filesystem::file_size` (observed 427018240, matching the table);
`jumanppVersion == "2.0.0-rc4"`; parts count 3 with Dictionary kind 0 /
comment `20210915-2a1662a`, Perceptron comment
`K:20210809-0011280 L:20210116-10aab9fb F:20171214-9d125cb`, RNN kind 2 /
empty comment; `kNormalizationVersion == 1`; real `distinctReadings ==
1151411`; empty-dic build yields 0. No §5 value appeared wrong; no STOP was
triggered.

## (b) RED run record

Build (gated): `cmake --build build/ime -j 2` → **BUILD-OK**.

Binary: `./build/ime/ime_cache_test` → exit 16.

```
test cases: 12 |  2 passed | 10 failed
assertions: 50 | 34 passed | 16 failed
```

Per-case status and stub reason:

| Case | Status | Failing assertion(s) | Why |
|------|--------|----------------------|-----|
| C1 identity content | FAIL | 5 (normalizationVersion 0!=1, version ""!="2.0.0-rc4", modelFileSize 0!=427018240, mtime 0>0 false, `parts.size()==3` 0==3) | stub `computeReadingIndexIdentity` returns all-zero identity |
| C2 determinism | PASS (trivial) | — | both stub computations return the same zero identity, so `==` holds and `!=` is false |
| C3 member roundtrip | FAIL | `deserializeFrom(blob)` non-Ok | stub `serializeTo` emits 4 bytes; stub `deserializeFrom` rejects every payload |
| C4 file roundtrip | FAIL | `loadReadingIndex(...)` non-Ok | stub `saveReadingIndex` is a no-op; stub `loadReadingIndex` always non-Ok |
| C5 empty roundtrip | FAIL | `loadReadingIndex(...)` non-Ok | stub save is a no-op; stub load always non-Ok |
| C6 identity mismatch | PASS (trivial) | — | stub save is Ok; stub load is non-Ok for both tampered identities, which is what the case expects |
| C7 cache hit | FAIL | `loadOrBuildReadingIndex(...)` non-Ok | stub `loadOrBuildReadingIndex` always non-Ok |
| C8 miss, no save | FAIL | `loadOrBuildReadingIndex(...)` non-Ok | stub `loadOrBuildReadingIndex` always non-Ok |
| C9 miss, build+save | FAIL | `loadOrBuildReadingIndex(...)` non-Ok | stub `loadOrBuildReadingIndex` always non-Ok |
| C10 corrupt → rebuild | FAIL | `loadOrBuildReadingIndex(...)` non-Ok | stub `loadOrBuildReadingIndex` always non-Ok |
| C11 mismatch → reframe | FAIL | `loadOrBuildReadingIndex(...)` non-Ok | stub `loadOrBuildReadingIndex` always non-Ok |
| C12 errors/edges | FAIL | (d) save to missing dir returned Ok; (f) `loadOrBuild` non-Ok and `numReadings 0 != 1151411` | stub save always Ok; stub `loadOrBuild` always non-Ok |

C12 sub-parts: (a) null identity out → non-Ok (stub InvalidParameter) PASS;
(b) missing-file load → non-Ok (stub InvalidState) PASS; (c) null load out →
non-Ok (stub InvalidParameter) PASS; (d) missing-dir save → expected non-Ok
but stub returns Ok FAIL; (e) truncated load → non-Ok (stub InvalidState)
PASS; (f) tolerant-save build → expected Ok/nonzero but stub non-Ok FAIL.

All ten failures are exactly the §7-predicted honest-RED failures
(C1, C3, C4, C5, C7, C8, C9, C10, C11, C12(d)(f)). The two trivial passes
are C2 and C6 and each passes for the §7-predicted stub reason given above.

## ctest note

`ctest --test-dir build/ime` reports **3/4**, not 4/4: the three pre-existing
units (`ime_normalize_test`, `ime_morphemes_test`, `ime_reading_index_test`)
still pass, and `ime_cache_test` fails by design in this RED step (same 12
cases / 10 failures shown above). No unit-1..3 regression. A 4/4 ctest result
is only reachable after the GREEN implementation; the RED protocol and a
passing `ime_cache_test` are mutually exclusive under the current CMake test
registration (no `WILL_FAIL` property is set).
