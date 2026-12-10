# SPEC-RED-16A — Stage A RED: no-EOS conversion ranking

## Context
- Unit 16 Stage A of @docs/phase5/IMPLPLAN-16-quality-fixes.md (binding plan — §2.1 contracts, §4.1/§4.2 edits, §6.1 test matrix + literals, §7 Stage A process are AUTHORITATIVE; read them first).
- Objective: conversion-segment ranking must not assume sentence end. `decode()` drops the EOS (`finish`) term from end-position ranking; the `finish` SEAM stays (direct callers — score-compat, linear tests — unaffected).
- This is a behavior CHANGE to existing green tests: EDIT the existing test file, never create a parallel suite.

## Scope — edit ONLY these files
1. `tests/decoder_test.cpp` — rescope the 13 cases per §6.1's literal table (exact expressions); the 7 listed cases stay BYTE-IDENTICAL; case 7's title/tie-break per §6.1; finish decoys in `FakeScorer`/`BatchFakeScorer` are RETAINED (D-e).
2. `tests/exhaustive_decoder.hpp` — oracle drops only the accepting-state finish term, per §4.2 (fields/sorting/dedup unchanged).
3. CREATE `docs/phase5/Implementation_Notes.QualityA_RED.md` — your report.
- NO other file: no source, no CMake, no other tests, no ledgers. Do not touch git.

## Gate (observe, never assume)
1. Build: `export PATH="$HOME/.local/bin:$PATH"`; `cmake --build build/eternitype -j 2 > /tmp/opencode/build_16a.log 2>&1 && echo BUILD-OK` — never observe builds through a pipe; a failed build leaves a STALE binary (false green).
2. Run the decoder binary directly with output redirected to a log; record the Catch2 tail (cases/assertions/exit). Catch2 v2 exit code = failed-ASSERTION count.
3. Full `ctest --test-dir build/eternitype` (redirect log).
4. Predicted honest RED (IMPLPLAN §6.1): decoder **20 cases | 7 passed | 13 failed | exit 18** (per-case breakdown in the plan); **ctest 13/14** (only decoder red); every other target green.
5. ANY deviation — different counts, another target red, compile/link failure, fixture failure — STOP and report; do NOT adjust code or weaken assertions. If a §6.1 literal contradicts the actual fake universe, STOP and report the contradiction (the lead arbitrates; never rewire fidelity to satisfy a pin).

## Report (Implementation_Notes.QualityA_RED.md, ≤80 lines)
- Observed counts vs predicted, per-binary; the per-case failed-assertion breakdown.
- Confirm the 7 unchanged cases are untouched (list them).
- Any judgment call made while editing (with rationale), and any STOP hit.

## Standing rules
- The stock binary / live model are the arbiter; never pin values not present in the current fake universes.
- Positions/lengths are CODEPOINTS; never hand-count Japanese strings.
- Do not forecast GREEN assertion counts from RED.
