# SPEC-GREEN — Unit 8: ExactReadingConstraint (design §8)

Binding delegation spec for the GREEN step of the Unit 8 TDD cycle.
The RED step is complete and audited (12 cases | 7 failed | exit 18,
ctest 7/8 by design). Your job: make them pass with the MINIMUM
implementation, per the rules below.

## 1. Scope — STRICT

- You may edit **ONLY** `src/constraint/constraint.cpp`.
- Everything else is Lead-owned and FINAL: `include/jumanpp_ime/constraint.h`
  (API locked), `tests/constraint_test.cpp` (RED, final),
  `CMakeLists.txt`, docs.
- Do not add new includes unless the implementation genuinely requires
  them (it should not — `constraint.h` already pulls `reading_index.h`,
  `<string>`, `<vector>`, `<cstdint>`).
- No printf, no asserts, no extra features, no speculative code.
- The constructor in the stub is ALREADY correct — keep it.

## 2. Binding algorithm — IMPLPLAN-8 §4 verbatim

`docs/phase3/IMPLPLAN-8-exact-reading-constraint.md` §4:

```
initial()      -> ConstraintState{0}
accepting(s)   -> s.value == input_.size()
expand(s):
  i = s.value
  if i > input_.size(): return {}          // §2.8 defensive
  matches = index_->commonPrefixSearch(input_, i)
  out = {}
  for match in matches:                    // ReadingMatch{reading, morphemes}
    len = match.reading.size()
    if len == 0: continue                  // §2.6 defensive skip
    for id in match.morphemes:
      out.push_back(Transition{id, ConstraintState{i + len}, 0.0f})
  return out
```

Notes (all settled in IMPLPLAN-8 §2 — do not deviate):
- `i > input_.size()` (strictly greater) is the ONLY guard; at
  `i == input_.size()` the call flows into `commonPrefixSearch`, which
  returns `{}` by its own contract (Unit-3 §2.6: offset ≥ size → {}).
  Keep that shape — do not pre-empt the index.
- Penalty is `0.0f` for ALL transitions (§2.5). Unknown penalties are
  §11's business, not this unit's.
- `next_state` = `i + len` where len is the match READING's codepoint
  length (positions are codepoints per design §7).
- Type note: `state.value` is `uint64_t`, `input_.size()` is
  `size_t`; compare directly, no casts needed.
- Replace the stub comment block (`IMPLPLAN-8 §7 honest stubs`) with a
  short honest comment (English) describing the §4 algorithm.

## 3. Verify — gate every observation on build success

```bash
export PATH="$HOME/.local/bin:$PATH"
cd /workspace/jumanpp-ime
if cmake --build build/ime 2> /tmp/opencode/u8_build.log; then echo BUILD-OK; else echo BUILD-FAILED; grep -n "error" /tmp/opencode/u8_build.log | head -40; fi
```

- Run the binary ONLY after BUILD-OK (a failed build leaves a STALE
  passing-looking binary — known false-green trap):
  `./build/ime/ime_constraint_test`
- Expected: **12/12 cases pass**; total assertion count will EXCEED the
  RED count of 54 (the pairwise comparison loops in the test helpers
  gain real elements at GREEN — that is normal).
- Then full regression: `ctest --test-dir build/ime` must be **8/8**
  (units 1–7 unregressed + this unit).
- Also verify the binary's exit code is 0.

## 4. STOP rule

If any test expectation looks WRONG against the plan's verified ground
truth (IMPLPLAN-8 §5) — e.g. C4's `next_state ≤ 6` bound fails because
the live index contains a longer matching reading than §5 anticipated —
STOP. Do not edit the test, do not rewire the implementation to satisfy
a pin. Report the discrepancy in your report file and in chat.

## 5. Report

- Write `docs/phase3/Implementation_Notes.Constraint_GREEN.md`
  (append if present): what you changed, observed case/assertion
  counts, ctest result, any judgment calls.
- In chat: same numbers, concisely.
