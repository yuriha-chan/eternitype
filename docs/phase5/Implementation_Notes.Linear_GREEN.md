# Implementation Notes — Linear_GREEN (Unit 15, Phase 5)

Implementer: Senior-Programmer (GREEN phase; writer ≠ implementer).
Scope: edit **only** `src/scorer/linear_scorer.cpp`. Header
(`include/eternitype/linear_scorer.h`) and test suite
(`tests/linear_scorer_test.cpp`) were treated as FINAL and left untouched.
Nothing committed.

Binding plan: `docs/phase5/IMPLPLAN-15-linear-scorer.md` §4 (algorithm),
§5 (provenance pins), §8 (latitude), §9 (corrections incl. ctor/dtor shape).
Reference kernel shapes: `docs/phase5/probes/probe_linear1.cpp`.

---

## What was implemented (per §4)

- **`Impl`** (§4.1): the probe-verified member set — `env_`, `core_`,
  `scorerBase_`, `pat_`, `ngram_`, `fields_`, `entries_`, `dic_`,
  `numPatterns_`, `numFeatures_`, `bosRow_`, `mgr_`, `fbuf_`, `emptyCtx_`,
  `loaded_`. `Impl` is defined in the .cpp (pimpl), and both ctor and dtor
  remain defined out-of-line as `= default` (D1 / RnnScorer pattern kept).
- **`load`** (§4.2): null→`InvalidParameter`; `coreHolder()==nullptr`→
  `InvalidState`; `initFeatures(jumandicStaticFeatures())` only when
  `features().patternStatic == nullptr` (self-init path the gate fixture
  exercises) via `JPP_RETURN_IF_ERROR` with `using jumanpp::Status;` at TU
  top; capture members; derive `numPatterns_` (`pattern.size() −
  numUniOnlyPats`, 14 live), `numFeatures_` (`entries.numFeatures()`, 8
  live), `bosRow_` (`(u64)(u32)EntryPtr::BOS().rawValue()`) — never
  hard-coded; allocate `mgr_` (`Manager{1<<22}`) and call
  `ngram_->allocateBuffers(&fbuf_, {kMax+1,kMax+1}, pool)` once; construct
  empty `ExtraNodesContext{pool, numFeatures_, numPlaceholders}`; set
  `loaded_ = true` last; commit `result->impl_`.
- **`scoreSequence`** (§4.3): guards in contract order (not-loaded/out-null
  → capacity `> kMaxMorphemes` → any id `>= dic_->size()`), `out` untouched
  until success; right-sized `AnalysisInput{surface.size()+1}` + `reset`
  failure → false; one byte-walk over `input.codepoints()` building
  codepoint-position `NodeInfo`s for `[m1..mk]` with guarded indexing and
  the end alignment guard `cpPos == cps.size()`; EOS node
  `{EOS, L, L}` appended (BOS never enters the batch);
  exact-size `entryStore`/`patStore` Sliceables; LOCAL `FeatureBuffer fb =
  fbuf_` + `util::fill(fb.valueBuffer1, 0u)` every call;
  `patternsAndUnigramsApply` over the single `[m1..mk, EOS]` batch with
  `PrimitiveFeatureContext{emptyCtx, *fields_, entries_, codepoints}` and
  `scorerMut = const_cast<FeatureScorer*>(scorerBase_)`; per-connection
  steps with `currentElems=1`, per-row re-pointed `t1/t2` tails, BOS/patStore
  p1 (i−1) and p2 (i−2) rows, `res[0]=t0[i]`, `applyBiStep2` →
  `applyTriStep2` → `applyTriStep3`; left-to-right float total; write
  `out->steps`/`out->total` only on success.

The algorithm mirrors `probe_linear1.cpp::manualRescore` shape-for-shape
(single batch, slice re-pointing, BOS row constants).

---

## Deviations from the plan (report prominently)

1. **Pool-allocation lifetime fix (structural, necessary).** §4.2 step 4
   writes `auto* pool = mgr_->core().get();`. `Manager::core()` returns a
   `std::unique_ptr<PoolAlloc>` **by value**; `.get()` on that temporary
   yields a pointer whose owner is destroyed at the end of the full
   expression, so `pool` would dangle before `allocateBuffers` (and before
   the `EmptyCtx` ctor) uses it — undefined behavior. I kept the allocating
   cursor alive as a member: added
   `std::unique_ptr<util::memory::PoolAlloc> pool_` (declared between
   `mgr_` and `fbuf_`, so it is destroyed before `mgr_`), set
   `pool_ = mgr_->core()`, and pass `pool_.get()`. This is one member beyond
   §4.1's enumerated list. It matches the probe, which kept its allocator
   alive (`auto pool = mgr.core();`). No behavioral change vs. the intended
   algorithm.
2. **Slice offset/length cast type (warning hygiene, no behavior change).**
   The probe casts the `MutableArraySlice` offset/length to `i32`; that
   produced `-Wnarrowing` because the ctor's `size_type` is `size_t`. I used
   `static_cast<size_t>` (values are small and non-negative). This is not a
   §4 semantic deviation.

No deviation from §4's kernel sequence, guard order, batch composition,
zero-fill, or output semantics.

---

## Judgment calls

- **Per-call locals (not hoisted members)** for `entryStore`, `patStore`,
  `t0`, `steps`, `res`, `p1row`, `p2row` — probe-verbatim per §8. Keeps the
  routine free of cross-call mutable bookkeeping; L-C5 stays green.
- **`entries_` is a non-const `Impl` member.** `DictionaryEntries` has no
  default constructor and §4.1 captures it post-load, so it is initialized
  `{nullptr}` then assigned from `dic().entries()`. Internal-only; no API
  impact.
- **File banner comment updated** from the "SKELETON STUB" text to describe
  the GREEN implementation. The D1 rationale comment (out-of-line ctor/dtor
  with incomplete `Impl`) was preserved verbatim in substance.

---

## Observed results (behind BUILD-OK gate)

- Build: `cmake --build build/eternitype -j 2` → exit 0. No warnings from
  `linear_scorer.cpp`; the only warning in the build is the pre-existing
  third-party `third_party/jumanpp/src/util/assert.h` `std::uncaught_exception`
  deprecation.
- `./build/eternitype/eternitype_linear_test` → exit 0,
  **"All tests passed (139 assertions in 10 test cases)"** — L-C1..L-C10
  all green. (Reported observed, not forecast.)
- `ctest --test-dir build/eternitype -j 1 --output-on-failure` → exit 0,
  **14/14 tests passed** (~98 s). All other targets remain green.

---

## For the Lead to re-check

- **`pool_` member deviation** (item 1 above): confirm the added member is
  acceptable vs. §4.1's list. It is required to avoid use-after-free on the
  temporary `PoolAlloc`.
- **"Re-entrant" wording:** the implementation has no carry-over state across
  sequential calls (L-C5 green), but `fbuf_` pool buffers are allocated once
  at load and shared per instance, so **concurrent calls on the same
  `LinearScorer` are not thread-safe**. This follows the plan's explicit
  "reuse across calls is the production shape"; the suite only checks
  sequential reuse. If the header's "Re-entrant" was meant as thread-safety,
  that contradicts the load-time-allocation requirement and needs a design
  decision.
- No changes were made to the header or tests; nothing to reconcile there.
