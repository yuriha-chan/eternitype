# IMPLPLAN-17 — Engine Phase-A re-rank wiring (§12 Phase A)

Unit 17 of Phase 5. Binding plan for wiring the Unit-15 `LinearScorer` into
`ConversionEngine` as a POST-generation re-ranker of the RNN n-best.

Predecessors: Units 1–15. **HARD PRECONDITION: Unit 15 GREEN must have landed**
(`src/scorer/linear_scorer.cpp` real, `LinearScorer::load` returning Ok on the
jumandic model). While Unit 15 is the honest stub (`load` → InvalidState), the
engine fixture cannot load and no RED shape of this unit is observable. If a
delegate starts this unit and the engine fixture fails at `LinearScorer::load`,
STOP — do not weaken the fixture.

Design refs: §12 Phase A (lines 476–482): score the RNN-generated top candidates
using their surface string and morpheme sequence, **generated morphemes held
fixed**, and 「通常の Juman++ に表層文字列を再入力し、別の形態素列に対する最良
スコアを取得する方法で代用してはならない」 (never re-feed the surface to stock).
§3 score formula (lines 55–59). §13 Candidate/ConversionOptions (lines 492–527).
§14 (line 541: rankings are illustrative — never test pins). §18 A/B/C model
configurations (lines 723–728). §23 (components stay separate; decoder untouched).

---

## §0 Context and goal

Today `ConversionEngine::convert` returns `BeamDecoder::decode` verbatim
(`engine.cc:61-64`). The search hard-codes the linear slot to zero
(`beam_decoder.cpp:147`), and completed candidates carry
`linear_score = 0.0f` (`beam_decoder.cpp:184`). Therefore
`options.linear_weight` currently has no effect: the engine is always the
§18 A configuration (RNN only), and β=0 is the default
(`decoder.h:37`).

Goal of this unit: **Phase A re-rank**. After `decode()` returns the RNN
n-best, for β ≠ 0 score each returned candidate's FIXED
`(surface, morphemes)` pair through the live `LinearScorer`, fold
`β·S_linear` into `Candidate.score`, populate `Candidate.linear_score`, and
stable-sort the n-best by the recomputed score (descending). The decoder,
constraint, RNN scorer and beam files are NOT touched (§23; §12 Phase A
requires evaluation of already-generated sequences, not search-time
integration).

At β = 0 the existing decode path is returned untouched, byte-identically
(A-config preserved). This unit does not re-decode, does not widen, and does
not attempt to recover candidates pruned by the RNN: the re-rank domain is
exactly the candidate list `decode()` returned (≤ `options.nbest`).

Phase B (incremental features during search) and the §18 A/B/C harness are
out of scope (Unit 17).

## §1 Scope and files touched

| File | Change |
|---|---|
| `include/eternitype/engine.h` | include `linear_scorer.h`; add `std::unique_ptr<LinearScorer> linear_` member (5th component). `ModelConfig` unchanged. |
| `src/engine/engine.cc` | `load`: construct + load `LinearScorer` in place, failure propagates. `convert`: post-decode re-rank block behind the β guard. |
| `tests/engine_test.cpp` | EXTEND: cases E-C18..E-C25 (existing E-C1..E-C17 unchanged). |
| `CMakeLists.txt` | add `src/scorer/linear_scorer.cpp` + `third_party/jumanpp/src` include dir to the three targets that compile `engine.cc` (§4.5). No new target. |
| `docs/phase5/Implementation_Notes.Rerank_RED.md`, `…Rerank_GREEN.md` | delegate reports. |

No decoder, constraint, RNN-scorer, morpheme, index or CLI-logic file changes.
No public API addition; no `ModelConfig` field.

## §2 Binding contracts (lead-settled)

### §2.1 Load: LinearScorer is component 5, fail-loud

`LinearScorer` is loaded IN PLACE into an engine-owned
`std::unique_ptr<LinearScorer>` (non-movable, `RnnScorer`/`LinearScorer`
pattern). Load order (documented in the code at the load site):

```
JumanppEnv::loadModel
  → MorphemeDictionary::load
  → RnnScorer::load + buildVocabMap
  → LinearScorer::load          (new; self-inits static features)
  → computeReadingIndexIdentity → ReadingIndex cache load/build
  → unknownPenalty_, loaded_ = true
```

