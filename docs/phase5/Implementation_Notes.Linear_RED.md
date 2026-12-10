# Implementation Notes — Unit 15 RED (LinearScorer live gate, §12 Phase A)

Delegation: `docs/phase5/SPEC-RED-15-linear-scorer.md` (L-C1..L-C10).
Binding plan: `docs/phase5/IMPLPLAN-15-linear-scorer.md` §6 (matrix), §5
(provenance), §2 (contracts).
Files written by RED: `tests/linear_scorer_test.cpp` (replaced placeholder)
and this report. No production file, CMakeLists, plan, or other test was
touched.

**Status: BLOCKED at the build gate by a skeleton header defect. The
official RED observation was not reachable (see §1). A diagnostic build
outside the repository confirms the suite produces the predicted shape
once that one header line is corrected (§3).**

## 1. Blocking defect — `LinearScorer` cannot be constructed from any TU

Working command (spec §"Working commands"), output redirected to
`/tmp/opencode/build_red15.log`:

```
export PATH="$HOME/.local/bin:$PATH"
cmake --build build/eternitype -j 2 > /tmp/opencode/build_red15.log 2>&1 \
  && echo BUILD-OK
```

`BUILD-OK` was NOT printed (`build_exit=1`). The failure is in the test TU:

```
/usr/include/c++/12/bits/unique_ptr.h: In instantiation of
  'void std::default_delete<_Tp>::operator()(_Tp*) const
   [with _Tp = eternitype::LinearScorer::Impl]':
/usr/include/c++/12/bits/unique_ptr.h:396:17:   required from
  'std::unique_ptr<_Tp, _Dp>::~unique_ptr()
   [with _Tp = eternitype::LinearScorer::Impl;
    _Dp = std::default_delete<eternitype::LinearScorer::Impl>]'
/workspace/eternitype/include/eternitype/linear_scorer.h:86:3:   required from here
/usr/include/c++/12/bits/unique_ptr.h:93:23: error: invalid application of
  'sizeof' to incomplete type 'eternitype::LinearScorer::Impl'
ninja: build stopped: subcommand failed.
```

`include/eternitype/linear_scorer.h:86` is:

```cpp
  LinearScorer() = default;
```

This is independent of the suite. A two-line TU that only includes the
header and default-constructs the class fails identically
(`/tmp/opencode/probe_ctor.cpp`, `compile_exit=1`):

```cpp
#include "eternitype/linear_scorer.h"
int main() { eternitype::LinearScorer s; (void)s; return 0; }
```

### Root cause

The constructor is defaulted *inside* the class while
`std::unique_ptr<Impl>` points at the incomplete `struct Impl` (declared
only in the header, defined in `src/scorer/linear_scorer.cpp`). GCC must
instantiate `~unique_ptr<Impl>` for the defaulted constructor's cleanup
path; `default_delete<Impl>` needs `sizeof(Impl)`, which is incomplete in
every TU that constructs a `LinearScorer`. The out-of-line destructor does
not help, because the constructor definition is already instantiated at
the class definition site.

The plan's own cited precedent avoids this: `RnnScorer` declares
`RnnScorer();` (rnn_scorer.h:133) and defines
`RnnScorer::RnnScorer() = default;` out-of-line in
`src/scorer/rnn_scorer.cpp:204`, where `RnnData` is complete.
IMPLPLAN-15 §2 says "RnnScorer pattern"; the skeleton's inline `= default`
deviates from it.

### Consequence for the RED observation

Per the spec, every observation is gated on `BUILD-OK`; the binary in
`build/eternitype` is the stale placeholder, which would run green and
lie. Therefore the binary and ctest were **not** run for the official
observation. `ctest --test-dir build/eternitype -N` registers 14 tests
(the expected 13-green/1-red layout), but no result is claimed.

### Minimal correction (Lead-owned, production)

Two one-line changes matching the RnnScorer pattern:

- `include/eternitype/linear_scorer.h`: `LinearScorer() = default;` →
  `LinearScorer();`
- `src/scorer/linear_scorer.cpp`: add
  `LinearScorer::LinearScorer() = default;` after the `Impl` definition.

No change to the RED suite is needed. This is the only blocker found; the
suite compiles cleanly against the header with only this line changed
(§3).

## 2. What was built (`tests/linear_scorer_test.cpp`)

