# Implementation Notes — Unit 8 ExactReadingConstraint (GREEN)

## What changed
- `src/constraint/constraint.cpp` only.
  - `initial()` → `ConstraintState{0}`.
  - `accepting(s)` → `s.value == input_.size()` (positional; out-of-range not accepting).
  - `expand(s)` → per IMPLPLAN-8 §4 verbatim: `i = s.value`; `i > input_.size()`
    → `{}`; otherwise iterate `index_->commonPrefixSearch(input_, i)`, skip
    zero-length readings defensively, emit `Transition{id, {i + len}, 0.0f}`
    per morpheme.
  - `inputLength()` → `input_.size()`.
  - Replaced the RED stub comment with a short English comment describing §4.
  - Constructor left unchanged (already correct).
- No header / test / CMake edits.

## Observed build & test results
- Build: BUILD-OK (only the pre-existing `std::uncaught_exception` deprecation
  warning from third-party `assert.h`).
- Binary `./build/ime/ime_constraint_test`: **12 cases | 11 passed | 1 failed**;
  **assertions 5069 | 5059 passed | 10 failed**; exit code **10**.
- `ctest --test-dir build/ime`: **7/8** — units 1–7 pass unregressed; unit 8
  fails only on the C4 pin below.

## STOP: IMPLPLAN-8 §5 ground truth is empirically wrong (C4)
C4 (`tests/constraint_test.cpp:177`) pins `CHECK(tr.next_state.value <= 6)`.
At offset 3 of `きょうはいしゃにいく` the live index yields four prefix
readings; the length-4 reading **はいしゃ** (歯医者) produces
`next_state = 3 + 4 = 7`, violating the `<= 6` bound.

Probe against the live index (`commonPrefixSearch(input, 3)`), input length 10:
```
reading=[は]      len=1 morphemes=21 next=4
reading=[はい]    len=2 morphemes=41 next=5
reading=[はいし]  len=3 morphemes=27 next=6
reading=[はいしゃ] len=4 morphemes=10 next=7   <-- exceeds the §5 bound
```
The 10 failed assertions are ALL this single line, all `offset: 3`,
`next_state: 7`. Every oracle-equality comparison in C4
(`checkExpandMatchesOracle`) PASSED — the implementation matches the live
index exactly; only the hardcoded `<= 6` pin disagrees with it.

This is the SPEC-GREEN §4 / IMPLPLAN-8 §5 STOP condition (the plan anticipated
`きょう` prefix readings but not `はいしゃ` at offset 3). Per instruction I did
NOT edit the test and did NOT rewire the implementation to satisfy the pin.
Awaiting Lead decision (e.g. relax the C4 bound to `<= input.size()`, or pin
`i + maxPrefixLen`).

## Judgment calls
- Comparison `i > input_.size()` kept as `uint64_t` vs `size_t` direct compare
  per spec (no cast).
- `commonPrefixSearch` receives `input_` (implicit `u32string_view`) — matches
  the index contract; the offset-`== size` case flows into the index and
  returns `{}` by its own contract, exactly as §4 prescribes.

## LEAD ARBITRATION (appendix, 2026-12-10)

- Verified firsthand: ran `ime_constraint_test` before any edit — 10
  failures, ALL `constraint_test.cpp:177`, all `offset: 3 /
  next_state: 7`; no `next_state: 8` anywhere → offset-3 max is exactly
  7; offset 0 passed the old `≤ 6` bound → `≤ 7` is tight and safe for
  both pinned offsets.
- Root cause: lead authoring error in IMPLPLAN-8 §6 C4 — はいしゃ was
  miscounted as 3 codepoints; per design §7 positions are codepoints
  and ゃ (U+3083) is distinct, so はいしゃ has length 4. Same error
  category as Unit 6's 未定義語/未知語 literal (pin written without
  live verification). The delegate's STOP was exactly correct.
- Resolution: pin corrected to `CHECK(tr.next_state.value <= 7)` with
  a comment citing the verified maxima (きょう len 3 at offset 0;
  はいしゃ len 4 at offset 3); IMPLPLAN-8 §5.1 correction record
  added; §6 C4 text fixed. Implementation NOT rewired (oracle
  equality had passed throughout).
- After correction, Lead-observed: BUILD-OK → 12/12 cases, **5069
  assertions all passing**, exit 0; `ctest` **8/8** (57.70s; units 1–7
  unregressed).
- REFACTOR: no edit. The 45-line thin adapter is §4-verbatim,
  single-responsibility; no duplication to extract; callback/caching
  forms would be speculative interface churn against §8's
  vector-return shape. Rationale recorded; regression already run at
  this exact state.
