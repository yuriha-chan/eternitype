# Implementation Notes — Unit 18 Unknown Mora Cost (RED phase)

Binding plan: `docs/phase5/IMPLPLAN-18-unknown-mora-cost.md` §4.3 (test pins) and §6
(predicted RED). This RED delegate edited only the existing test expectations in
§4.3. No `src/`, `include/` or CMake file was touched (the `include/eternitype/adapters.h`
skeleton change predates this task; see git status below).

## Edits made (exactly §4.3)

Added a test-local constant to each affected file's anonymous namespace:

```cpp
constexpr float kExpectedOneMoraFactor = 2.0f;  // independent pin of m1591
```

- `tests/adapters_test.cpp`
  - A-C13 (`:509` originally): `-penalty` → `-penalty * kExpectedOneMoraFactor`,
    kept as a two-line wrapped expression.
  - A-C17 (`:722` originally): `-3.0f` → `-6.0f`.
- `tests/unknown_test.cpp`
  - U-C4 (`:317` originally): `-penalty` → `-penalty * kExpectedOneMoraFactor`.
  - U-C6 (`:388-389` originally): `-penalty * static_cast<float>(input.size())` →
    `-penalty * kExpectedOneMoraFactor * static_cast<float>(input.size())`.
- `tests/engine_test.cpp`
  - E-C12 (`:331-332` originally): comment `3 fragments x 3.0f` →
    `3 fragments x 3.0f x 2.0f`; assertion `-9.0f` → `-18.0f`.
  - File-header comment (`:20-21` originally): `3 fragments x default 3.0f` →
    `3 fragments x default 3.0f x 2.0f`, reflowed to keep the existing line wrap.

No other pin was edited (`:634/:638/:643/:665/:667/:719/:720/:721` in adapters,
`:489/:499/:502` in unknown, all other engine pins unchanged).

## Observed RED (BUILD-OK gate)

Build: `cmake --build build/eternitype -j 2` → **BUILD-OK** (log
`/tmp/opencode/u18red_build.log`).

| Binary | Cases | Passed | Failed | Failed assertions | Exit |
|---|---|---|---|---|---|
| `eternitype_adapters_test` | 17 | 15 | 2 | 3 | 3 |
| `eternitype_unknown_test` | 12 | 10 | 2 | 4 | 1 → **4** |
| `eternitype_engine_test` | 27 | 26 | 1 | 1 | 1 |

(Catch2 v2 exit = number of failed assertions; the unknown binary exit is 4.)

Matches §6 prediction exactly (adapters 3 failed assertions = A-C13 x2 + A-C17;
unknown 4 = U-C4 x3 + U-C6; engine 1 = E-C12).

### Failing assertions (all predicted sites, actual still old value)

- `adapters_test.cpp:511` (A-C13, shifted from `:509` by the added constant + wrap):
  `-2.5f == -5.0f`, twice (requests 83 and 84, synthetic id 1778692).
- `adapters_test.cpp:725` (A-C17, shifted from `:722` by +3 lines):
  `-3.0f == -6.0f`.
- `unknown_test.cpp:319` (U-C4, shifted from `:317`): `-2.5f == -5.0f`
  for fragments 0, 1, 2.
- `unknown_test.cpp:390` (U-C6, shifted from `:388`): `-7.5f == -15.0f`.
- `engine_test.cpp:334` (E-C12, shifted from `:332`): `-9.0f == -18.0f`.

### Discrimination checks (must pass at RED — verified passing)

- A-C13 batch-vs-step equality `batch[i].local_score == expected.local_score`
  (`:504` originally, now `:506`): **passed** — not among failures.
- A-C17 batch-vs-step equality `:714` originally (now `:717`): **passed**.
- U-C4 dictionary hit `dictionaryResult.local_score == 0.0f` (`:324` originally,
  now `:326`): **passed**.
- U-C6 structural checks (`morphemes.size() == input.size()`, ids `>= baseId()`,
  trace, surface, distinct surfaces): **passed**; only the local-score arithmetic
  pin failed.
- E-C12 remaining assertions (`cands.size() == 1`, `morphemes.size() == 3`,
  ids `>= dictionarySize()`, surface): **passed**; only `local_score` failed.

No shape deviation. No STOP event.

## Judgment calls

- Kept the plan-supplied inline comment `// independent pin of m1591` on the
  constant. It states a non-obvious rationale (deliberate independence from the
  production constant), and the binding plan shows it verbatim.
- `engine_test.cpp` adds `kExpectedOneMoraFactor` per §4.3 even though E-C12
  pins the literal `-18.0f`. This is an unused namespace-scope constexpr; the
  build is clean (no `-Wunused-const-variable` error), so no further action.
- Line numbers in the failures are shifted from the plan's originals by the added
  constant/wrap lines; the failing expressions are the exact predicted pins.

## Files changed (git status)

```
 M include/eternitype/adapters.h     (pre-existing lead skeleton, not touched here)
 M tests/adapters_test.cpp
 M tests/engine_test.cpp
 M tests/unknown_test.cpp
```

Only the three test files were modified by this RED delegate. No `src/`,
`include/` (beyond the pre-existing skeleton), or CMake changes.
