# Implementation Notes — Form-Legality RED (Unit 21, Phase 6)

Scope executed: RED phase only, per `docs/phase6/SPEC-RED-21-form-legality.md`
and `docs/phase6/IMPLPLAN-21-form-legality.md` §2, §6, §9.

Files written:

- `tests/form_legality_test.cpp` (replaces the skeleton placeholder with FL-1..FL-9)
- `tests/decoder_test.cpp` (adds FakeCells + synthetic FormTableView + DC-1..DC-14)
- `tests/engine_test.cpp` (adds LiveFormFixture + the §6.3 live case)
- `docs/phase6/Implementation_Notes.FormLegality_RED.md` (this file)

No `src/`, `include/`, or `CMakeLists.txt` file was edited.

---

## 1. Commands used

```sh
cd /workspace/eternitype
export PATH="$HOME/.local/bin:$PATH"
cmake --build build/eternitype -j 2 > /tmp/opencode/red21_build.log 2>&1; echo "BUILD_EXIT=$?"
./build/eternitype/eternitype_form_legality_test; echo "FL_EXIT=$?"
./build/eternitype/eternitype_decoder_test; echo "DC_EXIT=$?"
./build/eternitype/eternitype_engine_test; echo "EG_EXIT=$?"
ctest --test-dir build/eternitype --output-on-failure > /tmp/opencode/red21_ctest.log 2>&1; echo "CTEST_EXIT=$?"
```

`BUILD_EXIT=0` was observed before any test observation. `ctest` also needs
the PATH export in this environment (`ctest` is at `~/.local/bin/ctest`).

## 2. Actual totals

| binary | cases | passed | failed | assertions | passed | failed | exit |
|---|---:|---:|---:|---:|---:|---:|---:|
| `eternitype_form_legality_test` | 9 | 2 | 7 | 54 | 31 | 23 | 23 |
| `eternitype_decoder_test` | 37 | 29 | 8 | 274 | 265 | 9 | 9 |
| `eternitype_engine_test` | 28 | 27 | 1 | 1366 | 1364 | 2 | 2 |
| `ctest` | 15 targets | 12 | 3 | — | — | — | 8 |

`ctest` failures: `eternitype_decoder_test`, `eternitype_engine_test`,
`eternitype_form_legality_test`. The other 12 targets pass. All 23 existing
decoder cases and all 27 existing engine cases stay green, so the null
optional-pointer path did not regress.

## 3. Per-case predictions vs observations

### 3.1 `tests/form_legality_test.cpp`

| case | assertion intent | predicted RED shape (§6.1) | OBSERVED |
|---|---|---|---|
| FL-1 | unknown id is the default legit row | passes trivially | PASS |
| FL-2 | verdicts 101/106/105/102 + `classPenalty` 4/2/10/10 | fails (classPenalty 0) | FAIL — record rows also default-legit; 7 failed assertions |
| FL-3 | licence exposure on 102/105, none on 101 | fails (licenceCount 0) | FAIL — 102 count 0; REQUIRE on non-null licences aborts after 2 failures |
| FL-4 | exact host match / mismatch | fails (hostMatches false) | FAIL — first true assertion false |
| FL-5 | wildcard host row matches conjType 1/10/16 | fails | FAIL — 3 true assertions false |
| FL-6 | out-of-range host row is defensive | may already pass (stub returns default) | **PASS (deviation; see STOP-1)** |
| FL-7 | generated spot checks 8995/16296/58 | fails (empty table) | FAIL — 8995 verdict/count, no て-suppressed licence, 58 hostRow == `kNoHostRow`; 4 failures |
| FL-8 | generated counts 2488/632/29 + ascending | fails (0 vs 2488/632) | FAIL — 3 count failures; ordering loops vacuous over an empty table |
| FL-9 | split-て fallback + non-covered alias | fails (hostMatches false) | FAIL — the 3 true assertions false; the 2 negative checks pass |

### 3.2 `tests/decoder_test.cpp` (new cases only)

