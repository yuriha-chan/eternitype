# Implementation Notes — Unit 5 RED (RnnScorer::load + buildVocabMap)

Task: TDD RED for `RnnScorer` (IMPLPLAN-5-rnn-adapter.md). Edited files:
`tests/rnn_scorer_test.cpp` (12 TEST_CASEs) and this note. No header, `src/`,
or `CMakeLists.txt` changes; the honest stub `src/scorer/rnn_scorer.cpp` was
left untouched.

## Cases written (C1–C12 per §6)

Order-independent: every lookup scans `surface`/`reading`/`baseform` plus
`at()` fields, exactly like `tests/morphemes_test.cpp`; no assertion depends on
record id order or enumeration order.

| Case | Test name | §6 assertions |
|------|-----------|---------------|
| C1 | load rejects a null env | `load(nullptr, &scorer)` non-Ok (local scorer). |
| C2 | load rejects a default-constructed env | default `JumanppEnv` (no `loadModel`), `load(&env, &scorer)` non-Ok. |
| C3 | header observability | `layerSize()==96`, `vocabSize()==156741`, `maxentOrder()==3`, `unkId()==11`. |
| C4 | config observability | `nceConstant()`/`nceBias()` ≈ 5.62844432562 (eps 1e-5), `unkConstantTerm()` ≈ -3.4748115191, `unkLengthPenalty()` ≈ -2.92994951022, `eosSymbol()=="</s>"`, `unkSymbol()=="<unk>"`, `rnnFieldNames()=={"baseform","pos"}`. |
| C5 | unloaded scorer reports zero size | default `RnnScorer`: `layerSize()==0`. |
| C6 | buildVocabMap rejects bad inputs | unloaded scorer + valid dic → non-Ok; loaded scorer + null dic → non-Ok. |
| C7 | same key shares one RNN vocab id | scan `(reading=="きょう" && baseform=="今日")`; `REQUIRE(hits >= 2)`; every hit `rnnId==4104`. |
| C8 | known morphemes map to their vocab ids | `(surface=="行く" && reading=="いく")`→581; `(surface=="医者" && reading=="いしゃ")`→59415; `(surface=="は" && reading=="は" && pos==9)`→5; `(surface=="に" && reading=="に" && pos==9)`→4. Each block: `REQUIRE(found)`, per-hit `CHECK(rnnId==expected)`. |
| C9 | vocab stats are internally consistent | `stats.total == dic.size()`; `stats.knownHits + stats.knownMisses == stats.total`. Deliberately does NOT pin `knownMisses==0` (§6). |
| C10 | buildVocabMap is idempotent | second `buildVocabMap` on the shared dic → Ok; 行く/いく still 581; fresh `RnnVocabStats` counters equal the fixture's first-run counters. |
| C11 | every record is mapped | count `at(i).rnnId == 0`; `REQUIRE(unmapped == 0)`. |
| C12 | load honors config overrides | separate scorer, `RnnLoadConfig{-7.5f, -1.25f, -0.5f}` → `nceConstant()==-7.5f`, `unkConstantTerm()==-1.25f`, `unkLengthPenalty()==-0.5f` (exact `==`: values are exactly representable). |

## Fixture design (§2.12, §7)

One function-local `static SharedFixture` returned by `shared()` (non-const:
C10 re-runs `buildVocabMap(&fx.dict)`). Constructor, once per process:

1. `env.loadModel(JUMANPP_IME_TEST_MODEL)`, stored in `envOk`;
2. `MorphemeDictionary::load(&env, &dict)`, stored in `dicOk`;
3. `RnnScorer::load(&env, &scorer)`, stored in `loadOk`;
4. one `scorer.buildVocabMap(&dict, &stats)`, Status stored in `mapStatus`
   but NOT required (per the task: the stub honestly fails it).

Cases gate on `REQUIRE(fx.loadOk)` / `REQUIRE(fx.dicOk)` / `REQUIRE(fx.envOk)`
as their own preconditions and then assert the §6 content. No case gates on
`mapStatus`, so an unbuilt map surfaces as the case's own id/stat/coverage
assertions (e.g. `rnnId==0` at the mapped record, `stats.total==0`) rather
than as one opaque early failure; `mapStatus` is retained for diagnosis only.
Catch2 v2 runs sequentially, so the lazy singleton is safe and the expensive
load/enumeration/map happens once.

## Observed honest RED

Build (stale-binary guard) — `cmake --build build/ime`:

```
BUILD-EXIT=0
```

Binary — `./build/ime/ime_rnn_test`:

```
test cases: 12 |  2 passed | 10 failed
assertions: 56 | 29 passed | 27 failed
TEST-EXIT=27
```