### 2.1 Fixture

Lazy `SharedFixture` singleton, Catch2 sequential cases:

- raw `jumanpp::core::JumanppEnv env` + `loadModel(ETERNITYPE_TEST_MODEL)`
  — no `JumanppExec` on this env, so `LinearScorer::load` must
  self-`initFeatures` (the only tested engine load order);
- `MorphemeDictionary dict` loaded from that env;
- `LinearScorer scorer` loaded in place via
  `LinearScorer::load(&env, &dict, &scorer)`;
- `std::vector<std::pair<jumanpp::i32, MorphemeId>> rawIndex` built once
  from `dict.at(i).entryPtrRaw`, sorted, queried by binary search;
- stock side `JumanppExec exec` with the conf.in flags verbatim
  (nceBias 5.62844432562, unkConstantTerm −3.4748115191,
  unkLengthPenalty −2.92994951022, perceptronWeight 1.0, rnnWeight 0.0176,
  modelFile = ETERNITYPE_TEST_MODEL);
- `ok()` aggregates `envOk && dictOk && scorerOk && execOk`; every live
  case starts `REQUIRE(fx.ok())`.

### 2.2 Gate helper

`collect(fx, input)` mirrors probe_linear1's stock extraction:
`exec.analyze` → `AnalysisResult::fillTop1` → per connection
`starts()->nodeInfo().at(size_t(c.right))` for the entry ptr and
`boundary(c.boundary)->scores()->forPtr(c).at(0)` for the score → match
each node by `entryPtrRaw` (REQUIRE matched, REQUIRE ids unique) → EOS via
`boundary(nbnd−1)->starts()->beamData().at(0).ptr` after
`REQUIRE(nbnd > 3)` → left-to-right stock sum.

`checkGate` calls `REQUIRE(scorer.scoreSequence(input, ids, &r))`, then
`CHECK(|r.steps[i] − stock[i]| < 1e-4f)` for all k+1 steps including EOS,
then `CHECK(|r.total − stockTotal| < 1e-3f)`. No stock value or ranking is
pinned; raw matching was verified live (§3.3).

## 3. Diagnostic evidence (outside the repository; NOT the official RED)

The official observation is blocked. To show the suite itself is sound,
three diagnostics were run entirely under `/tmp/opencode`; no repository
file was modified.

### 3.1 Header patch in /tmp

`include/eternitype/linear_scorer.h` was copied and the single line
changed (`LinearScorer() = default;` → `LinearScorer();`). Compiling the
unchanged suite against that copy (`-I/tmp/opencode/incfix` first) exits 0
with no errors: the suite is otherwise type-clean.

### 3.2 Diagnostic run of the real stub

The same copy of `src/scorer/linear_scorer.cpp` with the out-of-line
`LinearScorer::LinearScorer() = default;` was linked with the real
`morphemes.cpp.o`, the real jpp libraries, and the unchanged suite
(`/tmp/opencode/eternitype_linear_test_diag`). `load()` and
`scoreSequence()` are the real honest stubs. Log:
`/tmp/opencode/red15_diag.log`.

```
test cases: 10 | 1 passed | 9 failed
assertions: 10 | 1 passed | 9 failed
exit=9
```

Every one of the nine failures is the fixture gate:

```
tests/linear_scorer_test.cpp:215: FAILED:
  REQUIRE( fx.ok() )
with expansion:
  false
```

at cases L-C1, L-C2, L-C3, L-C4, L-C5, L-C6, L-C8, L-C9, L-C10. L-C7
(not-loaded, local `LinearScorer`) is the single pass. This matches the
spec's prediction exactly (10 | 1 | 9, exit 9, all failures at the load
gate). It remains a diagnostic: the mandated build gate never passed.

### 3.3 Stock raw-match probe

Because the suite matches stock nodes by `entryPtrRaw`, a stock-only probe
checked that the four gate inputs contain only non-alias dictionary nodes
(`/tmp/opencode/probe_rawmatch.cpp`, log
`/tmp/opencode/probe_rawmatch.log`): every node is found in the raw index,
no odd (alias) raw values, and the matched dictionary surfaces concatenate
to the input:

