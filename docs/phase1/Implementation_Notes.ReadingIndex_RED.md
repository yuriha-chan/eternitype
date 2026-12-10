# Implementation Notes — Unit 3 RED (ReadingIndex trie)

Task: TDD RED for `ReadingIndex` (IMPLPLAN-3-reading-index.md). Only file
edited apart from this note: `tests/reading_index_test.cpp`. No header, `src/`,
or `CMakeLists.txt` changes. The stub `src/dictionary/reading_index.cpp` was
left untouched (build → Ok + empty index; searches → `{}`).

## Cases written (C1–C12 per §6)

All cases use Catch2 v2 `TEST_CASE` / `REQUIRE` / `CHECK` in the existing
file style. Behavioral only: public API plus `MorphemeDictionary` and
`normalize` / `toUtf8` as the oracle. No stock jumanpp call. No assertion
depends on match order — every check scans the returned vectors/ids.

| Case | Test name | What it asserts |
|------|-----------|-----------------|
| C1 | empty dictionary yields an empty index | `build(MorphemeDictionary{}, &idx)` is Ok; `empty()`; `numReadings()==0`; all 7 metric fields `==0`; `commonPrefixSearch(U"あ",0)` empty. Local, no model. |
| C2 | real build populates the index | `!empty()`; `numReadings() > 10000`; `totalEntries == 1778692`; `totalEntries == dic.size()`. |
| C3 | はし homophones resolve through the dictionary | `exactSearch(U"はし").size() >= 3`; every id `< dic.size()`; `normalize(dic.reading(id)) == U"はし"`. |
| C4 | absent readings and never-leading codepoints miss | `exactSearch(U"ねこぱらぱら")` empty; `commonPrefixSearch(U"\u0660\u0660\u0660",0)` empty. |
| C5 | commonPrefixSearch over a full reading | `commonPrefixSearch(U"はし",0)` contains a match with reading `U"はし"` and `morphemes.size() >= 3`; for every match `input.compare(0, m.reading.size(), m.reading) == 0`. |
| C6 | commonPrefixSearch from a mid-string offset | input `U"きょうはし"`, offset 3: contains reading `U"はし"` with `>=3` ids; every match satisfies `input.compare(3, m.reading.size(), m.reading) == 0`. |
| C7 | partial-reading tail | input `U"はしっこ"`, offset 0: at least one match; every `m.reading.size() <= input.size()`; matches with reading `U"はし"` have `>=3` ids. |
| C8 | boundary offsets yield empty results | offset `== size` empty; offset `== size+1` empty; `commonPrefixSearch(U"",0)` empty. |
| C9 | conjugated reading resolves to 行った | `exactSearch(U"いった")` non-empty; ≥1 id with `dic.surface(id).str() == toUtf8(U"行った")`. |
| C10 | build metrics are internally consistent | `duplicateReadingSurface >= 2`; `rnnMappingFailed == 0`; each other metric `<= totalEntries`. |
| C11 | exactSearch is consistent with dictionary readings | probes `{U"はし", U"きょう", U"いった"}`: exactSearch non-empty for each; every id has `normalize(dic.reading(id)) == probe`. |
| C12 | null out-parameter is rejected | `build(dic, nullptr)` is non-Ok. Local, no model (default `MorphemeDictionary`). |

Ground-truth values taken verbatim from §5: 1,778,692 entries; はし ≥3 (7);
ねこぱらぱら exact miss; U+0660 never leads a reading; きょう = 3 codepoints;
行った → いった; はしっこ has ≥1 prefix. きう is never asserted; no ASCII or
exotic-symbol no-match probe is used.

## Fixture design (§2.10)

One function-local `static const SharedFixture` returned by `shared()`. Its
constructor runs, once per process:

1. `JumanppEnv::loadModel(JUMANPP_IME_TEST_MODEL)`,
2. `MorphemeDictionary::load(&env, &dict)`,
3. `ReadingIndex::build(dict, &index)`.

`ok` records success; each model-dependent case does `REQUIRE(fx.ok)` first.
Catch2 v2 runs sequentially, so the lazy singleton is safe and the expensive
load/build happens once instead of per case. `ReadingIndex` is non-copyable /
non-movable, so it is constructed in place as a member (never copied). C1 and
C12 construct their objects locally without the model. C8 uses the shared
index so the boundary checks are exercised against a populated index in GREEN
(per task, only C1/C12 are local).

The RNN header line printed by `loadModel`
(`Loaded RNN model header: ...`) is expected noise, not a failure.

A small helper `normalizeReading(StringPiece)` calls `ime::normalize` with a
`std::string_view` built from the piece's data/size, so C3/C11 compare the
dictionary reading against the probe with the same normalizer used by `build`.

## Observed RED (run locally)

Command: `./build/ime/ime_reading_index_test` after
`cmake --build build/ime --target ime_reading_index_test` (Release).

```
test cases: 12 |  4 passed |  8 failed
assertions: 49 | 35 passed | 14 failed
```

Failing cases exactly as predicted by §7 — C2, C3, C5, C6, C7, C9, C10, C11:
- C2: `CHECK_FALSE(empty())`, `numReadings()>10000`, `totalEntries==1778692`,
  `totalEntries==dic.size()` all fail (0 vs expected).
- C3: `ids.size() >= 3` fails (0).
- C5: `REQUIRE(foundHashi)` fails.
- C6: `REQUIRE(foundHashi)` fails.
- C7: `CHECK_FALSE(matches.empty())` and `CHECK(foundHashi)` fail.
- C9: `REQUIRE_FALSE(ids.empty())` fails.
- C10: `duplicateReadingSurface >= 2` fails (0).
- C11: `CHECK_FALSE(ids.empty())` fails for all three probes.

Trivially passing against the stub: C1, C4, C8, C12 (stub returns Ok + empty
index; searches return `{}`), mirroring Unit-2 case 1. Total: 14 failed
assertions / 49.

If any of these observations diverge from the plan the correct action is to
stop and report, not to edit the expectations. The observed result matches
§7 exactly.

## Judgment calls (spec-silent choices)

- **U+0660 probe spelling**: wrote `U"\u0660\u0660\u0660"` instead of the
  literal Arabic-Indic glyphs. Semantically identical to `U"۶۶۶"` (three
  U+0660) and avoids any source-encoding ambiguity.
- **C6 extra guard**: added `REQUIRE(input.size() == 5)` to pin the §5 fact
  `きょう` = 3 codepoints and document why offset 3 addresses `はし`. It is
  model-independent and passes trivially; it does not change any §6
  expectation.
- **Out-of-range id guards**: C3/C9/C11 do `CHECK(id < dic.size())` and then
  guard the access behind `if (id < dic.size())`, so a faulty implementation
  reports a failed assertion instead of tripping `MorphemeDictionary::at()`'s
  range assert. The required assertions (`>=3`, surface, normalized reading)
  are unchanged.
- **C7 severity**: `foundHashi` is checked with `CHECK`, not `REQUIRE`, so the
  "no match longer than input" loop checks still report if the reading is
  absent.
- **C10 coverage**: "every field ≤ totalEntries" is checked for the six fields
  other than `totalEntries` itself. `duplicateReadingSurface == 0` is still
  `<= totalEntries`, so that check passes against the stub; the honest RED for
  C10 comes from `duplicateReadingSurface >= 2`.
- **Skeleton header comment preserved**: the file's pre-existing comment still
  says the file "currently holds the includes only". Per the preserve-comments
  rule it was left verbatim even though the TEST_CASEs now follow it; Lead may
  choose to refresh it in GREEN.
