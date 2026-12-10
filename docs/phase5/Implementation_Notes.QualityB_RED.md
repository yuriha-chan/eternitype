# Implementation Notes — Unit 16 Stage B RED (stem penalty)

Delegate: Senior Programmer. Spec: `docs/phase5/SPEC-RED-16B-stem-penalty.md`.
Binding plan: `docs/phase5/IMPLPLAN-16-quality-fixes.md` §2.2–§2.5, §4.3–§4.6,
§6.2, §7 Stage B. Working tree: skeleton intact (`resolveStemRule` real; scoring
paths unchanged; CLI does not parse `--stem-penalty`; `stemPenalty()` echoes).

**Status: COMPLETE after Lead arbitration.** The probe gate initially halted at
`requiredPenalty = 17.63414 > 3.0`; the Lead rejected the literal §4.6 step-7
formula and kept `stem_penalty = 3.0f` (arbitration below). The §6.2 cases were
then appended and the predicted honest RED was observed exactly.

## Files written by this step

- `docs/phase5/probes/probe_stemdist.cpp` (new; §4.6 method; retained as
  evidence, not re-run for another criterion).
- `docs/phase5/probes/probe_stemdist_run.log` (new; full stdout+stderr).
- `tests/adapters_test.cpp` (appended A-C15..A-C17 + live-record helpers).
- `tests/engine_test.cpp` (appended E-Q1..E-Q2).
- `tests/cli_test.cpp` (appended CLI-Q1..CLI-Q3).
- `docs/phase5/Implementation_Notes.QualityB_RED.md` (this report).

## Probe build and run

Standalone compile with the adapter-test source set. The §4.6 include list
(`-Iinclude -Ithird_party/jumanpp/libs`) is insufficient for `adapters.cpp`
(needs jpp core headers), so the working probe recipe also used
`-Ithird_party/jumanpp/src -Ibuild/eternitype/jpp/src/core/cfg
-Ibuild/eternitype/jpp/src/util/cfg -Ithird_party/jumanpp/libs/pathie-cpp/include
-Ithird_party/utf8proc` and the concrete jpp archive group
(`libjpp_core.a libjpp_jumandic.a libjpp_rnn.a libjpp_util.a libpathie.a
libutf8proc_static.a`, `--start-group`, `-lpthread`). Build log:
`/tmp/opencode/probe_stemdist_build.log`, `compile_exit=0`.

Run: `/tmp/opencode/probe_stemdist third_party/jumanpp/model/jumandic.jppmdl >
docs/phase5/probes/probe_stemdist_run.log 2>&1`, `probe_exit=0`.

Live resolutions: stem rule `posId=2, conjFormId=1, penalty=0.0`, 20,268 matching
records (matches INVESTIGATE-eos-stem.md); `名詞` pos id = 6. Decode options
`{512, 1000, 1.0f, 0.0f, 1.0f}`; rule passed to `ProductionScorer` has penalty 0.

## Probe output (raw, literal §4.6 step-7 criterion)

| input | stem | noun | maxStem | minNoun | required |
|---|---|---|---|---|---|
| はし | 210 | 61 | −7.27379 | −22.55958 | 15.28579 |
| おも | 107 | 5 | −5.37067 | −23.00480 | 17.63414 |
| み | 3 | 6 | −5.14827 | −11.10209 | 5.95381 |
| ね | 1 | 2 | −9.05036 | −6.55090 | 0.00000 |
| き | 8 | 15 | −7.00825 | −11.72173 | 4.71348 |
| い | 10 | 11 | −5.02108 | −12.28572 | 7.26463 |

`requiredPenalty = 17.63414`; 0.5-grid recommendation = **18.0**; plan default
3.0f accepted: **NO**. No sweep input lacks noun-class candidates (counts above
are all > 0).

Primary comparison (step 6 / §5): `走:はし` id=255838 step **−7.27379**;
`橋` −7.48027, `箸` −8.24789, `端` −8.18395; required **0.97410** — exactly the
§5 provisional `P > 0.974`. So the probe reproduces §5's arithmetic when the
noun set is the three same-reading kanji parses.

## Probe-gate data (evidence retained)

The literal §4.6 step 7 formula uses `nounTotals = totals of ALL noun-class
candidates` and `min(nounTotals)`. Noun-class chains are not just 橋/箸/端:
the decoder's 1000-nbest list also contains two-morpheme noun compounds such as
`派施` (−22.55958) for はし and `緒喪` (−23.00480) for おも, plus katakana nouns
(`ハシ` −12.55927, `オモ` −12.13423). `max(stem) − min(noun)` is therefore
dominated by the long tail, not by the parse that a user sees.

The data contradicted the plan's acceptance claim in three ways:
1. §5 says the default 3.0 leaves ≈2.0 margin over the lowest noun `箸`
   (−8.24789 → 0.974). That holds for the curated 橋/箸/端 set (reproduced:
   0.97410), not for "all noun-class candidates" (15.28579).