```
[今日は医者に行く] nodes=5 misses=0 aliases=0 concat_eq=1
[本を読んだ]     nodes=3 misses=0 aliases=0 concat_eq=1
[東京大学]       nodes=2 misses=0 aliases=0 concat_eq=1
[コンピューター] nodes=1 misses=0 aliases=0 concat_eq=1
```

## 4. Judgment calls (for Lead audit)

1. **L-C2 node count is 3, not 4.** The plan text says "本を読んだ (4 +
   EOS)" (IMPLPLAN §5/§6, restated in the delegation matrix). The live
   stock path has **3** nodes + EOS: probe_linear1_run.log says
   `[本を読んだ] nbnd=8 nodes=3`; score_compat Unit7 case 10 asserts
   `nodeCount == 3`; the new stock probe confirms `nodes=3`. The §5 pinned
   value list for this input has four entries total (本, を, 読んだ, EOS),
   i.e. "4" is the k+1 step count *including* EOS, not 4 morphemes. The
   minimal faithful interpretation is the live 3-morpheme path, so the
   case asserts `nodes.size() == 3` and that the last matched dic surface
   is `読んだ` (conjugated record). L-C1 (5), L-C3 (2), L-C4 (1) are
   corroborated by both probe logs and score_compat and are asserted
   as-is.
2. **L-C5 non-vacuity lengths.** Beyond the required elementwise `float ==`
   and `total ==`, the case requires `r1.steps.size() == a.ids.size() + 1`
   and `rB.steps.size() == b.ids.size() + 1`. Without them a scorer
   returning empty vectors for all three calls would satisfy the
   determinism comparison vacuously. This mirrors the Engine_RED
   non-vacuity judgment and adds no score/ranking pin.
3. **L-C8 size assertion kind.** `r.steps.size() == 1` is a `REQUIRE`
   (it guards the subsequent `r.steps[0]` index); `total == steps[0]`
   and both `isfinite` results are `CHECK`s. The matrix says `CHECK` for
   the size; a failed `CHECK` would leave the index unguarded.
4. **L-C9 capacity construction.** The id vector is
   `kMaxMorphemes + 1` (= 4097) copies of a record found by scanning the
   dictionary for surface `今日`, and the surface is that record's surface.
   Scanning for the record (rather than reusing a cross-case local) is
   the matrix's stated alternative. The surface is deliberately not the
   4097-fold concat, so the case distinguishes guard 2 from guard 5.
5. **L-C10 id source.** The two ids are taken from `collect` on
   `今日は医者に行く` (the same stock path as L-C1), which is the
   matrix's "L-C1's first two ids"; `collect` also re-proves the stock
   side and the raw match before the negative call.
6. **L-C6 surface.** `dict.surface(0)` is used with ids
   `{0, dict.size()}`; guard 3 fires before guard 5, so the deliberate
   misalignment is irrelevant to the asserted guard.
7. **Comments.** Only the two places the spec asks for/needs them: the
   file header (contract and no-pinning rule) and L-C8's
   stock-unverifiable note (empty input, `nbnd == 3`, no EOS beamData
   reference; score_compat case 13).

## 5. Plan defects found

- **D1 (blocking): `linear_scorer.h:86` inline `LinearScorer() = default;`
  cannot compile with the incomplete `Impl`.** It contradicts §2's
  "RnnScorer pattern" and the header's own declaration-only style. Fix
  per §1. No suite change follows.
- **D2 (non-blocking): "本を読んだ (4 + EOS)"** in IMPLPLAN §5/§6 and the
  delegation matrix disagrees with the live path (3 nodes + EOS). Treated
  as a step-count description (k+1 = 4 including EOS); the test pins the
  live 3 nodes. Evidence in §4.1.

No other ambiguity was found; the §2 API contains every symbol the suite
needs once D1 is corrected.

## 6. Open items for the Lead

- Apply D1's two one-line production edits, rebuild, and re-run the
  official RED observation (`BUILD-OK` gate, then binary log and ctest).
  The diagnostic (§3.2) predicts 10 | 1 passed | 9 failed, exit 9,
  ctest 13/14; the official log should be captured before GREEN.
- If the Lead prefers a different D1 correction (e.g. defining `Impl`
  before a constructor body), keep the observable behavior identical:
  default construction must work from TUs where `Impl` is incomplete.
- The raw-index match was verified for the four gate inputs only; this is
  a test-input property, not a global claim about the model (see
  §3.3).