Synthetic fixture: records 101–110, host rows 0/1, attachments `{103→0,110→1}`,
`kSuppressedPenalty`/`kIllegitPenalty` constants; all new cases use
`rnn_weight = 0`, `linear_weight = 0`, `local_weight = 1` (except DC-13 = 2).

| case | chain | expected `local_score` | predicted RED shape | OBSERVED |
|---|---|---:|---|---|
| DC-1 | 1×101 (suppressed) | −4 | fails (skeleton 0) | FAIL |
| DC-2 | 102→104 (licence x) | 0 | predicted fail (assumed entry-charging) | **PASS (deviation; STOP-2)** |
| DC-3 | 102→108 (no licence) | −10 | fails | FAIL |
| DC-4 | 107→103 host match | 0 | passes trivially | PASS |
| DC-5 | 104→103 host mismatch | −10 | fails | FAIL |
| DC-6 | same as DC-5, not −20 | −10, not −20 | fails | FAIL (local 0 vs −10) |
| DC-7 | 101→104 no double charge | −4 | fails | FAIL |
| DC-8 | 1×102 deferred final | −10 | fails | FAIL |
| DC-9 | 1×105, final licence unchecked | −10, not −4 | fails | FAIL |
| DC-10 | empty candidate | 0 | passes | PASS |
| DC-11 | 102→synthetic 999 surface x | 0 | passes | PASS |
| DC-12 | 1×103 first-morpheme host | 0 | passes | PASS |
| DC-13 | 1×101, local_weight 2 | local −4, score −8 | fails | FAIL (0/0; 2 assertions) |
| DC-14 | 109(て)→110 split-て host | 0 | predicted fail (skeleton ignores fallback) | **PASS (deviation; STOP-2)** |

### 3.3 `tests/engine_test.cpp` live case

Input `いるかがおよぐきれいなうみ`, `beam_width = 256`, `nbest = 64`,
default weights. Bad candidate located by surface substring `切れい`
(observed at index 12, unsplit-id chain
`イルカ/が/泳ぐ/切れ(63236)/い(58)/なう/味`). Clean-gold located by surface
equality `イルカが泳ぐきれいな海` plus the host-violation scan.

| assertion | predicted RED shape | OBSERVED |
|---|---|---|
| adjacent `切れ(63236) → い(58)` exists | found | PASS |
| `record(58).hostRow != kNoHostRow` | (not predicted as a separate failure) | FAIL — 0xffffffff (empty skeleton table) |
| `hostMatches(hostRow, cell(63236), "切れ") == false` | (direct evidence) | PASS vacuously (out-of-range host row) |
| clean-gold found at 256/64 | expected | found, but it is the split `き+れ+い+な` chain because the empty table has no host rows; the G1 guard did not fire in RED |
| `bad->local_score < cleanGold->local_score` | fails (0 < 0) | FAIL — 0.0 < 0.0 |
| `cleanGold->local_score >= 0` | not the predicted first failure | PASS |

## 4. E-Q2 risk outcome (§6.4 / CR-10)

`Unit16 case E-Q2` still passes. The canonical stem candidate it pins is
`走` (surface 走, reading はし), dictionary id **255838**. That id is **not**
one of the 100 table lexemes, so its table verdict will be the default
`kLegit` and `hostRow == kNoHostRow`. The provisional G17 stack therefore does
not break E-Q2's `local_score == -stemPenalty` pin.

- Candidate id: `255838`
- Table verdict (future generated table): `kLegit`; `hostRow`: `kNoHostRow`
- Rescoped: **No** (no rescope needed)

Note: the `はし` output contains many other candidates with
`local_score == -3` (two-morpheme compounds carrying one stem penalty), but
E-Q2 only requires at least one such candidate; the non-table `走` satisfies it.

## 5. Judgment calls

1. **FL-5 needs a fourth host row.** §6.1's suggested fixture only defines
   host rows 0–2; FL-5 requires a `{pos=2, kAnyConjType, conjForm=3}` row. I
   appended host row 3 `{2, kAnyConjType, 3, false}` for FL-5. This does not
   change any other case's row indices (0, 1, 2 keep their §6.1 meaning).
