# Implementation Notes — Unit 13 RED (ConversionEngine public API, §13)

Delegation: `docs/phase4/SPEC-RED-13-conversion-engine.md` (E-C1..E-C17).
Binding plan: `docs/phase4/IMPLPLAN-13-conversion-engine.md` §6 matrix, §5
ground truth, §2 contracts.
Files written by RED: `tests/engine_test.cpp` (replaced placeholder) and this
report. Nothing else touched.

## 1. What was built

### 1.1 Fixture

Lazy `SharedFixture` singleton (Catch2 v2 sequential), exactly the
score_compat/adapters_test pattern:

- one `ConversionEngine` member loaded in place via
  `ConversionEngine::load(ModelConfig{JUMANPP_IME_TEST_MODEL, "", 3.0f}, &eng)`
  (memory-only index; explicit `3.0f` rather than relying on the omitted
  third field, so the config is visible at the call site);
- `bool loaded` records `load(...).isOk()`, never throws;
- `const ConversionEngine& engine() const` accessor;
- every gated case starts with `REQUIRE(fx.loaded)` (E-C1 via `REQUIRE`,
  all others via the same first assertion) so each case carries its own
  load diagnostic. `REQUIRE` aborts the case, so post-gate assertions are
  unreached at RED as planned.

E-C2/E-C3 deliberately do **not** use the fixture: they construct a local
`ConversionEngine` and call `load` themselves, because a contract about a
failed/absent model path needs an engine whose load was never successful.
E-C4 likewise loads two local engines (A, B) with its own `ModelConfig`; the
fixture is not reused (spec: "local load, NOT the shared fixture").

### 1.2 Auto-check helper

`checkCandidates(eng, raw, cands)` is the §6/design-line-698 helper
transcribed verbatim: per candidate it enforces
`id < dictionarySize() + norm.size()`, concatenated `readingOf` equals
`normalize(raw)`, and concatenated `surfaceOf` equals `candidate.surface`.
It uses `REQUIRE` (aborts the case on contract violation) and is called by
E-C5, E-C6, E-C7, E-C8, E-C9, E-C10, E-C11, E-C16 — i.e. every live
conversion case whose matrix row says "auto-check". E-C12/E-C13/E-C15 assert
the shape directly instead (their matrix rows do not request auto-check;
E-C13's empty candidate would make the half of the check about concat
trivially true).

A second helper `checkSameCandidates(actual, expected)` does the ordered
field-by-field plain-`==` comparison (`surface`, `morphemes`, `score`,
`rnn_score`, `linear_score`, `local_score`) required by E-C4 and E-C14.
`Candidate` has no `operator==`, so this is the minimal faithful form of
"identical candidate vectors (plain ==, no Approx)".

`allDictionaryIds(eng, c)` returns false for an empty morpheme vector (a
vacuous "all ids < size" must not satisfy E-C6/E-C10) and otherwise requires
every id `< dictionarySize()`.

### 1.3 Include order / style

Project headers first (`jumanpp_ime/engine.h`, `jumanpp_ime/normalize.h`),
then `catch.hpp`, then std (`<cstddef> <filesystem> <string> <string_view>
<vector>`), per SPEC-RED §4. Test names follow the
`Unit13 case N: <behaviour>` + `[engine]` tag house style.

## 2. Observed RED (verbatim)

Build gate (run before the observation, build output ended in `BUILD-OK`):

```
export PATH="$HOME/.local/bin:$PATH" && cmake --build build/ime -j2 && echo BUILD-OK && ./build/ime/ime_engine_test; echo exit=$?
```

Verbatim tail of the run:

```
test cases: 17 | 2 passed | 15 failed
assertions: 17 | 2 passed | 15 failed

exit=15
```

Every one of the 15 failing cases aborted at its first load-gate assertion:

```
/workspace/jumanpp-ime/tests/engine_test.cpp:96: FAILED:
  REQUIRE( fx.loaded )
with expansion:
  false
```

for E-C1, E-C5..E-C17, and for E-C4:

```
/workspace/jumanpp-ime/tests/engine_test.cpp:133: FAILED:
  REQUIRE( jime::ConversionEngine::load(config, &a).isOk() )
with expansion:
  false
```

E-C2 and E-C3 passed (stub returns a non-Ok Status for every load), exactly
the §3 vacuous-pass pair.

`ctest --test-dir build/ime` tail:

```
12/12 Test #12: ime_engine_test ..................***Failed    0.00 sec

92% tests passed, 1 tests failed out of 12

The following tests FAILED:
	 12 - ime_engine_test (Failed)
```

The other 11 targets are green (normalize, morphemes, reading index,
constraints, decoder, adapters, unknown, cache, etc.).

### Deviations from SPEC-RED §3 / IMPLPLAN-13 §6.1

