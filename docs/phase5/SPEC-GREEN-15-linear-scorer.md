# SPEC-GREEN-15 — LinearScorer GREEN implementation

You are implementing Unit 15 (Phase 5) GREEN for the eternitype
project. You did NOT write the RED suite (writer ≠ implementer).

## Task

Implement `LinearScorer` per the binding plan
`docs/phase5/IMPLPLAN-15-linear-scorer.md` **§4** (algorithm),
**§5** (provenance pins — read these BEFORE coding), **§8**
(out-of-scope / judgment latitude), **§9** (corrections and audit
record — includes the ctor/dtor shape you MUST keep).

- Edit **ONLY** `src/scorer/linear_scorer.cpp`.
- The public header `include/eternitype/linear_scorer.h` is FINAL —
  do not edit it. Tests are FINAL — do not edit them.
- Working reference implementation (validated algorithm, live model):
  `docs/phase5/probes/probe_linear1.cpp` (+ run log) — consult it for
  exact kernel call shapes when §4 references them.
- Repo root: `/workspace/eternitype`. Do NOT commit anything; the
  lead audits and commits.

## Current state

The RED suite `tests/linear_scorer_test.cpp` (10 cases L-C1..L-C10)
is complete and final; 9 cases currently fail at the fixture gate
`REQUIRE(fx.ok())` because the honest stub's `load()` returns
InvalidState. Your implementation makes them pass. The stub's
`struct LinearScorer::Impl {}` and both out-of-line `= default`
definitions are replaced by the real member set — keep BOTH ctor and
dtor defined out-of-line in the .cpp (§9 D1: an inline defaulted ctor
cannot compile with an incomplete Impl; RnnScorer pattern).

## Binding implementation notes (traps — all probe-proven)

1. `using jumanpp::Status;` at TU top — JPP_RETURN_IF_ERROR expands an
   unqualified `Status` token (rename hazard; precedents
   reading_index_cache.cpp:35, engine.cc:15).
2. `load()`: env/dic null → InvalidParameter; `env->coreHolder() ==
   nullptr` → InvalidState; `initFeatures(jumandicStaticFeatures())`
   IFF `core->features().patternStatic == nullptr` (the gate fixture's
   raw env has null features — this is the tested path); capture
   members per §4.1/§4.2; allocate buffers ONCE at load
   (`ngram_->allocateBuffers(&fbuf_, {kMaxMorphemes+1,
   kMaxMorphemes+1}, pool)`, pool from `Manager{1 << 22}`); empty
   `ExtraNodesContext{pool, (i32)numFeatures_,
   (i32)spec.features.numPlaceholders}`; `loaded_ = true` LAST.
3. `numPatterns_` = spec.features.pattern.size() − numUniOnlyPats
   (**14** live); `numFeatures_` = entries.numFeatures() (**8** live);
   `bosRow_` = `(u64)(u32)EntryPtr::BOS().rawValue()`. NEVER hardcode
   14/8 — derive at load.
4. `scoreSequence` guards in §4.3's listed order; `*out` untouched
   until success (accumulate into locals); re-entrant.
5. ONE `[m1..mk, EOS]` batch per call — NEVER per-boundary batches
   (deferred bi/tri across batches reads stale t1/t2 state; §5).
6. Per call: `FeatureBuffer fb = fbuf_;` LOCAL copy (slice re-pointing
   must never touch the member originals) + `util::fill(fb.valueBuffer1,
   0u)` at EVERY call start (item 0 of the batch reads the ORIGINAL
   valueBuffer1 slots as weight indices — gen cg:943/952; the original
   valueBuffer2 is never read, no fill needed) + set `fb.currentElems`
   before every kernel invocation.
7. Sliceable stores sized EXACTLY N·numFeatures_ / N·numPatterns_
   (ctor asserts data.size == rowSize·numRows).
8. `PrimitiveFeatureContext pfc{emptyCtx_.get(), *fields_, entries_,
   input.codepoints()}`; `patternsAndUnigramsApply(&pfc, nodeInfos,
   entryRows, &fb, patternMatrix, scorerMut, t0slice)`; scorerMut =
   `const_cast<...>(env_->featureScorer())` — the kernels take
   non-const FeatureScorer*.
9. Per-connection steps: `fb.currentElems = 1`; re-point
   t1Buffer/t2Buffer1/t2Buffer2 to offset i·num with
   remaining-length tails; p1 row = BOS row for i==0 else patStore row
   i−1; p2 likewise from i−2; `res[0] = t0[i]`; `applyBiStep2(&fb, p1,
   scorerMut, res)`; `applyTriStep2(&fb, p1)`;
   `applyTriStep3(&fb, p2, scorerMut, res)`; `steps[i] = res[0]`.
10. EOS node = `core::NodeInfo{core::EntryPtr::EOS(), (u16)L, (u16)L}`,
    L = codepoint count; BOS NEVER enters the batch (row constants
    only).
11. NodeInfo start/end = CODEPOINT positions from the byte-walk over
    `input.codepoints()` (§4.3 step 5); the alignment guard
    (`cpPos == cps.size()` at the end, guarded indexing) subsumes the
    Σ-cp check and fires as guard 5.
12. `AnalysisInput input{surface.size() + 1}` right-sized
    (default 8 KiB would reject long candidates); `input.reset(surface)`
    failure → false (guard 4: invalid UTF-8 / > 65535 cps).
13. Total = left-to-right float sum of steps; write `out->steps` /
    `out->total` only at success.

Per-call locals for entryStore/patStore/t0 (probe-verbatim) or hoisted
members: your judgment call per §8 — report which.

## Working commands (from /workspace/eternitype)

```
export PATH="$HOME/.local/bin:$PATH"
cmake --build build/eternitype -j 2 > /tmp/opencode/green15_build.log 2>&1
echo "build exit: $?"   # MUST be 0 ("BUILD-OK") before observing tests
./build/eternitype/eternitype_linear_test
ctest --test-dir build/eternitype -j 1 --output-on-failure   # full gate
```

- NEVER observe a build through a truncated pipe (`| tail` masks exit
  codes and once returned a bogus PIPESTATUS); read the redirected log.
- A failed ninja build leaves the STALE test binary — gate every test
  observation on BUILD-OK.
- The linear test loads the 408 MB model (ETERNITYPE_TEST_MODEL) and
  builds a 1.78 M-entry rawIndex in its fixture: allow ≥ 2 min.
- Full ctest (14 targets) takes ~2-3 min; use a generous timeout
  (≥ 900000 ms), never 60 s.

## Expected results

- `eternitype_linear_test`: all 10 cases green, exit 0.
- Full ctest: 14/14 green.
- Do NOT forecast the GREEN assertion count from RED's totals — the
  fixture gates open per-step CHECK loops at GREEN (past units went
  39 → 107). Report observed numbers only.

## STOP rules

- Any empirical mismatch vs the live stock gate (L-C1..L-C4): STOP,
  report the numbers and your analysis. NEVER rewire the
  implementation to satisfy a test expectation — the stock binary is
  the arbiter; pins with node provenance rule.
- Any deviation from §4 (necessitated by a compile or runtime fact):
  implement the minimal deviation, and REPORT it prominently — do not
  silently adopt.
- If you cannot get green after a few iterations, STOP and report
  rather than hacks.

## Report

Write `docs/phase5/Implementation_Notes.Linear_GREEN.md`
(Implementation-Notes style): what was implemented (per §4), any
deviations + reasons, judgment calls (locals-vs-members etc.),
observed outputs (per-case results, assertion totals, full ctest),
and anything the lead should re-check.
