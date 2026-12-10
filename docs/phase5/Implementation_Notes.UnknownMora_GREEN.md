# Implementation Notes — Unit 18 GREEN (1-mora unknown S_local surcharge)

Scope: `src/decoder/adapters.cpp` only. Two edits, both inside IMPLPLAN-18 §4.1:

- `ProductionScorer::localScoreFor` synthetic branch: `return -unknownPenalty_;`
  → `return -unknownPenalty_ * kOneMoraUnknownFactor;` (`:142`).
- Stale file-header comment at `:18-21` (previously `-unknownPenalty`)
  refreshed to the doubled formula.

No header, test, CMake, `step()`, or `stepBatch()` changes.
`kOneMoraUnknownFactor` in `include/eternitype/adapters.h:33` was already
present from the lead skeleton and was not touched. RED test pins were already
in place (adapters A-C13/A-C17, unknown U-C4/U-C6, engine E-C12); no test files
were edited by this delegate.

## Deviations from the binding algorithm

None from IMPLPLAN-18 §4.1. The single production edit and the header-comment
refresh are exactly as specified.

## Judgment calls

- Header-comment wording: kept the existing Unit 11 provenance lines and only
  replaced the stale `-unknownPenalty` token with the doubled expression, so no
  version-dependent ("updated"/"new") language was introduced. The three
  comment lines were re-wrapped so the formula and `in local_score` read on one
  line; the surrounding design-§3 parentheses are unchanged.
- No `if (penalty == 0)` special case added for the U-C9 zero-penalty pin; the
  plan (§2.2) establishes `-0.0f * 2.0f == -0.0f` and `-0.0f == 0.0f`, so the
  pin remains green without a branch. Confirmed by U-C9 passing.

## Final observed output

- `cmake --build build/eternitype -j 2` → BUILD-OK.
- `./build/eternitype/eternitype_adapters_test` → 17 test cases, all passed
  (1049 assertions), exit code 0.
- `./build/eternitype/eternitype_unknown_test` → 12 test cases, all passed
  (400 assertions), exit code 0.
- `./build/eternitype/eternitype_engine_test` → 27 test cases, all passed
  (1326 assertions), exit code 0.
- `ctest --test-dir build/eternitype` → 100% tests passed out of 14
  (real 129.85 s), exit 0.
