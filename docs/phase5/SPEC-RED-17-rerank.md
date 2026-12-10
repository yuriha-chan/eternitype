# SPEC-RED-17 — Engine Phase-A re-rank tests (Unit 17)

Delegate: fresh Senior-Programmer session. Writer ≠ implementer: you write
TESTS ONLY. You must not edit any source file.

## Scope (exact)

- EDIT: `tests/engine_test.cpp` only — append cases E-C18..E-C25 per the
  binding matrix.
- CREATE: `docs/phase5/Implementation_Notes.Rerank_RED.md` (your report).
- Nothing else. No source, header, or CMake edits.

## Binding specification

`docs/phase5/IMPLPLAN-17-engine-rerank.md` §6 (test matrix E-C18..E-C25) is
the authoritative contract, with the §9a pre-RED corrections applied:

- §9a: §6.2's predictions are recomputed under Unit 16A's EOS-free decode.
  Predicted honest RED: **27 cases | 25 passed | 2 failed (E-C19, E-C21),
  binary exit ≈ 2** (Catch2 v2 exit = failed-assertion count). E-C22 and
  E-C20 pass at RED as regression guards (documented, expected).
- The current skeleton state is exactly §6.2's "chosen stub": engine load
  already loads LinearScorer (Unit 15), `convert` is UNCHANGED (β ignored,
  `linear_score` stays 0, decode score kept).
- Re-read §2 (contracts), §3 (header state — already applied), §4.2 (the
  GREEN shape you must NOT implement), §5 (provenance), §6, §9 (D-a..D-e
  delegate decisions, including the DirectLinearFixture for E-C21).

## Ground rules

- English only. No ranking/score-value pins (design §14): assert
  identities, relays from live values, shapes, and order properties — never
  hardcoded surfaces or magnitudes. Prefer complex, realistic vectors over
  trivial ones.
- Gates: run behind BUILD-OK
  (`export PATH="$HOME/.local/bin:$PATH" && cmake --build build/eternitype -j 2 && echo BUILD-OK`),
  full output to a log file, check the exit code — never observe through a
  truncated pipe. Test binary: `build/eternitype/eternitype_engine_test`.
- STOP and report (do not work around) if: observed RED deviates from §6.2's
  prediction in shape or count; any existing case E-C1..E-C17/E-Q1..E-Q2
  regresses; a contract in §2/§6 seems untestable, contradictory, or wrong.
  Escalate with evidence; never rewire a fidelity contract to satisfy a pin.
- Do not commit.

## Deliverable

`Implementation_Notes.Rerank_RED.md`: observed case/exit counts vs
prediction (per-case first-failure assertions), every judgment call with its
rationale, and any STOP.
