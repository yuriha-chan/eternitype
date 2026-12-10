# Implementation Notes — Unit 16 Stage C RED (bad-reading exclusion)

Delegate: Senior Programmer. Task: RED stage for Unit 16 Stage C.
Binding: `docs/phase5/IMPLPLAN-16-quality-fixes.md` §C.2–§C.6.
Working tree: honest skeleton (`BadReadingFilter::isBad` always false; loader
marker capture not wired; cache payload v1 / framing v1; identity
`filterVersion` 0). No production, CMake, or IMPLPLAN edits; no commits.

**Status: RED observed (3 failed cases each in the three affected targets;
ctest 11/14) with two documented deviations from §C.6's literal prediction:**
1. `reading_index_test` failed **21** assertions, not 18 — pure prediction
   arithmetic (R-B1's assertion count was written for the base-8 only); case
   count 3/3 and failing-case identity match. See "Deviation" below.
2. **R-B2 as specified is unsatisfiable after GREEN** for `Ｐｉ:ぴ` and
   `Ｔｈｅ．．．:ザ`: both are `自動獲得` Latin-only records, so the frozen
   R-F4b rule flags them (evidence below). RED is unaffected (isBad is a stub),
   but the Lead must arbitrate before C-GREEN.

## Files written

- `tests/reading_index_test.cpp` — appended R-B1..R-B4 + live lookup helpers.
- `tests/reading_index_cache_test.cpp` — C4/C7/C9(×2)/C12 `numReadings` →
  1068848; C1 + `filterVersion`; `checkMetricsEqual` + `badReadingFiltered`;
  appended C13..C15 + little-endian framing patch helpers.
- `tests/score_compat_test.cpp` — case 1 `numReadings` → 1068848 (only edit).
- `docs/phase5/Implementation_Notes.QualityC_RED.md` (this report).

Temporary verification programs lived in `/tmp/opencode` and are not part of
the repository.

## Pin verification (probe log vs live index)

Live scan (current model, `MorphemeDictionary` + skeleton `ReadingIndex::build`):

```
totalEntries=1778692 distinctReadings=1151411 badReadingFiltered=0 numReadings=1151411
```

- `totalEntries == 1,778,692` — matches `probe_badreading2_run.log:3`
  (`scanned=1778692 of 1778692`) and `probe_f4refine_run.log:328`.
- baseline `distinctReadings == 1,151,411` — matches
  `probe_f4refine_run.log:307` (`baseline 1151411`).
- `badReadingFiltered == 0` — skeleton fact (stub never increments).
- Post-GREEN `distinctReadings == 1,068,848` — probe §6 mask 3
  (`removed=82563 -> 1068848`); cross-check `1,151,411 − 82,563 = 1,068,848`.
- `badReadingFiltered == 84,727` — probe §4b "RF4a∪b flags 84,727" and §4c
  mask 3; live baseline + probe delta agree, so the probe and the live index do
  not contradict.
- The 8 base-union ids are all reachable from the current index (each
  `exactSearch(normalize(reading))` contains its id), which is why R-B4 fails
  8 times at RED rather than vacuously.

## C15 framing offset (mechanical detail)

Current v1 `saveReadingIndex` layout (`src/dictionary/reading_index_cache.cpp:124-140`):

| bytes | field |
|---|---|
| 0..5 | `"JPPIME"` |
| 6 | `u32 formatVersion` (writes `1`) |
| 10 | `u32 normalizationVersion` |
| 14 | `u64 modelFileSize` |
| 22 | `i64 modelMtimeSec` |
| … | versionLen/version/partCount/parts/payloadLen/payload |

§C.4's GREEN layout writes framing `2`, then `putU32(identity.filterVersion)`
**after `normalizationVersion`**, i.e. the filterVersion u32 occupies bytes
**14..17** and `modelFileSize` moves to 18. C15 therefore patches:

- **@14** to `identity.filterVersion + 1` — the future filterVersion slot. At
  RED this lies inside `modelFileSize` (low half), so load fails for an
  identity-size mismatch instead of a filterVersion mismatch; at GREEN it is
  the real filterVersion and load fails on the field comparison.
- **@6** to `1` — §C.6's "patch framing u32@6→1 must fail". At GREEN the file
  is format `2`, so a `1` framing is rejected before the identity check; at RED
  the file is already `1`, so the patch is a no-op and the load succeeds — this
  is C15's single discriminating RED assertion.

## Observed RED

BUILD-OK: `cmake --build build/eternitype -j 2`, exit 0
(`/tmp/opencode/build_16c_red.log`; only pre-existing `std::uncaught_exception`
deprecation warnings from jumanpp headers).

| Target | Predicted (cases/assertions) | Observed | Exit | Failing cases |
|---|---|---|---|---|
| `eternitype_reading_index_test` | 3 / 18 | 16 cases: 13 passed / **3 failed**; 186 assertions: 165 / **21 failed** | 21 | R-B1 (11), R-B3 (2), R-B4 (8); R-B2 vacuous |
| `eternitype_cache_test` | 8 / 9 | 15 cases: 7 / **8 failed**; 162 assertions: 153 / **9 failed** | 9 | C1, C4, C7, C9 (2), C12, C13, C14, C15 |
| `eternitype_score_compat_test` | 1 / 1 | 13 cases: 12 / **1 failed**; 321 assertions: 320 / **1 failed** | 1 | case 1 |
| `ctest` | 11/14 | **11/14** | 8 | reading_index, cache, score_compat only |

Logs: `/tmp/opencode/reading_index_16c.log`, `cache_16c.log`,
`score_compat_16c.log`, `ctest_16c.log`.

Per-assertion details (all for the intended reasons):

- C1 `identity.filterVersion == kBadReadingFilterVersion` → `0 == 1`.
- C4/C7/C9×2/C12 `numReadings == 1068848` → `1151411 == 1068848`.
- C13 `loadReadingIndex(stale filterVersion)` succeeds at RED → `!true`.
- C14 `restored.metrics().badReadingFiltered` → `0 == 84727`.
- C15 `loadReadingIndex` succeeds after the `@6→1` patch → `!true`
  (the `@14` patch check passes at RED for the modelFileSize reason above).
- R-B1 all 11 pairs → isBad false; R-B3 `badReadingFiltered` `0 == 84727` and
  `distinctReadings` `1151411 == 1068848` (`totalEntries` passes); R-B4 all 8
  base ids still present in `exactSearch`.

## Deviation: reading_index assertions 21 vs predicted 18

§C.6 predicted `3 failed cases / 18 assertions`. Observed 3 cases / 21
assertions. Decomposition:

- R-B1 = 11 (8 base pairs + `ＥＬＬＥ:エル` + `Ｓ:しょうわ` + `ＡＫＩＲＡ:あきら`,
  one assertion per pair)
- R-B3 = 2 (`badReadingFiltered`, `distinctReadings`; `totalEntries` is green)
- R-B4 = 8 (the complete base-8 enumeration, one assertion per id)

Total 21. The predicted 18 equals `8 + 2 + 8`, i.e. it counts R-B1 as the 8
base records only; the sentence that follows ("the 8 base records +
`ＥＬＬＥ:エル` + one `Ｓ:しょうわ`-class single-letter + one akira-class
near-miss; count assertions as written") adds three assertions without
updating the total. Case count, the set of failing cases, and R-B2's vacuity
all match the prediction; only the derived assertion count differs. No test
was weakened to force 18.

## R-B2 contradiction (needs Lead arbitration before C-GREEN)

R-B2 is specified to expect `false` for `Ｐｉ:ぴ` and `Ｔｈｅ．．．:ザ` as
"KEEP-class" pairs. Under the frozen union this is impossible:

- Live records (verified scan): `id=1284563` — precisely
  `surf='Ｐｉ' read='ぴ' autogen=1`; `id=1305089 surf='Ｔｈｅ．．．' read='ザ'
  autogen=1` (`probe_badreading_run.log:13,16`).
- Both surfaces are Latin-only (U+FF30/U+FF49, U+FF34/U+FF48 U+FF0E…), so both
  satisfy R-F4b (`isLatinOnly && autogenMarker`).
- R-F4b is defined as exactly "F4 && marker" in `probe_f4refine.cpp` (the
  probe has no extra pos/reading gate: `bitsOf` sets `b|=2u` iff `vMark`), and
  its 84,703 flags equal *all* F4 records with the marker (probe §3a/§3b). The
  84,727 union therefore already contains these two ids.
- The user directive m1424 quoted in `INVESTIGATE-badreading.md:115-116`
  names `Ｐｉ:ぴ` explicitly as a record to **remove**, not keep; the refine
  report's KEEP class (§4c) is the 86 marker-less multi-letter records
  (ASEAN/NAFTA/ｋＨｚ/ICOT/APEC/…), not `Ｐｉ`/`Ｔｈｅ`.

The tests are written literally as instructed: both pairs are asserted with the
live record's `autogenMarkerOf`, so they pass at RED (stub + unwired marker)
but would fail two R-B2 assertions at C-GREEN. Recommended resolution (Lead
choice): move `Ｐｉ:ぴ` and `Ｔｈｅ．．．:ザ` from R-B2 to R-B1 (they are
F4b flags), leaving R-B2 at 9 pairs; or, if they are meant to exercise only the
marker-independent R1k/R2/R3 base rules, state that explicitly and assert them
with `autogenMarker == false`. The R-B3 counts (84,727 / 1,068,848) already
assume they are excluded, so keeping them in R-B2 contradicts those pins.

## Judgment calls recorded

- **R-B1 shape**: one `CHECK(allFlagged)` per pair; `ＥＬＬＥ:エル` resolves to
  two live records (254741, 254742) and both must be flagged, so the pair stays
  one assertion. Records are selected by (surface, reading) over the shared
  fixture; ids are printed only via `INFO`.
- **R-B2 shape**: live record(s) when the pair exists (all except
  `東京大学:とうきょうだいがく`, which has no live record in this model — the
  engine's `東京大学` chain is 東京 id 259843 + 大学 id 95180), else the raw
  pair with `autogenMarker=false`. This keeps the "pass by construction" pair
  testable without a pinned id.
- **R-B4 shape**: ids are derived live from the 8 base pairs (no id literals),
  `REQUIRE(size == 8)` pins the enumeration width against
  `probe_badreading2_run.log`, then each id must be absent from
  `exactSearch(normalize(reading))`.
- **C1**: two checks — `kBadReadingFilterVersion == 1` (passes at RED) and
  `identity.filterVersion == kBadReadingFilterVersion` (fails at RED). Keeping
  the constant-value pin separate preserves the predicted single failed
  assertion.
- **C13/C14/C15**: one discriminating assertion each (C13 stale-identity load
  rejection; C14 round-trip `badReadingFiltered == 84727`; C15 legacy-framing
  load rejection), with rebuild/reload checks that pass at RED so the failed
  assertion count matches the prediction (9).
- **C15 honesty note**: the `@14` malformed-file check is RED-vacuous (fails
  load through `modelFileSize`); it becomes the filterVersion-framing check only
  after GREEN. The `@6→1` check is the RED discriminator.