2. **FL-7 hardcodes the いる record id set** (`58,59,60,61,95,14595,…,58865`)
   to check "every record of a host lexeme has the same host row". These are
   generated-data conformance values, not live engine observations; the §6.1
   case itself names 58 and the property requires knowing the lexeme's ids.
3. **Live fixture surfaces have no unknown generator.** `LiveFormFixture`
   constructs `DictionarySurfaces{dict}` with a null unknown generator. The two
   target candidates are dictionary-only, and the scan only calls `surface()`
   for previous morphemes of host-bearing candidates. This is a live-test-only
   fixture choice; if GREEN ever makes a synthetic morpheme a previous pair,
   this would need an `UnknownMorphemeGenerator`.
4. **The live case locates both candidates before the assertions**, so the G1
   guard fires before assertion 1 when the clean gold is absent, exactly as
   §6.3 requires. `record(58).hostRow` is checked with `CHECK` (not `REQUIRE`)
   so the local-score differential still executes and can be reported.
5. **DC-6 has an explicit not-double check** (`!= -2 * kIllegitPenalty`) in
   addition to the `-10` equality, to pin the "host row is not a class penalty"
   distinction asked for in §6.2.

## 6. STOP items / deviations from §6 predictions

These are reported, not worked around. The tests were not weakened.

- **STOP-1 (FL-6 passes against the skeleton).** §Predicted RED says
  FL-2..FL-9 fail; FL-6 instead passes because the skeleton's `hostRow()`
  already returns the defensive `{kIllegit, nullptr, 0}` and `hostMatches()`
  returns false. The case is not vacuous against GREEN (it still pins the
  defensive path), but its RED shape differs from the prediction.
- **STOP-2 (DC-2 and DC-14 pass, and the §6.2 prediction is internally
  inconsistent).** Both cases expect `local_score == 0.0`. The skeleton decoder
  ignores form legality and produces `0.0`, so they pass. §6.2's predicted RED
  text for DC-2 assumes an entry-charging implementation (`-10 vs 0`) rather
  than the actual skeleton; the SPEC's predicted-fail list also names DC-2 and
  DC-14 even though their own expected column is 0.0. They still have GREEN
  discriminating value (DC-2 rules out entry-charging; DC-14 pins CR-8), but
  they cannot be RED against this skeleton.
- **STOP-3 (`ctest` count differs).** The SPEC prediction says "13/15 targets
  pass"; the actual is **12/15** (15 targets, 3 failures: decoder, engine,
  form_legality). This is an arithmetic inconsistency in the prediction, not a
  test failure.
- **STOP-4 (G1 / CR-12 live-data finding).** At the stated width
  (`beam_width = 256`, `nbest = 64`) the only returned candidate whose surface
  is exactly `イルカが泳ぐきれいな海` is the split chain
  `イルカ / が / 泳ぐ / き / れ / い / な / 海`. The unsplit `きれいな`
  candidates at that width have different surfaces:
  `海豚が泳ぐきれいな海`, `イルカがおよぐきれいな海`,
  `いる夏が泳ぐきれいな海`, `いる个が泳ぐきれいな海`,
  `いる菓が泳ぐきれいな海`; the `イルカ + 泳ぐ + きれいな` combination appears
  only as `イルカが泳ぐ奇麗な海` (kanji 奇麗). Widening to
  `beam_width = 1024`, `nbest = 1000` still returns the exact gold surface only
  as the split chain. Under the empty skeleton table the scan passes that split
  candidate (so RED fails at assertion 3 as predicted), but once the GREEN
  table attaches `い` 58 to its host row, the split chain will fail the scan and
  no clean unsplit candidate with the pinned surface exists. The GREEN run is
  therefore expected to fail at the G1 guard. The test already implements
  §6.3's required behavior (fail with a G1-naming message rather than test the
  split chain); no test change was made.
- **Minor deviation (engine).** In RED the live case also fails the
  `record(58).hostRow != kNoHostRow` check (empty skeleton table), in addition
  to the predicted assertion-3 failure. This is the expected consequence of the
  empty skeleton and is recorded here rather than suppressed.