2. Even restricting noun-class candidates to *single-record* nouns raises the
   worst case above 3.0: はし `ハシ` −12.55927 → 5.28548; おも `オモ`
   −12.13423 → 6.76356; み `巳` −11.10209 → 5.95382; き `棋` −11.72173 →
   4.71348; い `韋` −12.28572 → 7.26464.
3. Best-stem-vs-best-noun over all noun-class candidates still gave 6.76356
   for おも (its only single-record noun is the obscure `オモ`), so no plausible
   reading of "all noun-class candidates" supported 3.0; only the curated
   same-reading kanji noun set did.

## Lead arbitration (2026-12-10, binding)

1. The §4.6 step-7 literal formula `max(stem) − min(all noun-class)` is
   **REJECTED** as the gate criterion. Grounds (this probe's own data):
   it is dominated by long-tail junk nouns (the 派施 −22.56 class), and a
   universal stem-suppression default would demote desired mid-verb fragments
   (おも → 思:おも; い → 行:い with only junk single-record noun alternatives)
   below junk nouns.
2. The meaningful criterion is the complaint class only: for inputs with
   plausible kanji alternatives (はし: 橋/箸/端), the best stem must fall below
   them at the default. §5's primary comparison (required 0.97410) is the
   ground truth; 3.0 covers it with margin.
3. **DEFAULT `stem_penalty = 3.0f` STANDS.** E-Q1's pin
   `stemPenalty() == 3.0f` is unblocked; `--stem-penalty` /
   `ModelConfig.stem_penalty` remain the §18 tuning mechanism.
4. `probe_stemdist.cpp` + `probe_stemdist_run.log` are retained as evidence;
   they were not re-run against a different criterion.

## Test appends and observed RED

Appended exactly per §6.2 (all id/record selection live; no id or score pins):
`A-C15..A-C17` in `tests/adapters_test.cpp` (with `resolvePosIdByName`,
`firstVerbRecord`, `firstAdjectiveStem` helpers), `E-Q1..E-Q2` in
`tests/engine_test.cpp`, `CLI-Q1..CLI-Q3` in `tests/cli_test.cpp`.

BUILD-OK: `cmake --build build/eternitype -j 2`, log `/tmp/opencode/build_16b.log`.

| Target | Predicted | Observed | Exit | Failing case (assertion) |
|---|---|---|---|---|
| adapters | 17 | 15 passed / 2 failed | 2 | A-C15 stem `local_score` 0.0 == −2.5; A-C17 `batch[0].local_score` 0.0 == −2.5 |
| engine | 19 | 18 passed / 1 failed | 1 | E-Q2 `foundStemPenalty` false |
| cli | 16 | 14 passed / 2 failed | 2 | CLI-Q1 and CLI-Q2 `REQUIRE(status.isOk())` false (flag unrecognized) |
| ctest | 11/14 | 11/14 | 8 | only adapters, engine, cli; all other targets green |

A-C16 passed as the pos-gate guard; E-Q1 passed on the echo; CLI-Q3 passed
vacuously as unknown-flag rejection. Logs: `/tmp/opencode/adapters_16b.log`,
`/tmp/opencode/engine_16b.log`, `/tmp/opencode/cli_16b.log`,
`/tmp/opencode/ctest_16b.log`. Observed matches §6.2 exactly.

## Judgment calls (documented for audit)

1. `totals` = `Candidate.score` (EOS-free after Stage A; for all-dictionary
   candidates `score == rnn_score` since local is 0 with the penalty-0 rule).
2. `requiredPenalty_i = 0` when either class is empty (the spec states the
   no-noun case; the no-stem case is the same "nothing to rank" argument).
3. Classification precedence is `stem` (contains ≥1 rule record) before `noun`
   (all morphemes 名詞), per the §4.6 order.
4. `走:はし` / `橋/箸/端` records are selected by surface+reading for display
   only; no ids are pinned in any assertion (the probe has no assertions).
5. Model path is optional argv[1] with the repo-relative default; probe-local
   `名詞` id resolution uses `StringStorageTraversal` + first-record scan, never
   an id literal.
6. The probe's working compile additionally needed the full jpp include dirs
   (beyond §4.6's literal `-Iinclude -Ithird_party/jumanpp/libs`) because
   `adapters.cpp` includes jpp core headers; build-only, no behavioral change.
7. A-C15/A-C17 compare full step state/score against direct
   `RnnScorer::step` in addition to the local-score checks; those comparisons
   pass at RED, so the failed-assertion count stays at the §6.2 prediction.

## STOP status

**No STOP.** The arbitration resolved the probe-gate halt; the appended suite
produced the predicted honest RED exactly, and no other target regressed.