`LinearScorer::load` requires the SAME env + dic; it calls
`env->initFeatures(...)` when `patternStatic == null` (the engine never runs
`JumanppExec` — IMPLPLAN-15 §4.2). `computeReadingIndexIdentity` reads only
model part sizes/versions (`reading_index_cache.cpp:88-109`), so the inserted
step cannot perturb the cache identity.

`JPP_RETURN_IF_ERROR` wraps the call: a non-Ok `LinearScorer::load` **fails
the whole engine load** (`loaded_` stays false, every public method inert).
No silent degradation, no fallback to RNN-only.

### §2.2 Re-rank trigger and position

- Trigger: `options.linear_weight != 0.0f`. Evaluated **after** `decode()`.
- `linear_weight == 0.0f` (including the default): return the `decode()`
  result without reading or writing any candidate field and without sorting.
  This is the A-config byte-identity guarantee (§2.6).
- The decode-time guards (`!loaded_`, `beam_width == 0`, `nbest == 0`) stay
  first and are unchanged: they return `{}` before any decoding or linear
  work.

### §2.3 Per-candidate linear score + un-scorable contract

For every candidate in the decoded list (including the empty-input
candidate, see §9 D-a):

```
LinearScores ls;                     // caller-owned, value-initialized
bool ok = linear_->scoreSequence(
    StringPiece{candidate.surface.data(), candidate.surface.size()},
    candidate.morphemes, &ls);
candidate.linear_score = ok ? ls.total : 0.0f;
```

`false` (LinearScorer guard: not loaded / > kMaxMorphemes / any synthetic
id ≥ dic size / invalid UTF-8 / surface ≠ concat of morpheme surfaces,
`linear_scorer.h:69-83`) means the linear contribution of that candidate is
**0.0f**, and the candidate **still participates** in the re-rank. The
`surface` passed is the candidate's own concatenated surface; the morpheme
ids are the candidate's own ids (same env/dic), so guard 5 can only fire on a
construction bug.

`linear_score` stores the **raw linear total**, independent of γ (and of β);
it is not multiplied by any weight.

### §2.4 Score recomputation

For each candidate:

```
candidate.score = options.rnn_weight   * candidate.rnn_score
                + options.linear_weight * candidate.linear_score
                + options.local_weight  * candidate.local_score;
```

Left-to-right float expression exactly as written (same association in the
test). α = `options.rnn_weight`, β = `options.linear_weight`,
γ = `options.local_weight`. `rnn_score`, `local_score`, `surface`,
`morphemes` are not modified.

### §2.5 Ordering

`std::stable_sort(candidates.begin(), candidates.end(),
[](const Candidate& a, const Candidate& b){ return a.score > b.score; });`

Descending by score. `stable_sort` is required (not `sort`): candidates with
equal recomputed score keep the order `decode()` produced (which is decode
score desc, then `morphemes <`; `beam_decoder.cpp:189-195`). This is the
determinism contract for ties.

### §2.6 β = 0 is byte-identical

Because the β = 0 path returns before the loop and the sort, the returned
values are exactly the decoder's values (all fields, including
`linear_score == 0`). There is no linear call, no score rewrite, no reorder.

### §2.7 Scope of the re-rank

Only the already-returned n-best is re-scored; duplicate removal and
nbest truncation happen inside `decode()` and are not redone here. The
candidate SET is unchanged by re-ranking (only `score`/`linear_score` and
order change).

### §2.8 Re-entrancy

`convert` stays `const` and stack-local except for `linear_`. Candidates are
scored sequentially; `LinearScorer::scoreSequence` is `const` and re-entrant
(`linear_scorer.h:82-86`). Single-threaded use remains the contract (same as
Unit 13); the shared LinearScorer buffers are not thread-safe.

## §3 Header delta (`include/eternitype/engine.h`)

Add after the `rnn_scorer.h` include:

```cpp
#include "eternitype/linear_scorer.h"
```

Add the member after `rnn_` (load order: env, dic, rnn, linear, index):

