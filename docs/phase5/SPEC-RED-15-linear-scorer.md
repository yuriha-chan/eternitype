# SPEC-RED-15 — RED suite for LinearScorer (Unit 15)

You are implementing the RED step of a TDD cycle for a new scoring
component. Your job: write the failing-but-honest test suite for the
ALREADY-SKELETONED `LinearScorer` API. Production code is OFF LIMITS.

## Deliverables (exactly two files)

1. `tests/linear_scorer_test.cpp` — the full RED suite per
   IMPLPLAN-15 §6 (binding; restate below).
2. `docs/phase5/Implementation_Notes.Linear_RED.md` — your report:
   observed RED (case pass/fail table, exit code), any judgment calls
   and their rationale, any plan ambiguity found. Mirror the format of
   docs/phase4/Implementation_Notes.Engine_RED.md.

Do NOT touch: src/**, include/**, CMakeLists.txt, any other test file,
docs/phase5/IMPLPLAN-15-linear-scorer.md.

## Required reading (in this order, all on disk)

- `docs/phase5/IMPLPLAN-15-linear-scorer.md` — the BINDING plan.
  §2 contracts, §5 provenance pins, §6 test matrix. §4 (implementation
  algorithm) is for the GREEN delegate; read it only to understand what
  the tests must pin.
- `include/eternitype/linear_scorer.h` — the FINAL public API (your
  suite compiles against this; do not propose changes).
- `tests/score_compat_test.cpp` — the established live-gate fixture
  idiom: SharedFixture (raw env + our components + JumanppExec with
  conf.in flags), lazy singleton, `kScoreTol = 1e-4f`, path walking.
  Mirror its structure; the linear fixture differs per §6 (raw env
  feeds LinearScorer — self-initFeatures is the point; separate exec
  for stock; entryPtrRaw match index instead of ReadingIndex).
- `docs/phase5/probes/probe_linear1.cpp` — the proven stock-extraction
  shape: per-connection `bnd->scores()->forPtr(c).at(0)`, nodeInfo at
  `starts()->nodeInfo().at(c.right)`, EOS via
  `lat->boundary(nbnd-1)->starts()->beamData().at(0).ptr` with the
  nbnd > 3 guard, MyExec subclass exposing env (not needed if you use
  JumanppExec directly for stock — exec's analyze/output are public;
  you need env access only if you read featureScorer; you do NOT).

## Current skeleton state (what makes your suite honestly RED)

`src/scorer/linear_scorer.cpp` honest stubs: `load` returns
`InvalidState << "LinearScorer::load: not implemented (skeleton stub)"`
(after null-arg checks); `scoreSequence` returns false unconditionally.
`Morpheme.entryPtrRaw` EXISTS and is captured (prereq edit landed);
fixture REQUIREs on `LinearScorer::load` therefore fail → your live
cases fail at their load gate, exactly as predicted.

## Test matrix (IMPLPLAN-15 §6 verbatim — binding)

Shared lazy fixture: raw `jumanpp::core::JumanppEnv env` +
loadModel(ETERNITYPE_TEST_MODEL); `MorphemeDictionary dict` (load from
env); `LinearScorer scorer` (load(env, &dict, &scorer)) — this env has
NO prior initFeatures, so the fixture proves the self-init contract;
stock side: `jumanpp::jumandic::JumanppExec exec` with conf.in flags
verbatim (nceBias 5.62844432562, unkConstantTerm -3.4748115191,
unkLengthPenalty -2.92994951022, perceptronWeight 1.0, rnnWeight
0.0176, modelFile = ETERNITYPE_TEST_MODEL); `(entryPtrRaw ->
MorphemeId)` sorted vector index built once from dict
(`std::vector<std::pair<jumanpp::i32, MorphemeId>>` sorted by raw;
binary search; ~1.78M pairs); `ok()` aggregates all load flags; every
live case begins `REQUIRE(fixture.ok())`.

Gate helper (per kanji input): analyze → fillTop1 path walk → for each
path node: `NodeInfo` + `linear = boundary->scores()->forPtr(c).at(0)`
+ match id via the raw index (REQUIRE matched; REQUIRE ids unique
across the path) → EOS linear via beamData().at(0).ptr (REQUIRE nbnd >
3 first) → `REQUIRE(scorer.scoreSequence(inputString, ids, &r))` →
per-step compare `|r.steps[i] - stock[i]| < kScoreTol` (1e-4f,
score_compat idiom) for k+1 steps incl. EOS → total vs stock sum
(|diff| < 1e-3f, left-to-right). NEVER hardcode stock values — relay
live. NEVER pin rankings.

Cases (names L-C1..L-C10 as in §6):
- L-C1 今日は医者に行く (5 nodes + EOS): per-step gate + total; WITNESS
  CHECKs: concatenation of matched dic surfaces == the input string
  (once, the concat-contract precondition); every matched entryPtrRaw
  > 0.
- L-C2 本を読んだ (4 + EOS; conjugated 読んだ).
- L-C3 東京大学 (2 + EOS).
- L-C4 コンピューター (1 + EOS; katakana codepoint-class coverage).
- L-C5 reuse determinism: score(A) → r1 (A = L-C2's ids+surface);
  score(B) → rB (B = L-C3's); score(A) → r2; REQUIRE r1.steps ==
  r2.steps elementwise (float ==, bitwise intent) AND r1.total ==
  r2.total.
- L-C6 synthetic id → REQUIRE_FALSE(scoreSequence(surfaceOf{0},
  {0, dict.size()}, &r)).
- L-C7 not-loaded: locally default-constructed LinearScorer (no
  fixture); REQUIRE_FALSE(scoreSequence("あ", {0}, &r)). The ONLY
  non-fixture case.
- L-C8 empty sequence: REQUIRE(scoreSequence("", {}, &r)); CHECK
  r.steps.size() == 1; CHECK r.total == r.steps[0]; CHECK
  std::isfinite both. (BOS→EOS only; stock-unverifiable by design —
  say so in a comment.)
- L-C9 capacity/order guard: ids = 4097 × {今日's id} (find 今日 by
  walking dict for surface 今日 or via L-C1's matched id), surface =
  今日's surface string; REQUIRE_FALSE. Pins guard 2 firing BEFORE
  the alignment guard (surface is not the 4097-fold concat).
- L-C10 misalignment: ids = {L-C1's first two ids} (今日, は), surface =
  今日は医者に行く; REQUIRE_FALSE (byte-walk cannot land the two-node
  concat on the 7-cp array).

Predicted honest RED (IMPLPLAN-15 §6): 10 cases | 1 passed (L-C7,
vacuous vs the false stub) | 9 failed (all at their fixture REQUIRE) |
binary exit 9; ctest 13/14 overall (only eternitype_linear_test red).
Catch2 v2 aborts a case at the first failed REQUIRE — early-gate cases
show fewer assertions than they will at GREEN; that is expected and
honest.

## Working commands (this environment)

```bash
export PATH="$HOME/.local/bin:$PATH"   # cmake 4.5.1 + ninja
cmake --build build/eternitype -j 2 > /tmp/opencode/build_red15.log 2>&1 \
  && echo BUILD-OK
./build/eternitype/eternitype_linear_test > /tmp/opencode/red15.log 2>&1
echo "exit=$?"   # inspect the log for the case table
ctest --test-dir build/eternitype -R eternitype_linear_test
```

Work from /workspace/eternitype. Redirect EVERY build/run output to a
log file and read it — never observe through `| tail` (masks exit
codes). A failed ninja build leaves a STALE binary that runs green
lies — gate every observation on BUILD-OK.

## STOP rules

- If the observed RED deviates from the prediction above (case counts,
  exit code, or a case failing somewhere other than its load gate),
  STOP: report the deviation in your notes and make no further edits.
  Do not "fix" tests to match a different shape.
- If you find a plan defect (ambiguity, unreachable expectation, wrong
  prediction), record it in your notes and apply the MINIMAL faithful
  interpretation; never silently weaken a case. Known-good example of
  the process: docs/phase3/Implementation_Notes.Unknown_RED.md.
- Positions/lengths are CODEPOINTS. Never hand-count Japanese strings;
  verify against live structures (probe logs, live matches).
- Do not add cases beyond the matrix; do not reorder guards; do not
  touch the plan or production files.
