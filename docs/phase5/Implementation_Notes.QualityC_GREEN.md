# Implementation Notes — Unit 16 Stage C GREEN (bad-reading exclusion)

Delegate: Senior Programmer (fresh; GREEN writer ≠ RED writer).
Binding: task handoff + `docs/phase5/IMPLPLAN-16-quality-fixes.md` §C.2–§C.9.
Transcription sources: `docs/phase5/probes/probe_f4refine.cpp`
(`readFeatures`/`featuresOf` + predicate helpers) and
`docs/phase5/probes/probe_badreading2.cpp:48-105` (base helpers).

**Status: COMPLETE. All gates green (16/16, 15/15, 13/13, ctest 14/14).
No STOP remains. Tests were not edited; no commits; no IMPLPLAN edits.**

Two pre-GREEN STOPs were resolved by the Lead (fix-on-own):
1. `Ｐｉ:ぴ` was in R-B2 but is F4b-flagged; moved to R-B1. `Ｔｈｅ．．．:ザ`
   correctly stays in R-B2 (U+FF0E is not a Latin letter, so not F4).
2. The count pins were F4-only (84,727 / 1,068,848); the full predicate
   `base ∪ F4` yields **84,735 / 1,068,847** (`ももミンツ` is the sole record
   for its reading). The Lead adopted the full-union numbers and corrected
   R-B3/C14/`numReadings` pins.

## Files touched (production only)

