# Implementation Notes — Unit 7 §17.2 Score-Compatibility Gate (test-only)

Binding plan: `docs/phase2/IMPLPLAN-7-score-compat-gate.md` (§4 protocol, §5
verified ground truth, §6 matrix).
Scope: `tests/score_compat_test.cpp` only. No production code, no CMake edits,
no other test edits.

## Observed result

- Build: `cmake --build build/ime --target ime_score_compat_test` → **BUILD-OK**
  (clean link; only the pre-existing upstream `std::uncaught_exception`
  deprecation warning from `third_party/jumanpp/src/util/assert.h`).
- `./build/ime/ime_score_compat_test` →
  **13/13 test cases passed, 321 assertions, exit 0** (first observation, as
  expected for this test-only unit; probe10 had already established bit-exact
  agreement).
- `ctest --test-dir build/ime` → **7/7 passed** (units 1–6 unregressed;
  total ~51 s).

Score comparison counts: 37 per-node `CHECK`s (5+1+3+7+2+1+6+3+3+5+1) + 11
EOS `CHECK`s = 48 score `CHECK`s, all `|ours − stock| < 1e-4`. The remaining
assertions are structural `REQUIRE`s (fixture flags, node/dic/unk counts,
record pins, walk preconditions).

## What was implemented

- Shared lazy `SharedFixture` (§2.9): `JumanppEnv` + `MorphemeDictionary::load`
  + `RnnScorer::load` + `buildVocabMap` + `ReadingIndex::build` +
  `JumanppExec::init`, in probe10 order. `JumanppConf` uses the jumandic.conf.in
  values verbatim (nceBias 5.62844432562, unkConstantTerm -3.4748115191,
  unkLengthPenalty -2.92994951022, perceptronWeight 1.0, rnnWeight 0.0176).
  Model path from `JUMANPP_IME_TEST_MODEL`.
- One test-local helper `runGate(fx, input)` centralizes the §4 protocol:
  analyze → forward `nextBoundary`/`nextNode` walk → raw `entryData().row` →
  dic-node match via `normalize(reading)` + `ReadingIndex::exactSearch` + 7
  raw-pointer equality (`found == 1` REQUIRED) → `dict.at(match).rnnId`;
  unk-node `resolveUnknownId(surface)`; `step` per node and `CHECK` against
  `scores()->forPtr(c).at(1)`; final `finish` vs EOS
  `beamData().at(0).ptr → scores()->forPtr(eosPtr).at(1)`.
- Each case C2–C12 reads the returned `GateResult` and performs its own
  structural `REQUIRE`s (counts, dic/unk split, conjugation/id pins).
- C1 pins stats (total=1,778,692; knownHits=447,214; knownMisses=1,331,478)
  and `index.numReadings()==1,151,411`.
- C13 asserts the empty shape only (analyze Ok, `createdBoundaryCount()==3`,
  `path.totalNodes()==0`), with no EOS extraction and no score comparison.

## Judgment calls

1. **Score comparisons vs structural assertions split.** All per-node and EOS
   score checks are `CHECK`; node counts, dic/unk counts, record ids/baseforms
   and walk preconditions (`locate` success, unique row match) are `REQUIRE`.
   The helper returns data instead of asserting case-specific facts, so each
   gate case still owns its structural `REQUIRE`s as required.
2. **`nbnd` typed `u32` and guarded before EOS extraction.** `Lattice::boundary`
   has `i32` and `u32` overloads; `size_t`/`u32` arithmetic was ambiguous, so
   `GateResult::nbnd` is `jumanpp::u32`. `runGate` does `REQUIRE(nbnd > 3)`
   *before* touching `beamData().at(0).ptr`, preserving the §2.6 crash guard.
   C13 never routes through `runGate`, so it never reads the invalid empty
   EOS beam.
3. **Match-derived strings for the pin checks.** `matchedSurface` and
   `matchedBaseform` are captured from OUR dictionary record selected by the
   unique row match, so C4/C9/C10 assert the record-level identity the plan
   describes rather than surface text reprocessed from the lattice.
4. **Path positions.** `GateResult::nodes` is 0-based in FORWARD order. C5's
   "path position 4" becomes index 3 (and requires exactly one unk node, its
   surface `にわにわ`, resolved id 11). C11's first node is index 0.
5. **C9/C10 scan-any-node vs C4 fixed position.** Per §6, C9/C10 require *some*
   node to carry the conjugated pin (scan), while C4 pins the 3rd node (index
   2) directly.
6. **Extra dic/unk count REQUIREs.** C2/C3/C5/C6/C7/C8 additionally require the
   `dic`/`unk` split from §5 where §6 named only the total node count. These
   are structural facts already verified by probe10 and do not change
   comparison behavior. C4/C9/C10/C11 keep the §6-specified count plus pins.
7. **Namespace resolution.** `JumanppExec`/`JumanppConf` live in
   `jumanpp::jumandic` (qualified explicitly); `StringField` lives in
   `jumanpp::core::analysis` (aliased `jana::`).

No hardcoded stock score literals are used as comparison targets; §5 score
values appear only as provenance in the plan, not in the test. All comparisons
use live in-process stock values (stock = arbiter).