```cpp
  std::unique_ptr<RnnScorer> rnn_;
  // Phase-5 §12 Phase A re-ranker; loaded after RnnScorer/vocabMap.
  std::unique_ptr<LinearScorer> linear_;
  std::unique_ptr<ReadingIndex> index_;
```

The class-level header comment refers to the Unit-13 component set; do not
rewrite it. No accessor, no signature change, no `ModelConfig` change.

## §4 Implementation (`src/engine/engine.cc`)

### §4.1 `load` — insert immediately after the `buildVocabMap` call

(Unit 16B added a stem-rule block after `buildVocabMap`; the LinearScorer load
goes directly after `buildVocabMap`, BEFORE that block, matching §2.1's
documented order. Anchor by the call, not by line number.)

```cpp
  JPP_RETURN_IF_ERROR(result->rnn_->buildVocabMap(result->dic_.get(), nullptr));
  // §12 Phase A: loaded after env+dic and after vocab mapping; self-inits the
  // jumandic static features (the engine never runs JumanppExec).
  result->linear_ = std::make_unique<LinearScorer>();
  JPP_RETURN_IF_ERROR(LinearScorer::load(
      result->env_.get(), result->dic_.get(), result->linear_.get()));
  StemRule stemRule;          // Unit 16 Stage B (unchanged)
  ...
  ReadingIndexIdentity identity;
  ...
```

Failure here returns the Status unchanged; `loaded_` is set only at the end,
so `*result` is inert.

### §4.2 `convert` — replace the tail (the `return decoder.decode(...);` line)

(Unit 16B changed the `ProductionScorer` ctor to 5 args with a `StemRule`;
keep the current construction verbatim — anchor by the decode call.)

```cpp
  ProductionScorer scorer{*rnn_, *dic_, &gen, unknownPenalty_,
                          StemRule{stemPenalty_, stemPosId_, stemConjFormId_}};
  DictionarySurfaces surfaces{*dic_, &gen};
  BeamDecoder decoder{scorer, surfaces};
  std::vector<Candidate> candidates = decoder.decode(constraint, options);
  if (options.linear_weight == 0.0f) {
    return candidates;
  }
  for (Candidate& candidate : candidates) {
    LinearScores linear;
    if (linear_->scoreSequence(
            StringPiece{candidate.surface.data(), candidate.surface.size()},
            candidate.morphemes, &linear)) {
      candidate.linear_score = linear.total;
    } else {
      candidate.linear_score = 0.0f;
    }
    candidate.score = options.rnn_weight * candidate.rnn_score +
                      options.linear_weight * candidate.linear_score +
                      options.local_weight * candidate.local_score;
  }
  std::stable_sort(candidates.begin(), candidates.end(),
                   [](const Candidate& a, const Candidate& b) {
                     return a.score > b.score;
                   });
  return candidates;
}
```

