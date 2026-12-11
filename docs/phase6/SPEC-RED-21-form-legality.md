# SPEC-RED-21 — RED suite for form-legality penalty (Unit 21, Phase 6)

You are a Senior Programmer executing ONLY the RED phase of one TDD cycle.
The binding implementation plan is @docs/phase6/IMPLPLAN-21-form-legality.md
(1169 lines; read §2, §6, §9). The skeleton already exists and builds:
`include/eternitype/form_legality.h` (FINAL API), `src/dictionary/form_legality.cpp`
(honest stubs: classPenalty returns 0, record/hostRow return defaults,
hostMatches returns false), `src/dictionary/form_table_data.cpp` (empty table),
`include/eternitype/decoder.h` (MorphemeCellLookup + optional ctor args),
`src/decoder/beam_decoder.cpp` (ctor stores the two pointers; NO local-term use),
`include/eternitype/adapters.h` + `src/decoder/adapters.cpp`
(`DictionaryCells` stub returns `MorphemeCell{}`), CMake target
`eternitype_form_legality_test` with a placeholder `tests/form_legality_test.cpp`.

## Your scope (STRICT)

You may edit ONLY:
1. `tests/form_legality_test.cpp` — replace the placeholder with the §6.1 cases
   FL-1..FL-9 (synthetic table + generated-table spot checks).
2. `tests/decoder_test.cpp` — ADD the §6.2 cases DC-1..DC-14 (FakeCells,
   synthetic FormTableView, FormLegality over it; reuse existing FakeScorer /
   FakeSurfaces / FakeConstraint). Do not modify existing cases, except the
   narrow E-Q2-style rescope rule in §6.4 if a live fact forces it (record it).
3. `tests/engine_test.cpp` — ADD the §6.3 live engine case

You must NOT edit any `src/` file, `include/` file, or `CMakeLists.txt`.
If a test cannot be written because the skeleton lacks something it needs,
STOP and report — do not implement.

## Deliverables

- The three test files, compiling and running.
- `docs/phase6/Implementation_Notes.FormLegality_RED.md`: per-case table
  (case name / assertion intent / predicted shape from §6 / OBSERVED shape),
  the actual per-binary totals (cases/assertions/exit code), the exact command
  lines used, and any judgment call with its rationale. Record the E-Q2 risk
  outcome required by §6.4: candidate id + table verdict (`record(id).verdict`,
  `hostRow`) for the stem candidate that case pins, and whether you rescoped it.
- Report any deviation from §6 predictions as a STOP item (do not "fix" the
  test to match the stub).

## Test-writing rules (binding, from the repo's TDD practice)

- Functional tests at the public API level only. No peeking at private state.
- Predicted RED shapes are pre-registered in §6.1–§6.3; the suite must be
  honest against the stubs. Do not add tolerances, do not weaken assertions to
  make the stub pass, do not skip cases.
- Use `REQUIRE` only for preconditions whose failure invalidates later
  assertions (e.g. fixture/model load, a candidate being found); otherwise
  `CHECK` so one case can report multiple defects.
- Live engine case: never pin ranks, candidate order, or `Candidate.score`
  (§6.3). Locate candidates by surface substring / surface equality.
- Every live id or score you rely on must be observed live in the test (relay),
  never hardcoded from a document. Exception: the ids §6.3 pins as *identities*
  (63236 切れ, 58 い, 8995 な, 16296 なう) — but still assert they resolve
  consistently (surface/cell/hostRow) rather than trusting them blindly.
- English only in code, comments, and the report. Japanese only as test data.
- No magic numbers inline: use named constants from the header
  (`kSuppressedPenalty`, `kIllegitPenalty`, `kDiscouragedPenalty`,
  `kNoHostRow`, `kAnyConjType`) or named locals in the fixture.

## Working commands (verified in this environment)

```
cd /workspace/eternitype
export PATH="$HOME/.local/bin:$PATH"
cmake --build build/eternitype -j 2 > /tmp/opencode/red21_build.log 2>&1; echo "BUILD_EXIT=$?"
./build/eternitype/eternitype_form_legality_test; echo "FL_EXIT=$?"
./build/eternitype/eternitype_decoder_test; echo "DC_EXIT=$?"
./build/eternitype/eternitype_engine_test; echo "EG_EXIT=$?"
ctest --test-dir build/eternitype --output-on-failure > /tmp/opencode/red21_ctest.log 2>&1; echo "CTEST_EXIT=$?"
```

Hard-won environment rules:
- Gate every test observation on BUILD_EXIT=0. A failed build leaves STALE
  binaries that can pass and lie.
- Never observe a build through a truncated pipe (`| tail`, `| head`): the real
  error is destroyed. Redirect the full log and read it.
- Catch2 v2 exit code = number of failed assertions (not failed cases); a case
  aborts at its first failed `REQUIRE`.
- The engine/decoder binaries load the model
  (`third_party/jumanpp/model/jumandic.jppmdl` via `ETERNITYPE_TEST_MODEL`);
  model load takes ~1 s, index build a few seconds. Normal.
- `ctest` during honest RED is expected to be (N−1..N−3)/N — do not treat that
  as a failure; report the exact list.

## Predicted RED (record actual vs predicted per case)

- `eternitype_form_legality_test`: 9 cases. FL-1 passes trivially (default row
  is legit). FL-2..FL-9 fail (classPenalty 0 vs 4/2/10; empty record rows;
  hostMatches always false; empty generated table 0 vs 2488/632).
- `eternitype_decoder_test`: 23 existing cases stay green. New: DC-1, DC-2,
  DC-3, DC-5, DC-6, DC-7, DC-8, DC-9, DC-13, DC-14 fail (expected non-zero
  local, skeleton gives 0.0); DC-4, DC-10, DC-11, DC-12 pass trivially (their
  expected local_score is 0.0).
- `eternitype_engine_test`: the new live case fails at assertion 3
  (`bad->local_score < cleanGold->local_score` — both 0.0), unless the G1 guard
  fires first (then report it as a G1 finding, quoting the candidate surfaces
  returned at beam 256 / nbest 64).
- `ctest`: 13/15 targets pass; the two new-red targets are the ones above
  (decoder and engine), form_legality red.

## STOP conditions (report, do not work around)

1. A §6 case is unimplementable against the skeleton's public API.
2. A predicted RED shape does not occur (e.g. a case passes that should fail —
   this means the case is vacuous, a defect in the plan you must report).
3. An existing test regresses (it must not, with null optional pointers).
4. The engine case cannot retrieve a clean-gold candidate at the stated width,
   or `record(58).hostRow == kNoHostRow` on the live table (G1/CR-1 finding).
5. You believe the plan is internally inconsistent. Do not resolve it yourself.

Do not run git commands beyond `git status` / `git diff --stat`. Do not commit.