None in the outcome: 15 failed cases, 2 passed, exit code 15, one failed
ctest target. Line-number details: the 15 failed assertions are 14 ×
`REQUIRE(fx.loaded)` (E-C1, E-C5..E-C17) + 1 × `REQUIRE(load(&a).isOk())`
(E-C4). Total assertion count is 17 because each case contributes exactly
one reached assertion at RED (the two passing cases contribute one each).

One bookkeeping discrepancy in the plan text, not in behaviour: §6.1/§3 say
"12/13 targets green". The configure currently registers **12** ctest targets
total (the last one being `ime_engine_test`), matching the delegation
briefing's "ctest is 12/12 green right now". At RED that is 11/12. No action
taken; recorded for the Lead.

## 3. Judgment calls (for Lead audit)

1. **Non-vacuity guards on the equality cases.** E-C4 adds
   `REQUIRE(!fromA.empty())` and E-C14 adds `REQUIRE(!first.empty())` +
   `CHECK(!between.empty())` before comparing vectors. Without them an
   implementation returning `{}` from both engines would make E-C4/E-C14
   pass. Justification: IMPLPLAN-13 §2.3 ("any nonempty input yields >= 1
   candidate") and §5 (probe: 10 candidates for きょうはいしゃにいく, >= 1 for
   はし). These are contract facts, not ranking/score pins.
2. **`allDictionaryIds` rejects empty morphemes.** Vacuous-truth guard for
   E-C6/E-C10; an empty candidate cannot be "all dictionary".
3. **E-C12 shape.** After `REQUIRE(cands.size() == 1)` it asserts
   `morphemes.size() == 3` (three U+0660 fragments per §5 probe ids
   1778692..94), then every id `>= dictionarySize()` (CHECK),
   `surface == toUtf8(normalize(raw))` (CHECK), and
   `local_score == -9.0f` (CHECK, the documented §11 penalty exception;
   3 × 3.0f is exact in binary floating point, so `==` is sound).
4. **E-C4 mtime proof.** `std::filesystem::remove` + `create_directories`
   at case start (reading_index_cache_test tempPath pattern, but fixed path
   per spec). `last_write_time` is captured after A's load and again after
   B's load; `REQUIRE` equality. A HIT rewrites nothing, so exact
   `file_time_type` equality is the intended proof (B's load happens
   seconds after A's index build, so even coarse filesystem timestamps
   would differ on an unwanted rewrite).
5. **E-C15 assertion kinds.** Post-gate observations use `CHECK` except the
   `nbest=1` "exactly 1" which also uses `CHECK` (`CHECK(size == 1)`), so a
   broken count does not hide the remaining `nbest=0`/`beam_width=0`
   negative contracts in the same case. Nothing in E-C15 needs the case to
   abort early.
6. **E-C1 constants are `CHECK`s** after the `REQUIRE(fx.loaded)` gate, so
   a size/penalty mismatch still reports both constants.
7. **E-C17 uses `CHECK`** for all three defensive assertions (the case has
   no later index-out-of-range access), including the `surfaceOf("", 0)`
   nonempty contract on a dictionary id.
8. **`Status` namespace** is `jumanpp::Status` (util/status.hpp), used
   explicitly in E-C2/E-C3 to keep the observed type visible.
9. **Cache path side effect at RED**: E-C4 creates `/tmp/opencode` and
   removes any stale `.ridx` before aborting at the load gate; no other
   case writes outside memory.

## 4. Open questions

- **E-C17 `surfaceOf("", 0)` nonempty** cannot be observed at RED (gate
  aborts) and is only guaranteed by SPEC-RED §2/IMPLPLAN-13 §4.3
  (`dic_->surface(0)`). If dictionary record 0 ever had an empty surface
  string, GREEN would surface it as a genuine contract failure rather than
  a RED artifact. Flagged for the Lead's semantic audit.
- **E-C4 cost at GREEN**: two full engines (each env + dictionary +
  1.15M-reading index) alive simultaneously in one case. Plan budgets
  ≈15–25 s for the suite; memory headroom for two engines was not measured
  here. If it proves heavy, the Lead may want the compare done with B loaded
  after A's conversion (still requires both engines alive for the compare,
  so this is a note, not a defect).
- No new contract questions arose from the code; the skeleton header
  already contained every symbol the suite needs.

## 5. Lead audit resolution (2026-12-10)

Audit verdict: PASS, zero delegate-repairs. All 17 cases transcribe
IMPLPLAN-13 §6 faithfully; judgment calls 1–9 accepted as documented.
Live verification of the §4 open question: dictionary record 0 has
surface `とれる` (9 bytes, probe at `/tmp/opencode/probe_rec0.cpp` —
env load + MorphemeDictionary::load + hex-escaped surface/reading dump,
run_exit=0). E-C17's `surfaceOf("", 0)` nonempty assertion is therefore
sound on this model (dictionary ids ignore rawReading; record 0 is a
normal trie-enumerated entry with a nonempty surface). The E-C4
two-engines-alive memory note stands as recorded: an observation
concern for GREEN, not a defect.

