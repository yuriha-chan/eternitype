# Implementation Notes — Unit 17 GREEN (engine re-rank)

Scope: `src/engine/engine.cc` only (`convert` tail, plus `<algorithm>` and an
explicit `linear_scorer.h` include). No header, test, CMake, or other source
changes. `include/eternitype/engine.h` was already FINAL and untouched.

## Deviations from the binding algorithm

None from SPEC-GREEN-17 §4.2, which is the authoritative delegation spec.

One intentional divergence from IMPLPLAN-17 §2.3/§9 D-a: those say the
empty-input candidate IS scored (`scoreSequence("", {})` succeeds via BOS→EOS
and yields a nonzero `linear_score`). SPEC-GREEN-17 §4.2 instead specifies
scoring only candidates that are non-empty AND all-dictionary, so the empty
candidate keeps `linear_score = 0.0f`. I followed the SPEC verbatim (also the
Lead task wording: "for all-dictionary non-empty candidates"). This affects no
pinned value: E-C24 asserts only finiteness/shape for the empty candidate, and
E-C19/E-C21/E-C22/E-C25 operate on non-empty inputs. The empty candidate still
participates in the score recompute and the stable sort.

**Lead addendum (2026-12-10):** the lead later ruled FOR D-a and fixed
`engine.cc` directly — the empty candidate now flows through
`scoreSequence("", {})` (IMPLPLAN-17 §9b records the arbitration). The
"non-empty" wording in SPEC-GREEN-17 §4.2 was a lead authoring defect,
rejected by IMPLPLAN-17 §9b. Post-fix engine suite: 27/27, 1320 assertions,
exit 0.

## Judgment calls

- All-dictionary predicate is an explicit pre-scan (`!morphemes.empty()` and
  every `id < dic_->size()`), per SPEC §4.2. `LinearScorer::scoreSequence`
  already rejects synthetic ids via its own guard 3, so a direct call would give
  the same `0.0f` result; the pre-scan is kept because the SPEC states the
  condition explicitly and it avoids constructing a `StringPiece`/buffer path
  for un-scorable candidates.
- `scoreSequence` returning false leaves `linear_score = 0.0f` and the candidate
  in the re-rank, per the un-scorable contract.
- Score recompute uses the §2.4 left-to-right expression verbatim; sort is
  `std::stable_sort` with a `>` comparator (descending, ties keep decode order).
- Kept one concise Phase-A marker comment at the re-rank block (allowed by
  §4.2); the existing load-order comment was left untouched.

## Final observed output

- `cmake --build build/eternitype -j 2` → BUILD-OK.
- `./build/eternitype/eternitype_engine_test` → 27 test cases, all passed
  (1320 assertions), exit code 0.
- `ctest --test-dir build/eternitype -R eternitype_engine_test` → 1/1 passed,
  exit 0.

Full ctest was NOT run (lead owns the regression).
