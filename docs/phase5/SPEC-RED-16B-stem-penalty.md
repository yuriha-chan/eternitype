# SPEC-RED-16B — Stage B RED: stem-penalty probe + appended cases

## Context
Stage B RED of @docs/phase5/IMPLPLAN-16-quality-fixes.md (§2.2–§2.5 contracts, §4.3–§4.6 edit/probe specs, §6.2 matrix + predicted RED, §7 Stage B process are AUTHORITATIVE — read them first). The Stage-B skeleton is in place and all 14 targets are green: `StemRule` + REAL `resolveStemRule` exist (adapters.h/.cpp), `ProductionScorer` takes a 5th defaulted `StemRule` param, `ModelConfig.stem_penalty` + `ConversionEngine::stemPenalty()` echo exist, `CliArgs.stem_penalty` exists (CLI does NOT parse it yet), and the scoring paths are UNCHANGED (stub behavior).

## Scope
1. CREATE `docs/phase5/probes/probe_stemdist.cpp` + `probe_stemdist_run.log` — per §4.6 EXACTLY, including the lead-amended 6-input sweep {はし, おも, み, ね, き, い}, per-input `requiredPenalty_i` (no-noun inputs contribute 0), max over the sweep, 0.5-grid recommendation, and the separate primary 走:はし vs 橋/箸/端 comparison. Standalone compile per §4.6's recipe (redirect logs; never pipes). No assertions; not a test.
2. APPEND test cases per §6.2 (edit the existing files; never create parallel suites):
   - `tests/adapters_test.cpp`: A-C15, A-C16, A-C17.
   - `tests/engine_test.cpp`: E-Q1, E-Q2 (namespace E-Q; do not renumber existing E-C*).
   - `tests/cli_test.cpp`: CLI-Q1, CLI-Q2, CLI-Q3.
   Live data only: resolve ids via `resolveStemRule` + record scans (first verb-stem record, first verb non-stem, first adjective stem) — NO id literals, NO score pins; expectations relayed in-test from live component behavior.
3. CREATE `docs/phase5/Implementation_Notes.QualityB_RED.md` — your report.
- NO other file: no production source, no CMake, no other tests, no ledgers. Do not touch git.

## Gates (observe, never assume)
1. PROBE GATE FIRST: run the probe and confirm `requiredPenalty <= 3.0f`. If it exceeds 3.0 — STOP and report (lead decides the default; never retune silently). Also report any sweep input with no noun-class candidate.
2. BUILD-OK: `export PATH="$HOME/.local/bin:$PATH"`; `cmake --build build/eternitype -j 2 > /tmp/opencode/build_16b.log 2>&1 && echo BUILD-OK`. Run each affected binary with redirected logs; Catch2 v2 exit = failed-ASSERTION count. Full `ctest --test-dir build/eternitype`.
3. Predicted honest RED (§6.2): adapters **17 cases | 15 passed | 2 failed | exit 2** (A-C15, A-C17 fail at their local_score checks; A-C16 passes as the pos-gate guard); engine **19 | 18 | 1 | exit 1** (E-Q2 fails; E-Q1 passes on the echo); cli **16 | 14 | 2 | exit 2** (CLI-Q1/Q2 fail — flag unrecognized; CLI-Q3 passes vacuously as unknown-flag rejection); all other targets green; **ctest 11/14**.
4. ANY deviation (counts, exit codes, another target red, probe failure) → STOP and report; do not adjust production code, do not weaken assertions. If the skeleton's actual behavior contradicts a §6.2 expectation, STOP and report the contradiction (lead arbitrates).

## Standing rules
- The live model is the arbiter; never pin live ids or scores; never forecast GREEN counts from RED.
- Positions/lengths are CODEPOINTS; never hand-count Japanese strings.
- Redirect all build/run output to log files; check exit codes separately from pipes.
