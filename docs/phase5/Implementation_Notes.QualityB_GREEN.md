# Implementation Notes — Unit 16 Stage B GREEN (stem penalty)

Delegate: Senior Programmer (fresh; GREEN writer ≠ RED writer).
Spec: task handoff + `docs/phase5/IMPLPLAN-16-quality-fixes.md` §2.2–§2.5,
§4.3–§4.5, §6.2, §7 Stage B.
Red report / lead arbitration: `docs/phase5/Implementation_Notes.QualityB_RED.md`
(default `stem_penalty = 3.0f` STANDS; the §4.6 step-7 universal-flip formula was
rejected and is NOT touched here).

**Status: COMPLETE. All gates green. No STOP.**

## Files touched (production only)

- `src/decoder/adapters.cpp` — implemented `ProductionScorer::localScoreFor`;
  `step()` now sets `local_score = localScoreFor(morpheme)`; `stepBatch()`
  post-pass uses the same helper. Synthetic branch (`>= dic_->size()` →
  `-unknownPenalty_`) and dictionary stem branch (`pos == posId &&
  conjForm == conjFormId` → `-rule.penalty`) share the one definition.
- `src/engine/engine.cc` — `load()` calls `resolveStemRule(env, dic,
  config.stem_penalty, &stemRule)` right after `buildVocabMap` (before the
  index identity), stores `stemPenalty_/stemPosId_/stemConjFormId_`; `convert()`
  passes `StemRule{stemPenalty_, stemPosId_, stemConjFormId_}` to
  `ProductionScorer`.
- `src/cli/cli.cpp` — `--stem-penalty` added to the value-flag set and parsed
  through the existing `parseFiniteFloat` path (same charset gate / full
  consumption / ERANGE / `kFloatMaxBound` as the other weights); repeat
  last-wins by the loop.
- `src/cli/main.cpp` — usage line lists `[--stem-penalty F]`; the
  `ModelConfig` aggregate passes `args.stem_penalty`.

No header edited. No test edited. IMPLPLAN-16 untouched. No commits.

## Gate observations (BUILD-OK before every run)

Build: `cmake --build build/eternitype -j 2`, exit 0
(`/tmp/opencode/build_16b_green.log`; warnings only from third-party jumanpp).

| Gate | Target | Observed | Exit |
|---|---|---|---|
| 1 | `eternitype_adapters_test` | 17 cases, 1055 assertions, all passed | 0 |
| 2 | `eternitype_engine_test` | 19 cases, 862 assertions, all passed | 0 |
| 3 | `eternitype_cli_test` | 16 cases, 115 assertions, all passed | 0 |
| 4 | full `ctest` | 14/14 targets passed | 0 |

Per-binary logs: `/tmp/opencode/adapters_16b_green.log`,
`/tmp/opencode/engine_16b_green.log`, `/tmp/opencode/cli_16b_green.log`,
`/tmp/opencode/ctest_16b_green.log`.

The three RED failures now pass: A-C15/A-C17 stem `local_score == -2.5f`,
E-Q2 `foundStemPenalty == true` (all-dictionary candidate carries
`-stemPenalty()`), CLI-Q1/Q2 (`--stem-penalty` recognized; default 3.0;
last-wins 2.0). CLI-Q3 (`nan`) stays rejected by the finite-float charset gate.
No other case changed.

## Smoke (sanity only, no pin)

```
printf 'はし\n' | ./build/eternitype/eternitype \
  --model third_party/jumanpp/model/jumandic.jppmdl
```

Exit 0. Top-1 is `橋` (NOT the verb stem `走`). Full plain output, in rank
order: `橋 / はし / 端 / 歯し / 箸 / 葉し / 葉氏 / は紙 / 走 / 葉紙`. The stem
parse `走` is rank 9, i.e. pushed below the kanji noun parses as intended.
(No output assertion per the spec.)

## Judgment calls (for audit)

1. **Disabled guard also checks `penalty != 0.0f`.** The binding §4.3
   pseudocode calls `stemRule_.active()`; this skeleton's `StemRule`
   (frozen header, not redesigned) has no `active()` member. The header doc and
   the task both state `penalty == 0` disables the feature, so
   `localScoreFor` treats the rule as disabled when `penalty == 0.0f` OR
   `posId == 0` OR `conjFormId == 0`. This returns literal `0.0f` (not
   `-0.0f`), preserving byte-identical behavior for the default ctor and for a
   penalty-0 rule with resolved ids. No exercised production/test path has
   penalty 0 with nonzero ids, so this is behavior-neutral at every gate.
2. **Synthetic branch lives inside `localScoreFor`** (per §4.3 / §2.2's
   “single shared definition”), so both `step()` and `stepBatch()` route every
   id through the helper. Behavior equals the previous synthetic ternary.
3. **`resolveStemRule` was left as the pre-existing skeleton implementation**
   (lead-simplified first-record scan via `strings.readAt`, not the §4.3
   `StringStorageTraversal` draft). It already satisfies the contract and is
   the function RED/probe depend on; not edited.
4. `local_score` is the only field changed; `score`, `state`, `rnn_score`
   untouched. The Unit-10 pin `numCodepoints =
   normalize(reading(id)).size()` in `prepInput` is unchanged.

## Stale stub comments that now contradict code (for Lead REFACTOR)

I did not remove existing comments (standing directive). These now lag the
implementation:

- `src/decoder/adapters.cpp` — `step()` inline comment “dictionary path keeps
  the RnnScorer default 0.0f”: a dictionary stem now gets `-rule.penalty`.
- `src/decoder/adapters.cpp` — `stepBatch()` doc comment “post-passes
  local_score (-unknownPenalty_ per synthetic id, 0.0f for dictionary ids)”:
  the post-pass is now `localScoreFor`, which also penalizes stems.
- `src/engine/engine.cc` — `stemPenalty()` comment “load() does not resolve the
  signature yet (wired at Stage-B GREEN)”: load now resolves it.
- `include/eternitype/engine.h` — member comment “Wired into convert() at
  Stage-B GREEN”: now wired.
- `include/eternitype/adapters.h` — `localScoreFor` doc says “Synthetic ids are
  handled by the callers BEFORE this helper”: the §4.3 implementation handles
  the synthetic branch inside the helper (behavior identical).
