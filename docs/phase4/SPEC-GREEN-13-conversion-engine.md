# SPEC-GREEN — Unit 13: ConversionEngine implementation (design §13)

Binding delegation spec for the GREEN step of the Unit 13 TDD cycle.
The RED suite is complete, honest, and audited:
`tests/engine_test.cpp` (17 cases, 15 failing at load gates, 2 vacuous
passes) + `docs/phase4/Implementation_Notes.Engine_RED.md`.

**Authoritative implementation plan:
`docs/phase4/IMPLPLAN-13-conversion-engine.md` — §4 is the binding
implementation (transcribe it), §3 the FINAL header (already on disk,
do not edit), §2 the settled contracts, §5 the live ground truth.**

TDD GREEN rules: `/etc/opencode/skills/TDD/GREEN.md`.

## 1. Scope — STRICT

- You may edit **ONLY** `src/engine/engine.cc` (currently honest stubs).
- Everything else is FINAL and Lead-owned: `include/jumanpp_ime/engine.h`
  (API locked at skeleton), `tests/engine_test.cpp`, every other
  source/header, `CMakeLists.txt`, docs, probes.
- If you believe a change outside `src/engine/engine.cc` is required,
  STOP and report it — never edit around the scope line.

## 2. What to implement

`src/engine/engine.cc` per IMPLPLAN-13 §4, which is the probe-validated
algorithm (§4 is a direct transcription of
`docs/phase4/probes/probe_engine.cpp`, whose run log is §5's ground
truth):

- §4.1 `load`: the two InvalidParameter contracts are ALREADY skeleton
  code — keep them. Then in-place component construction through the
  engine's own unique_ptrs in this exact order:
  `env_->loadModel` → `MorphemeDictionary::load(env_.get(), dic_.get())`
  → `RnnScorer::load(env_.get(), rnn_.get())` (RnnLoadConfig defaults =
  shipped conf.in; do NOT pass a custom config) →
  `rnn_->buildVocabMap(dic_.get(), nullptr)` →
  `computeReadingIndexIdentity(*env_, config.model_path, &identity)` →
  `loadOrBuildReadingIndex(config.cache_path, identity, *dic_,
  index_.get())` → `unknownPenalty_ = config.unknown_penalty` →
  `loaded_ = true`. Use `JPP_RETURN_IF_ERROR`. Include
  `"jumanpp_ime/reading_index_cache.h"` in engine.cc (identity +
  loadOrBuild are deliberately not on engine.h).
- §4.2 `convert`: verbatim — defensive `{}` for `!loaded_`,
  `beam_width == 0`, `nbest == 0`; then `normalize(reading)` →
  stack-local `UnknownMorphemeGenerator` /
  `ExactReadingWithFallbackConstraint` / `ProductionScorer` /
  `DictionarySurfaces` / `BeamDecoder` → `decoder.decode(constraint,
  options)`. All per-call objects stack-local (re-entrancy, E-C14).
  Constructor argument types per adapters.h / unknown.h / constraint.h /
  decoder.h — the header includes already present in engine.h suffice.
- §4.3 `surfaceOf` / `readingOf` / `dictionarySize` / `unknownPenalty`
  per the plan, including the out-of-contract defensive `""`/`{}` and
  the explicit StringPiece→string_view conversions
  (`(sp.data(), sp.size())`).
- The `~ConversionEngine()` definition stays where the skeleton has it
  (engine.cc, with `"core/env.h"` included for the unique_ptr
  instantiation).

## 3. Definition of done (observe VERBATIM)

```
export PATH="$HOME/.local/bin:$PATH" && cmake --build build/ime -j2 && echo BUILD-OK && ./build/ime/ime_engine_test; echo exit=$?
```

- `ime_engine_test`: 17 cases / 17 assertions, 17 passed, exit=0.
  Expected wall ≈ 15–25 s (fixture load ≈ 5.8 s; E-C4 loads two more
  engines, one of them a ~4 s index build; converts add とうきょう
  だいがく ≈ 90 ms etc.).
- Full regression: `ctest --test-dir build/ime` → **13/13** green
  (engine target joins the other 12).

Gate every observation on BUILD-OK — a failed ninja build leaves the
STALE binary (false green).

## 4. STOP rules (escalate, never work around)

- If E-C4 fails on convert-equality (A and B disagree), do NOT weaken
  the test and do NOT hack determinism — STOP and report the
  discrepancy verbatim. (Suspect classes: cache round-trip corruption,
  uninitialized memory, ordering dependence. The lead suspects the
  test is right.)
- If any case fails for a reason that contradicts §5 ground truth
  (e.g. no-match input yields more than 1 candidate; empty input
  yields 0), STOP and report — that is a REAL defect in either the
  plan or a predecessor unit, not something to patch in engine.cc.
- Two engines are alive simultaneously in E-C4 (~1.7 GB RAM available
  in this environment; the 408 MB model file is mmap'd read-only and
  page-cache-shared between them). If the process is OOM-killed,
  report that verbatim.
- Do not add features, caching, stats output, or logging beyond §4.

## 5. Report

Create `docs/phase4/Implementation_Notes.Engine_GREEN.md`:
1. what you implemented (file/function inventory + any deviation from
   §4 with rationale — deviations will be audited against the plan);
2. observed outputs VERBATIM (case counts, assertion counts, exit
   code, ctest tail, wall time);
3. judgment calls + open questions for the Lead audit.