- `include/eternitype/morphemes.h` — `constexpr char kAutogenMarkerKey[] =
  "自動獲得";` next to the producer-side accessor (Lead-approved placement
  deviation from §C.3's `bad_reading.h`).
- `src/dictionary/morphemes.cpp` — resolves the `features` field by name
  (`idxInEntry < 0` → data index), and per record reads the data row
  (`buf.nextData()` materializes aliased rows), traverses the kv-list, and
  sets `Morpheme::autogenMarker` when the key equals `kAutogenMarkerKey` with a
  readable value. `Morpheme m{}` writes `false` for every record first; all
  read failures leave it false and never fail the load.
- `src/dictionary/bad_reading.cpp` — replaced the stubs: `build()` harvests the
  single-kanji `(surface codepoint, raw reading)` set; `isBad()` transcribes
  R1k|R2|R3 and F4a|F4b with the probe helpers in an anonymous namespace
  (`sp2s`, `cps`, `isKanji`, `isKanaLike`, `isFigureOrSymbol`, `isAlpha`,
  `isLatinLetter`/`isLatinOnly`, `scriptRuns`). `chars::getCodeType` only;
  explicit Latin ranges `0x41-0x5A,0x61-0x7A,0xFF21-0xFF3A,0xFF41-0xFF5A`;
  no id or script-class literals.
- `src/dictionary/reading_index.cpp` — includes `bad_reading.h`; builds one
  `BadReadingFilter` before the loop; after the empty-reading skip,
  `isBad(dic.surface(i), sp, dic.autogenMarkerOf(i))` increments
  `metrics.badReadingFiltered` and skips insertion. Serialization
  `payloadVersion 2` appends `putU64(badReadingFiltered)` after
  `distinctReadings`; `deserializeFrom` rejects `payloadVersion != 2` and
  parses the `u64` symmetrically.
- `src/dictionary/reading_index_cache.cpp` — includes `bad_reading.h`;
  `operator==` compares `filterVersion`; `computeReadingIndexIdentity` sets
  `identity.filterVersion = kBadReadingFilterVersion`; `save` writes framing
  `formatVersion 2` and `putU32(identity.filterVersion)` after
  `normalizationVersion` (the C15 `@14` slot; `modelFileSize` moves to `@18`);
  `load` rejects `formatVersion != 2` and parses the same `u32`.

`include/eternitype/bad_reading.h`, `include/eternitype/reading_index.h` and
`include/eternitype/reading_index_cache.h` were already skeleton-complete; no
signature change was needed. `CMakeLists.txt` already listed
`bad_reading.cpp` in the nine targets.

## Gate observations (BUILD-OK before every run)

Build: `cmake --build build/eternitype -j 2`, exit 0
(`/tmp/opencode/build_16c_green.log`; only the pre-existing jumanpp
`std::uncaught_exception` deprecation warnings).

| Gate | Target | Observed | Exit |
|---|---|---|---|
| 1 | `eternitype_reading_index_test` | 16 cases, 187 assertions, all passed | 0 |
| 2 | `eternitype_cache_test` | 15 cases, 162 assertions, all passed | 0 |
| 3 | `eternitype_score_compat_test` | 13 cases, 321 assertions, all passed | 0 |
| 4 | full `ctest` | **14/14 targets passed** (125.12 s) | 0 |

Logs: `/tmp/opencode/reading_index_16c_green.log`,
`cache_16c_green.log`, `score_compat_16c_green.log`, `ctest_16c_green.log`.

Pins observed through R-B3/C14: `badReadingFiltered == 84735`,
`distinctReadings == 1068847`, `totalEntries == 1778692`. All prior RED cases
(R-B1×12, R-B3, R-B4, C1/C4/C7/C9/C12/C13/C14/C15, score-compat case 1) pass;
all unchanged cases stay green, including engine E-C4 (cache round-trip) and
the identity/framing tests.

## Smoke (sanity only, no pin)

```
printf 'きしゃのきしゃ\n' | ./build/eternitype/eternitype --model third_party/jumanpp/model/jumandic.jppmdl
```
Exit 0. Ten plain-output lines; top-3: `記者の記者` / `き者の記者` /
`来者の記者`. No `２−３木…` candidate remains (grep for `２−３木` over the
whole output: 0 hits).

```
printf 'はし\n' | ./build/eternitype/eternitype --model third_party/jumanpp/model/jumandic.jppmdl
```
Exit 0. Top-1 is `橋` (unchanged).

## Judgment calls (for audit)

1. **F4a reading test.** The probe's `bitsOf` uses `vKana` = reading non-empty
   and **every** reading codepoint kana-like (`FAMILY_KANA`/`CHOON`), while the
   §C.4 shorthand writes `isKanaLike(cps(read)[0])`. I followed the probe
   ("verbatim") and used all-codepoint kana. On this model both forms flag
   exactly 27 records, so the pins are identical; the probe-faithful form is
   kept in `isKanaReading`.
2. **Aliased-entry marker read.** `featuresOf` in the probe omits
   `nextData()`; the loader calls `buf.nextData()` so aliased data rows are
   materialized before `data()` (no uninitialized-memory read). A live
   side-by-side check over all 84,981 F4 records gave identical marker counts
   with and without `nextData()` (84,703; 0 diffs over the 5 F4 aliases), so
   the pinned union is unchanged.
3. **Marker value gate.** The marker is set only when the kv entry has a value
   and the value reads, mirroring `readFeatures`' `hasValue() &&
   readAt(value, ...)` gate; a value-less or unreadable entry leaves false
   (best-effort).
4. **`build()` table type.** The header declares `std::set<pair<char32_t,
   string>>`; `build()` uses `insert` (membership is all R3 needs) instead of
   the probe's count map. Same predicate result.
5. **Empty+flagged ordering.** The filter runs after the empty-reading skip, so
   such a record would count only as `emptyReading` (§C.2). No record in this
   model is both empty and flagged.

## Stale stub comments that now contradict code (for Lead REFACTOR)

I did not remove existing comments (standing directive). These now lag the
implementation:

- `src/dictionary/bad_reading.cpp:1-2` — "honest stubs. GREEN transcribes …":
  the predicate is implemented.
- `include/eternitype/bad_reading.h` — class comment "Stage-C skeleton: honest
  stubs … isBad() always returns false": no longer true. Also the private
  member comment "-> record count" (the type is a `std::set`).
- `include/eternitype/morphemes.h` — `autogenMarkerOf` comment "skeleton
  returns the always-false struct default until GREEN wires the loader
  capture": the loader now captures it.
- `include/eternitype/reading_index_cache.h` — `filterVersion` comment
  "(skeleton leaves 0 = unset; GREEN sets it …)": `computeReadingIndexIdentity`
  now sets it and framing is v2.