`TEST-EXIT=27` equals the failed-assertion count (Catch2 v2 semantics). Failed
cases: C1, C2, C3, C4, C7, C8, C9, C10, C11, C12 (10). Passed: C5, C6 (2).
Per-case failed assertions: C1=1, C2=1, C3=4, C4=7, C7=2, C9=1, C10=2, C11=1,
C12=3, plus C8=5 (行く 1, 医者 1, は 1, に 2), totalling 27.

Representative expansions (stub reports 0/""/no mutation):
`0 == 96`, `0.0f == Approx(5.6284443256)`, `"" == "</s>"`,
`0 == 4104`, `0 == 1778692`, `REQUIRE(1778692 == 0)` (unmapped).

ctest — `ctest --test-dir build/ime`:

```
1/5 ime_normalize_test ............... Passed
2/5 ime_morphemes_test ............... Passed
3/5 ime_reading_index_test ........... Passed
4/5 ime_cache_test ................... Passed
5/5 ime_rnn_test .....................***Failed
80% tests passed, 1 tests failed out of 5
CTEST-EXIT=8
```

4/5 with only `ime_rnn_test` failing, exactly the expected honest-RED shape;
the other four suites stayed 100% green (no regression → no STOP condition).

## §5 ground-truth cross-check (no discrepancy)

The RED run independently confirms the preconditions the assertions rely on;
nothing in §5 looked wrong, so no STOP was raised:

- C7 found exactly 2 records for `(reading きょう, baseform 今日)` (two
  per-hit failures ⇒ two matching records), satisfying `REQUIRE(hits >= 2)`
  and matching §5's “2+ records”.
- C8's `REQUIRE(found)` passed for all four probes: 行く/いく (1 record),
  医者/いしゃ (1), は/pos 9 (1), に/pos 9 (2). So the scans do reach those
  records; only `rnnId` is 0 (unmapped stub).
- C11 counted 1,778,692 records with `rnnId==0`, equal to `dict.size()`
  (also shown by C9: `0 == 1778692`), consistent with §5/Unit-3 totals.
- `loadModel` printed the expected `Loaded RNN model header: ...` line to
  stderr; harmless and tolerated as in prior units.

## Why C5 and C6 pass trivially (stub semantics)

- C5: the stub's `layerSize()` returns 0 for any scorer, loaded or not, so
  the §6 assertion for an unloaded scorer passes. This case cannot distinguish
  the stub from a real implementation; it guards against a future
  implementation leaking a nonzero layer size before `load`.
- C6: the stub checks `dic == nullptr` first (→ `InvalidParameter`) and
  otherwise returns `InvalidState` because `data_` is never created (the stub
  `load` returns Ok without populating `data_`). Hence both halves — unloaded
  scorer + valid dic, and (stub-)loaded scorer + null dic — return non-Ok and
  pass. In GREEN the two halves exercise the real null-check and
  not-loaded-check respectively. This is the Unit-4 C2/C6 precedent noted in
  §7, and is acceptable.

## Judgment calls

1. **`mapStatus` stored, not required.** Per task text, the fixture's single
   map call stores its Status but no case asserts it; mapping-dependent cases
   assert §6's own content with `REQUIRE(fx.loadOk)` as the only shared
   precondition. This keeps RED output diagnostic per case (ids/coverage fail
   visibly) instead of collapsing C7–C11 into one precondition failure.
2. **`REQUIRE(found)` / `REQUIRE(hits >= 2)` for scans, `CHECK` per hit.**
   A missing probe record is a hard precondition failure; a wrong id on a
   found record is a per-record check, so multiple homophones are all
   validated without stopping at the first mismatch.
3. **C8 `に` has two matching pos-9 records** in this dictionary (observed
   via the two `rnnId==4` failures); both are CHECKed, consistent with §6's
   “every hit” intent for C7 and C8's same-key sharing.
4. **C10 mutates the shared dic by re-running the map**, which §2.11 declares
   idempotent/re-runnable. The re-run's counters are compared to the
   fixture's first-run counters (not to hard-coded numbers), so GREEN does not
   depend on the unprobed full-dictionary `knownMisses` value.
5. **`Catch::Detail::Approx`** is used in C4 because the vendored Catch2
   v2.13.10 exposes `Approx` as `Catch::Detail::Approx` plus a global
   `using`; `Catch::Approx` does not name it. Epsilon 1e-5 per §6. C12 uses
   exact `==` because §6 specifies it and -7.5/-1.25/-0.5 are exactly
   representable.
6. **C5 asserts only `layerSize()==0`** as §6 specifies; no extra unloaded
   getter assertions were added, to keep the matrix faithful.
7. Fixture accessor returns a non-const reference solely because
   `buildVocabMap(MorphemeDictionary*)` needs a mutable dictionary (C10);
   production call sites are unaffected.
8. Helpers `isSurface`/`isReading`/`isBaseform` take `StringPiece` by value;
   string literals convert via `StringPiece`'s literal-array constructor only
   at the call site, so a `const char*` parameter would not compile.
