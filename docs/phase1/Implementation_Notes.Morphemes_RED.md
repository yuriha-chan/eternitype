# Implementation Notes — Unit 2 Morphemes, RED step

Status: **BLOCKED before writing TEST_CASEs.** No changes were made to
`tests/morphemes_test.cpp`. Two §6/§5 expectations are contradicted by the
pinned model, and one §6/§4 representation conflict affects the numeric
assertions. Per IMPLPLAN-2 §7 ("If a ground-truth expectation in §5 looks wrong
while writing tests, STOP and report"), I am reporting instead of encoding
expectations that a correct GREEN implementation could never satisfy.

## Verification method

A throwaway probe (`/tmp/opencode/probe.cpp`, outside the repo) enumerated the
dictionary with exactly the REPORT-B/§4 traversal
(`fieldByName` + `StringStorageTraversal` over the surface field + trie
`step` + `readOnePtr`/`fillEntryData`), then converted the raw feature values
to external Juman ids with `jumandic::JumandicIdResolver::dicToJuman`, and
cross-checked with the stock binary
(`build/stock/src/jumandic/jumanpp_v2 --model=third_party/jumanpp/model/jumandic.jppmdl`).
The model resolves to 1,778,692 records, so the `size() > 50000` sanity bound
(§6 case 2) holds.

## Discrepancy A (fatal, §6 case 8 / §5 structural fact): surface 行く does not have a ゆく reading

§6 case 8 requires "≥2 morphemes with `surface()==行く`; one has reading いく +
conjType 3, another reading ゆく + conjType 2." That is impossible against the
pinned model:

- Exactly **one** record has surface `行く`: reading `いく`, baseform `行く`,
  external (pos, subpos, conjType, conjForm) = (2, 0, 3, 2).
- The `ゆく` record has surface `ゆく`, reading `ゆく`, baseform `ゆく`,
  external ids = (2, 0, 2, 2). It is not a record under surface `行く`.
- Stock binary confirms: `行く いく ... 子音動詞カ行促音便形 3`, and
  `ゆく ゆく ゆく ... 子音動詞カ行 2`.

The two reading/conjugation pairs exist, but on *different* surfaces, so the
"same surface, multiple readings" intent of case 8 is not realizable with
`行く`. A genuine same-surface multi-reading example in this model is
`今日` (readings `きょう` and `こんにち`), which is already used by case 4.

## Discrepancy B (§6 case 7): "all pos==6, subpos==1" over reading はし is false

Reading `はし` has 7 records, including verbs:
`はし`(base はしる), `走`(base 走る) — external pos = 2 (動詞) — alongside the
noun homophones `橋`, `端`, `箸` (and `はし`, `ハシ`) at pos 6 / subpos 1.
So the literal "all morphemes with `reading()==はし` have pos==6, subpos==1"
fails on a correct implementation. §5 only states that 橋/端/箸 each have
pos=6, subpos=1, which is true. The case-7 assertion should be scoped to the
named homophones (or the noun homophone set), not every はし record.

## Discrepancy C (representation, affects §6 cases 3–7 / §4): raw values are string-storage pointers, not Juman ids

§4 copies `feats[posField->idxInEntry]` etc. straight into the `Morpheme`. But
`pos`, `subpos`, `conjtype`, `conjform` are string columns
(`jumandic_spec.cc:33-36`); their feature value is a pointer into the field's
string storage. Measured raw values vs. §5 external ids:

| word | raw (pos, subpos, ct, cf) | §5/header expects (ext) |
|------|---------------------------|--------------------------|
| 医者 | (1, 1, 0, 0) | (6, 1, 0, 0) |
| 今日/きょう | (1, 13, 0, 0) | (6, 10, 0, 0) |
| 行った/いった | (2, 0, 39, 6) | (2, 0, 3, 10) |
| 読んだ/よんだ | (2, 0, 16, 6) | (2, 0, 9, 10) |

The header comment (`名詞=6`) and §5/§6 clearly intend the external Juman ids,
so the tests will assert 6/1/3/10/etc. A GREEN implementation that follows §4
literally would store 1/1/39/6 and fail. GREEN needs an explicit raw→external
conversion (`jumandic::JumandicIdResolver::dicToJuman`, initialized from the
`DictionaryHolder`) between `feats[...]` and the `Morpheme` fields. This must be
resolved before the value assertions are fixed.

## Minor observation: cases 9–11 pass vacuously against the empty stub

§7 predicts "cases 2–11 fail" against the empty stub, but cases 9, 10 and 11
are universal quantification over an empty range and would pass trivially. To
keep RED honest they need a non-vacuity precondition (e.g.
`REQUIRE(dict.size() > 50000)` or `REQUIRE(dict.size() > 0)`) before the loop.
That precondition is not written in §6, so it is a judgment call to confirm.

## What I need from Lead

1. Ruling on case 8: replace the impossible surface-行く claim with either a
   genuine same-surface multi-reading pair (e.g. 今日 きょう/こんにち) or the
   two true records (行く/いく/ct 3 and ゆく/ゆく/ct 2) without the shared-surface
   claim.
2. Ruling on case 7: scope "all pos==6, subpos==1" to 橋/端/箸 (or the noun
   homophones), not all reading-はし records.
3. Confirm the `pos`/`subpos`/`conjType`/`conjForm` representation is the
   external Juman id (so GREEN converts via `JumandicIdResolver`).
4. Confirm the non-vacuity precondition for cases 9–11.

No RED run was performed because no TEST_CASEs were added.

---

# RED run after the amended plan (2026-12-10)

Lead amended IMPLPLAN-2 (§2.9 external POS ids, §4 resolver conversion,
§5 corrected ground truth, §6 cases 4-8/9-11, §7 expectations). With those
rulings in place I wrote all 12 TEST_CASEs in `tests/morphemes_test.cpp` only;
no header, source or CMake file was touched.

## Tests written (12 TEST_CASEs)

1. load succeeds (model load + `MorphemeDictionary::load` both `isOk`).
2. `size() > 50000`.
3. 医者: reading いしゃ, baseform 医者, pos 6, subpos 1, conjType 0, conjForm 0,
   `id ==` scan index.
4. 今日 existence-scoped to reading きょう, baseform 今日, pos 6, subpos 10.
5. 行った existence-scoped to reading いった, baseform 行く, pos 2, conjType 3,
   conjForm 10.
6. 読んだ: reading よんだ, baseform 読む, pos 2, conjType 9, conjForm 10.
7. reading はし scoped to surfaces {橋, 端, 箸}: each pos 6/subpos 1/ct 0/cf 0
   and `>= 3` such records, plus `>= 1` reading-はし record with pos 2.
8. 今日: `>= 2` records, distinct ids, reading set includes きょう and こんにち.
9. `REQUIRE(size() > 50000)` then all `surface(i)` non-empty.
10. `REQUIRE(size() > 50000)` then all `rnnId == 0 && !isUnknown`.
11. `REQUIRE(size() > 50000)` then all `at(i)` valid / `surface(i)` non-empty,
    and ids form exactly 0..size-1 (range + uniqueness scan).
12. Fresh env, bogus model path: `loadModel` non-Ok, then
    `MorphemeDictionary::load` must return non-Ok.

Judgment calls (all within the amended matrix): cases 4/5 use a combined
predicate to stay order-independent (§2.7); cases 9-11 accumulate violation
counters instead of a `CHECK` per record (1.78M records); case 11 uses a
`std::vector<bool>` seen-set for the uniqueness scan; the bogus path is a
fixed literal under `/nonexistent/`.

## Build

`cmake --build build/ime -j 2` succeeded (only the pre-existing jpp
`std::uncaught_exception` deprecation warnings).

## Observed RED

Command: `./build/ime/ime_morphemes_test` (exit code 11).

```
test cases: 12 |  1 passed | 11 failed
assertions: 34 | 23 passed | 11 failed
```

Per case, all 11 failures are honest against the empty stub:

- case 1 PASSES (stub `load()` returns Ok on a valid env — acceptable per §7).
- case 2: `CHECK(dict.size() > 50000)` → `0 > 50000`.
- cases 3/4/5/6: `REQUIRE(found)` → false (no records enumerated).
- case 7: `REQUIRE(homophones >= 3)` → `0 >= 3`.
- case 8: `REQUIRE(indexes.size() >= 2)` → `0 >= 2`.
- cases 9/10/11: `REQUIRE(dict.size() > 50000)` → `0 > 50000` (non-vacuity
  precondition, as ruled).
- case 12: `CHECK(!MorphemeDictionary::load(...).isOk())` → false (stub returns
  Ok unconditionally).

`loadModel` with the bogus path correctly returned non-Ok, so case 12 reaches
the `load()` assertion as intended.

After GREEN (resolver conversion + enumeration) the expectations above match
the §5 probe table and should pass without further test edits.