Add `#include <algorithm>` at the top of `engine.cc` (stable_sort). Add
`#include "eternitype/linear_scorer.h"` (also pulled by engine.h; keep the
explicit include for the component's own use). Keep the two comments shown
(load-order assumption + Phase-A marker); no other comments.

### §4.3 Guard / execution order (normative)

| # | Condition | Action |
|---|---|---|
| 1 | `!loaded_` | `{}` |
| 2 | `beam_width == 0 \|\| nbest == 0` | `{}` |
| 3 | — | normalize, build generator/constraint/scorer/surfaces/decoder (unchanged) |
| 4 | — | `decode()` (unchanged) |
| 5 | `linear_weight == 0.0f` | return decode result untouched |
| 6 | per candidate | `scoreSequence`; false ⇒ 0.0f; store raw total |
| 7 | per candidate | recompute `score` |
| 8 | — | `stable_sort` desc (ties = decode order) |

`linear_` is guaranteed non-null whenever `loaded_` is true (§4.1); no
defensive null branch is added.

### §4.4 Float semantics

Compiled with `-ffast-math` (`CMakeLists.txt:21`). The formula above is the
normative expression; tests compare with a tolerance (ε = 1e-4) rather than
bitwise, except for the β = 0 identity comparisons (exact `==` of unchanged
fields). Scores are finite for the shipped model (RNN + perceptron sums); no
NaN guard is added (`options` floats are a caller precondition, and the CLI
already rejects non-finite values).

### §4.5 CMake (`CMakeLists.txt`) — build-graph only

`engine.cc` now references `LinearScorer` symbols, so every target compiling it
must compile `src/scorer/linear_scorer.cpp` (which needs the jpp `src` include
dir for `core/impl/feature_impl_types.h`, IMPLPLAN-15 §6).

1. `eternitype_engine_test` (sources line ~305; include dirs lines ~312-315):
   add `  src/scorer/linear_scorer.cpp` after `src/scorer/rnn_scorer.cpp`;
   add `${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/src`.
2. `eternitype` (sources ~338; include dirs ~345-347): same source line; add
   `${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs` and
   `${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/src`.
3. `eternitype_cli_test` (sources ~362; include dirs ~369-372): same source
   line; add `${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/src`.

No link-line change (`jpp_core jpp_jumandic jpp_rnn` already present
everywhere). No new test target: `eternitype_linear_test` is unchanged.
CLI *behavior* (argument parsing/output shape) is untouched; the CLI binary
merely gains β support because the engine now honors `linear_weight`.

## §5 Provenance / ground truth used by this plan

| Fact | Evidence |
|---|---|
| Search fixes linear to 0 and candidates start with `linear_score = 0` | `beam_decoder.cpp:147`, `:184` |
| Candidate fields: `score` = Σ(α·rnn+β·linear+γ·local−penalty)+α·finish; `rnn_score` = Σ rnn only; `local_score` = Σ local only; penalties are 0 in the MVP (`constraint.h:39-46` and unknown fallback) | `beam_decoder.cpp:149-168`, `:182-186`; `unknown.h` Transition penalty = 0 |
| Decode ordering is score desc then `morphemes <`; dedup by surface; nbest truncation | `beam_decoder.cpp:189-213` |
| β default 0; α default 1; γ default 1 | `decoder.h:33-39`; design §3 lines 63-69 |
| LinearScorer un-scorable guards incl. synthetic id and misalignment; empty sequence is scorable (steps.size()==1) | `linear_scorer.h:64-86`; IMPLPLAN-15 §6 L-C6/L-C8 |
| Un-scorable ⇒ engine treats as linear 0 | IMPLPLAN-15 §8 |
| きょうはいしゃにいく: 10 candidates, ALL dictionary ids | IMPLPLAN-13 §5 (probe_engine_run.log) |
| U+0660×3: exactly 1 synthetic candidate; local −9.0; empty input: 1 empty candidate | IMPLPLAN-13 §5 |
| `-ffast-math` is global | `CMakeLists.txt:21` |
| Recent test-command form | `export PATH="$HOME/.local/bin:$PATH"; cmake --build build/eternitype -j 2; ctest --test-dir build/eternitype --output-on-failure` |

Display-only provenance from IMPLPLAN-15 §5 (今日は医者に行く linear steps,
etc.) is never used as a test value. No ranking or score pin is introduced.

## §6 Test matrix — `tests/engine_test.cpp` EXTENDED

Existing helper functions stay: `shared()` fixture, `checkCandidates`,
`checkSameCandidates` (bitwise field equality), `allDictionaryIds`. Add one
case-local fixture for the direct LinearScorer witness (E-C21 only):

```cpp
struct DirectLinearFixture {          // lazy; created on first use
  jumanpp::core::JumanppEnv env;      // raw env, no JumanppExec
  jime::MorphemeDictionary dict;
  jime::LinearScorer scorer;
  bool ok = false;
  DirectLinearFixture() {
    ok = env.loadModel(ETERNITYPE_TEST_MODEL).isOk() &&
         jime::MorphemeDictionary::load(&env, &dict).isOk() &&
         jime::LinearScorer::load(&env, &dict, &scorer).isOk();
  }
};
```

Includes added to the test file: `eternitype/linear_scorer.h`,
`core/env.h`, `<cmath>` (isfinite). The direct fixture is deliberately NOT in
`SharedFixture` (one extra model load, only paid when E-C21 runs).

Options used per case (`α`, `β`, `γ` = rnn/linear/local weight):

| Case | Action / input | Assertions (mechanism only) |
|---|---|---|
| E-C18 | β = 0: `convert("きょうはいしゃにいく", default)` and `convert("はし", default)`; then explicit `ConversionOptions{64,10,1.0f,0.0f,1.0f}` on the same inputs | every candidate `linear_score == 0.0f` (exact); default vs explicit-β0 results `checkSameCandidates` (bitwise, all five fields) ⇒ A-config byte identity |
| E-C19 | β = 0.5, α = 1, γ = 1: `convert("きょうはいしゃにいく")` | for every candidate: fields finite; `score ≈ α·rnn_score + β·linear_score + γ·local_score` (ε 1e-4); for every all-dictionary candidate `linear_score != 0.0f`; at least one all-dictionary candidate exists (non-vacuity; probe says all 10) |
| E-C20 | β = 0.5 on `きょうはいしゃにいく` and `はし` | output `score` is non-increasing (`cands[i].score >= cands[i+1].score`) |
| E-C21 | β = 0.5 on `きょうはいしゃにいく`; `DirectLinearFixture` live | for each candidate call `scoreSequence(c.surface, c.morphemes, &ls)`: if true ⇒ `c.linear_score ≈ ls.total` (ε 1e-5); if false ⇒ `c.linear_score == 0.0f`; require ≥1 true (live relay on the engine's own ids/surface — no hardcoded values) |
| E-C22 | β = 0.5 on U+0660×3 (`"\xdb\xb0\xdb\xb0\xdb\xb0"`) | exactly 1 candidate; `linear_score == 0.0f` (synthetic id ⇒ un-scorable); `score ≈ α·rnn_score + γ·local_score` (β term is 0); candidate still returned |
| E-C23 | β = 0.5 on `きょうはいしゃにいく` and `コンピューター` | `checkCandidates(...)` (§17.4 auto-check: readings concat == normalized input; surfaces concat == candidate surface; id space) still holds |
| E-C24 | β = 0.5: `convert("")`; also `beam_width = 0` and `nbest = 0` with β = 0.5 | empty input ⇒ exactly 1 candidate, empty surface, 0 morphemes, finite `score`/`linear_score` (value NOT pinned, §9 D-a); degenerate guards ⇒ `{}` (guards precede decode) |
| E-C25 | β = 0.5 on `はし`, twice; plus β = 0 on the same input | two β runs `checkSameCandidates`; candidate surface sets of β and β0 runs identical (re-rank changes order only); for adjacent pairs with exactly equal β score, their relative order matches the β0 (decode) order |

Never pin: rankings, top-1 surface, score/linear magnitudes, or which candidate
wins. E-C19/E-C21 assert identities/relays, not values (design §14; §17.2
style).

### §6.1 Which cases pin A-config byte identity

- **Structural pin:** the `linear_weight == 0.0f` early return (§4.2) — no
  candidate is read, written, or sorted on the β = 0 path.
- **Observational pins:** all existing E-C1..E-C17 run with default options
  (β = 0) and must remain green unchanged. The equality-bearing ones are
  **E-C4** and **E-C14**, which use `checkSameCandidates` (bitwise `==` over
  surface, morphemes, `score`, `rnn_score`, `linear_score`, `local_score`)
  across two engines / repeated conversions; **E-C12** (local −9.0, synthetic
  shape) and **E-C13** (empty candidate) additionally pin the decode-side
  field contract. **E-C18** adds the direct β0 assertion (`linear_score == 0`
  and default ≡ explicit β0).
- These cannot detect a drift common to both compared runs, so the early
  return is the guarantee; the tests are the regression net.

### §6.2 Predicted honest RED (chosen stub state)

Chosen skeleton (lead-authored before RED):
`engine.h` has the `linear_` member/include; `engine.cc` `load` calls
`LinearScorer::load` (Unit 15 is GREEN); **`convert` is unchanged** — β is
ignored, so every candidate keeps `linear_score = 0` and the decode score.
(If the skeleton also omits the load line, the prediction is identical,
because `convert` still ignores β; GREEN then adds the load line too.)

With that stub, under the Unit-16A EOS-free decode (`Candidate.score ==
hyp.total` exactly; commit 35e87ef — supersedes this plan's §9 open note):

- PASS: E-C1..E-C18 (E-C18 is exactly the stub behavior), E-C20 (decode
  output is already score-sorted — non-discriminating, kept as a guard),
  E-C22 (vacuous: its score identity α·rnn+γ·local now holds at the stub
  because the EOS term is gone AND `linear_score == 0` holds — it becomes a
  post-GREEN regression guard only), E-C23, E-C24, E-C25 (unchanged path is
  deterministic).
- FAIL at the first discriminating assertion:
  - **E-C19** — the score identity PASSES at the stub (β·linear == 0), but
    the `linear_score != 0.0f` assertion over all-dictionary candidates
    fails (stub keeps 0);
  - **E-C21** — engine `linear_score == 0` vs the direct scorer's non-zero
    total on the same ids.
- **Total: 27 cases | 25 passed | 2 failed (E-C19, E-C21); binary exit
  ≈ 2** (Catch2 v2 exit = failed-assertion count); existing suite is 19
  cases (E-C1..E-C17 + Unit-16B's E-Q1/E-Q2), extended to 27.
- If Unit 15 is not GREEN, the engine fixture fails to load and all gated
  cases fail at `REQUIRE(fx.loaded)` — that is the *precondition* shape, not
  the expected RED; STOP and escalate.
- If Unit 15 is not GREEN, the engine fixture fails to load and all gated
  cases fail at `REQUIRE(fx.loaded)` — that is the *precondition* shape, not
  the expected RED; STOP and escalate.

## §7 Process

1. Lead: confirm Unit 15 GREEN; write the skeleton (header §3, `load` §4.1,
   `convert` unchanged, CMake §4.5). Gate: BUILD-OK + full ctest 14/14
   (engine test still its old green: 19 cases, E-C1..E-C17 + E-Q1/E-Q2).
2. RED delegate (fresh Senior-Programmer): write E-C18..E-C25 in
   `tests/engine_test.cpp` only (+ `Implementation_Notes.Rerank_RED.md`).
   Observe behind the BUILD-OK gate; STOP on any deviation from §6.2
   (including any existing E-C1..E-C17 regression).
3. Lead audit of the RED suite (fix myself, never re-delegate).
4. GREEN delegate (fresh, writer ≠ implementer): implement §4.2 only
   (`convert`). Expect 25/25, ctest 14/14; report
   `Implementation_Notes.Rerank_GREEN.md`. Deviations from §4 → report,
   do not adopt silently.
5. Lead REFACTOR + full regression + `WALKTHROUGH.md` Phase-5 Unit-17 entry
   + TASKS.md line.

## §9a Pre-RED corrections (lead, 2026-12-10)

- §4.1/§4.2 anchors updated for the Unit-16B state (stem-rule block after
  `buildVocabMap`; 5-arg `ProductionScorer` ctor with `StemRule`). Insertion
  points are structural, not line-numbered.
- §6.2 predictions recomputed under Unit 16A's EOS-free decode (commit
  35e87ef): E-C19 fails via `linear_score != 0`, E-C22 vacuous-passes, total
  27 | 25 | 2, exit ≈ 2. §9's EOS open note CLOSED (see above).
- §7 step-5 typo: the WALKTHROUGH entry is Unit 17 (was "Unit-16").

## §9b Post-GREEN corrections (lead, 2026-12-10)

- SPEC-GREEN-17 §4.2 said "all-dictionary **non-empty** only" — a lead
  authoring defect contradicting §2.3/D-a (the empty-input candidate IS
  scored per IMPLPLAN-15 L-C8; the plan's D-a even recorded the explicit
  skip as the alternative). The GREEN delegate followed the SPEC and
  implemented the skip; the lead then fixed `engine.cc` directly
  (`allDictionary` initialized true, empty candidate flows through
  scoreSequence("", {})), re-verified the engine suite green (27/27, 1320
  assertions), and this §9b documents the arbitration. D-a is now
  implemented as pinned; the "non-empty" wording was rejected.

## §8 Out of scope

- Phase B (search-time/incremental linear features, design §12 lines 484–490).
- §18 A/B/C/D harness, weight selection, ranking comparison, beam sweep
  (Unit 17).
- CLI changes: no new flags, no output changes; `--linear-weight` already
  parses and is now honored by the engine.
- `ConversionSession` (§15, Phase 6).
- Unk-node linear scoring (synthetic ids stay un-scorable ⇒ 0;
  IMPLPLAN-15 §8).
- Widening/re-decoding to recover candidates after re-rank.
- Black-box test of `LinearScorer::load` failure: not inducible with the
  shipped model (a corrupt/nonexistent model fails earlier in `loadModel`).
  The contract is structural (`JPP_RETURN_IF_ERROR` at the §4.1 site,
  `loaded_` committed last) and audited by inspection.
- Thread safety beyond the existing single-threaded contract.

## §9 Decisions beyond the pinned list, and open semantic note

Recorded so Lead can audit (none changes the pinned behavior):

- **D-a — the empty-input candidate IS scored.** §2.3 says “for each
  candidate”, so β ≠ 0 calls `scoreSequence("", {})`; per IMPLPLAN-15 L-C8
  this succeeds (BOS→EOS) and `linear_score` becomes that single step. The
  empty-input SHAPE (1 candidate, empty surface/morphemes) is preserved; the
  value is not pinned and E-C24 only asserts finiteness. If Lead instead
  wants `linear_score == 0` for the empty candidate, add an explicit
  `morphemes.empty()` skip — this plan follows the pinned “each candidate”
  rule.
- **D-b — E-C21 uses a second, case-local env+dict+LinearScorer fixture.**
  The engine exposes no component accessors, and adding one only for tests
  would widen the public API. Cost: one extra model load (~seconds and
  memory) paid only when E-C21 executes; Unit 13's E-C4 already keeps two
  full engines alive, so this is within the established budget. No stock
  `JumanppExec` is constructed (not needed: this is a live relay, not a
  §17.2 gate).
- **D-c — E-C20 passes at RED** because the decoder already returns
  score-descending order. It is kept as a post-GREEN regression guard
  (unsorted output would be caught), not as a RED discriminator.
- **D-d — tolerances.** β ≠ 0 identities use `Approx` ε = 1e-4 (E-C21 relay
  1e-5) because of `-ffast-math`; the β = 0 comparisons stay bitwise.
- **D-e — no golden snapshot.** A-config identity is not asserted against a
  stored candidate list (that would pin rankings, §14); it is asserted by
  the early-return guarantee plus E-C4/E-C14/E-C18.

**Open semantic note — CLOSED by Unit 16A (was: Lead confirmation requested).**
`Candidate.rnn_score` is `hyp.rnn` (no EOS finish term). Before Unit 16A the
decode-time `Candidate.score` was `hyp.total + α·finish`, so the pinned
formula would have dropped the EOS contribution. Unit 16A (commit 35e87ef)
removed the finish term from the decode ranking entirely: `Candidate.score ==
hyp.total` exactly, i.e. α·rnn + γ·local (β·linear == 0 in the decoder). The
pinned formula is therefore EXACTLY the decode score's field-based mixture —
no EOS folding question remains, and E-C19/E-C22's identities hold under it
verbatim. No amendment needed.

**Corrections record:** append RED/GREEN observations here after each stage
(target counts, exit codes, any audit fix). Placeholder.

**Lead ruling on the EOS escalation (2026-12-10, user-directed) —
CLOSED.** The user has directed that conversion segments must NOT
assume EOS at the end (segments are usually not sentence-split), which
overrides design §10's rank-with-EOS for conversion ranking. The
quality unit (Unit 16) removes the `finish` term from decode()'s
end-position ranking; after it lands, decode `score` is exactly
α·rnn + γ·local and `Candidate.rnn_score` (EOS-excluded) makes the
pinned re-sort formula `α·rnn_score + β·linear + γ·local` EXACT — not
a field-based mixture. Direction: sequence this unit AFTER Unit 16;
the §2 formula stands verbatim, no EOS folding into fields. Unit
renumbered 16→17 (quality fixes take precedence); file renamed
accordingly. Hard precondition unchanged: Unit 15 GREEN (satisfied
2026-12-10).
