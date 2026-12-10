# IMPLPLAN-18 — 1-mora unknown S_local surcharge

Unit 18 of Phase 5. BINDING plan; this document changes no source or test code.

Predecessors: Units 1–17 GREEN/closed. This unit is a small, scoring-side-only
change pinned by the user at m1591. It does not revisit the decision.

## §1 Objective and provenance

The 1-codepoint unknown fallback is abused to "fill gaps". User m1591, core
verbatim:

> "practically one-mora unknown word is rare (unknown words are usually unknown
> proper nouns or unknown kanji compound neologism). one-mora unknown word can
> be abused to 'fill the gap' easily. plan A (one mora) can be implemented just
> by adjusting the cost formula"

Resolution (plan A, cost formula only): synthetic unknown ids receive
`local_score = −unknownPenalty × kOneMoraUnknownFactor`, with
`kOneMoraUnknownFactor = 2.0f`.

This is exactly the plan-A class today: `UnknownMorphemeGenerator` emits only
1-codepoint fragments (`unknown.h:30-35`; `src/constraint/unknown.cpp:33`
slices `substr(i, 1)`; `fragmentCodepoints()` returns `1`,
`src/constraint/unknown.cpp:48-51`). Multi-cp kana-run unknowns were deferred
at IMPLPLAN-11 §2.6 and remain absent, so every synthetic unknown is a 1-mora
unknown. If they are added later they take the base penalty; that future unit
must gate the factor by fragment codepoint count.

Rationale: a 1-cp unknown step is `−6.4048 (RNN) + −3.0 (S_local) ≈ −9.40`,
inside the dictionary median band (p50 −9.15, `docs/CONSULTATION.md:30`), so it
can replace a legitimate step. With `×2` it is `−6.4048 + −6.0 ≈ −12.40`,
below the median, while the fallback remains available whenever no dictionary
parse exists (U-C8 proves availability at an extreme penalty). Pricing change,
not removal.

## §2 Binding contracts

### §2.1 Constant

```cpp
// include/eternitype/adapters.h, namespace eternitype, next to ProductionScorer
// Unit 18: every synthetic id emitted by UnknownMorphemeGenerator is a 1-cp
// (1-mora) fragment today (unknown.h:30-35); that "fill the gap" class (m1591)
// gets a doubled S_local. Scoring constant, NOT a config knob.
inline constexpr float kOneMoraUnknownFactor = 2.0f;
```

Placement: public header next to `ProductionScorer`, not a private
`adapters.cpp` constant. It is part of the scorer's pricing contract (like the
header-visible default `unknownPenalty = 3.0f`), has one implementation use,
and tests/docs can name it. It remains non-configurable: no `ModelConfig`,
`CliArgs`, ctor parameter or accessor.

### §2.2 Formula and precedence

The single shared local-score rule becomes:

```cpp
if (morpheme >= dic_->size())             return -unknownPenalty_ * kOneMoraUnknownFactor;
if (stem rule matches)                    return -stemRule_.penalty;
return 0.0f;
```

- Synthetic branch stays first and returns before any `dic_->at(morpheme)`
  access. Synthetic and stem signatures are disjoint: synthetic ids are outside
  `[0, dic_->size())`, and `resolveStemRule` returns real dictionary ids
  (`src/decoder/adapters.cpp:140-148`).
- Dictionary records are untouched (`0.0f` or `−stemPenalty`). A zero penalty
  needs no special case: `−0.0f * 2.0f == -0.0f`, and `-0.0f == 0.0f` in C++,
  so U-C9's `local_score == 0.0f` stays green. No `if (penalty == 0)` branch.

### §2.3 Preserved invariants

- §23 separation: only the scoring value changes. Constraint, decoder, beam
  search, RNN scorer, dictionary, engine ranking formula and CLI are untouched.
- Deadlock-breaker role: unknowns remain emitted, reachable and scored; they
  are merely pricier (`≈ −12.4/step` vs dictionary median `−9.15`).
- The existing `--unknown-penalty` / `ModelConfig.unknown_penalty` still scales
  the whole family; its default stays `3.0f`.
- Engine echo: `ConversionEngine::unknownPenalty()` continues to echo the
  configured base penalty (`src/engine/engine.cc:146`,
  `include/eternitype/engine.h:79`). No factor echo is added because the factor
  is a compile-time constant, not configuration. E-C1/E-Q1 pins stay valid.
- `step()` and `stepBatch()` remain behaviorally identical: both call the one
  private helper (`src/decoder/adapters.cpp:158`, `:179`). No second edit site.

## §4 Algorithm and edit sites

No CMake change and no new test file or target; all edits are in existing files.

### §4.1 `src/decoder/adapters.cpp:139-151`

The synthetic branch is the only edit:

```cpp
float ProductionScorer::localScoreFor(MorphemeId morpheme) const {
  if (morpheme >= dic_->size()) {
    return -unknownPenalty_ * kOneMoraUnknownFactor;
  }
  ...
}
```

`step()` (`:153-160`) and `stepBatch()` (`:169-182`) already assign
`result.local_score = localScoreFor(...)`; they are not edited. This avoids the
old pre-Unit-16 duplicate-branch drift risk. Refresh the file-header comment at
`:18-21` (it still says `-unknownPenalty`) to the doubled formula.

### §4.2 `include/eternitype/adapters.h`

- Add `kOneMoraUnknownFactor` at namespace scope near `ProductionScorer`.
- Update the class comment at `:58-60` and `:73-75` (synthetic ids carry
  `−unknownPenalty` today) to say `−unknownPenalty × kOneMoraUnknownFactor`.
- Update the `localScoreFor` declaration comment at `:99-103` likewise.

### §4.3 Existing test edits (TDD: edit pins, do not add cases)

Add one named test-local expectation constant per affected file's anonymous
namespace, deliberately independent of the production constant:

```cpp
constexpr float kExpectedOneMoraFactor = 2.0f;  // independent pin of m1591
```

`tests/adapters_test.cpp`:

- `:509` A-C13:
  `CHECK(batch[i].local_score == (isSynthetic ? -penalty : 0.0f));`
  → `CHECK(batch[i].local_score ==
  (isSynthetic ? -penalty * kExpectedOneMoraFactor : 0.0f));`
  With `penalty = 2.5f` (`:465`), two synthetic requests become `−5.0f`.
  A-C13's `:504` equality against `step()` stays green in both RED and GREEN
  because both paths share the helper.
- `:722` A-C17: `CHECK(batch[3].local_score == -3.0f);` → `−6.0f`
  (penalty `3.0f` at `:690`).
- Leave `:634`/`:638`/`:643`/`:665`/`:667`/`:719`/`:720`/`:721` unchanged:
  they are dictionary stem/non-stem pins and are unaffected.

`tests/unknown_test.cpp`:

- `:317` U-C4: `CHECK(actual.local_score == -penalty);` →
  `CHECK(actual.local_score == -penalty * kExpectedOneMoraFactor);`
  With `penalty = 2.5f` (`:296`), each of the 3 fragments becomes `−5.0f`.
- `:388-389` U-C6: `CHECK(candidate.local_score == -penalty *
  static_cast<float>(input.size()));` →
  `-penalty * kExpectedOneMoraFactor * static_cast<float>(input.size())`.
  With `penalty = 2.5f` and `input.size() == 3`, expected `−15.0f`.
- `:489` U-C9 (`penalty = 0.0f`) stays `0.0f` and needs no edit (§2.2).
- `:499`/`:502` U-C10 (base-penalty echo) stay unchanged.

`tests/engine_test.cpp`:

- `:331-332` E-C12: comment becomes "3 fragments x 3.0f x 2.0f"; assertion
  `CHECK(c.local_score == -9.0f);` → `CHECK(c.local_score == -18.0f);`.
- Refresh the file-header comment `:20-21` ("3 fragments x default 3.0f") to
  the doubled value.
- All other engine pins are structural or stem based and stay unchanged.

### §4.4 Untouched test files

`tests/decoder_test.cpp` uses `FakeScorer`s only (`:54`, `:71`, `:88`, `:107`)
and has no synthetic local pin. `tests/rnn_step_test.cpp:238` compares
`RnnScorer` results to each other, not to the adapter. `tests/cli_test.cpp`
pins only `--unknown-penalty` parsing (`:124`, `:134`, `:156`) and
`CliArgs.unknown_penalty`. `tests/exhaustive_decoder.hpp:109` uses `0.0f` for
its fake oracle. All remain byte-identical.

## §5 Provenance pins (verified by reading code)

| Fact | Evidence |
|---|---|
| Synthetic ids are `morpheme >= dic_->size()`; synthetic and dictionary branches are disjoint | `src/decoder/adapters.cpp:122`, `:140-148`; `include/eternitype/unknown.h:32-33` |
| One shared helper supplies both step paths; no separate stepBatch branch to edit | `src/decoder/adapters.cpp:139-151`, `:158`, `:179` |
| Today's generator emits only 1-cp fragments and reports 1 codepoint | `src/constraint/unknown.cpp:33`, `:48-51`; `include/eternitype/unknown.h:30-35` |
| Synthetic branch returns before any stem lookup, so "synthetic AND stem" cannot exist | `src/decoder/adapters.cpp:140-148`; `src/decoder/adapters.cpp:108` fills ids from `dic` records |
| Production local-score values are owned solely by the adapter; RnnScorer initializes 0 and the decoder only consumes `res.local_score` | `src/scorer/rnn_scorer.cpp:547`; `src/decoder/beam_decoder.cpp:148`, `:162`, `:187` |
| Engine folds `γ·local_score` generically; ranking formula unchanged | `src/engine/engine.cc:107` |
| Engine echoes only the configured base penalty | `src/engine/engine.cc:146`; `include/eternitype/engine.h:79`; default `:47` |
| Old pricing statement and dictionary distribution | `docs/CONSULTATION.md:24-31`; `docs/phase3/IMPLPLAN-11-unknown-fallback.md:52`, `:218`, `:243` |
| Live relay (display only, not a test pin): `٠٠٠` → one candidate, 3 synthetic ids, `local_score = −9` today | `build/eternitype/eternitype --model third_party/jumanpp/model/jumandic.jppmdl --nbest 10 --json ٠٠٠` |

No ranking or live score magnitude is a test expectation. The only numeric
test expectations are the ±-arithmetic pins listed in §4.3.

## §6 Test matrix and predicted honest RED

RED gate: BUILD-OK. The skeleton (§7 step 1) adds only the constant and
comments; production behavior is still the old `−unknownPenalty`. The RED
delegate edits only the test expectations above. Catch2 v2's process exit code
is the number of failed assertions.

| Target | Case | Pin | Old expected | New expected | Failed assertions at RED |
|---|---|---|---|---|---|
| `eternitype_adapters_test` | A-C13 `:509` | two synthetic requests (`:491-492`), `penalty = 2.5f` | `−2.5f` | `−5.0f` | 2 |
| `eternitype_adapters_test` | A-C17 `:722` | one synthetic id (`:696-699`), `penalty = 3.0f` | `−3.0f` | `−6.0f` | 1 |
| `eternitype_unknown_test` | U-C4 `:317` | loop over 3 input codepoints (`:106-108`), `penalty = 2.5f` | `−2.5f` each | `−5.0f` each | 3 |
| `eternitype_unknown_test` | U-C6 `:388-389` | one candidate, 3 fragments (`input.size() == 3`), `penalty = 2.5f` | `−7.5f` | `−15.0f` | 1 |
| `eternitype_engine_test` | E-C12 `:332` | 3 fragments, default `3.0f` | `−9.0f` | `−18.0f` | 1 |

Predicted RED shape:

- `eternitype_adapters_test`: **17 cases | 15 passed | 2 failed | exit 3**
  (A-C13 2 assertions, A-C17 1).
- `eternitype_unknown_test`: **12 cases | 10 passed | 2 failed | exit 4**
  (U-C4 3 assertions, U-C6 1).
- `eternitype_engine_test`: **27 cases | 26 passed | 1 failed | exit 1**
  (E-C12).
- All other targets green (`decoder` 20/20, `cli` 16/16, `score_compat`,
  `linear`, etc.). `ctest`: **11/14 targets green**; total 5 failed cases,
  8 failed assertions (exits 3 + 4 + 1).

Discrimination checks: A-C13 `:504` and A-C17 `:714` batch-vs-step equalities
must pass at RED (if they fail, the edit touched behavior — STOP). U-C4 `:324`
and U-C6's structural checks must pass. E-C12 remains one assertion; a changed
`c.morphemes.size()` or dictionary-id failure is not the predicted RED.

## §7 Process

1. **Lead skeleton**: add `kOneMoraUnknownFactor`, refresh stale comments in
   `adapters.h` only; leave `localScoreFor` unchanged. Gate: BUILD-OK, full
   ctest green.
2. **RED delegate** (fresh; writer ≠ later GREEN implementer): edit only the
   existing test pins/comments in §4.3; run the three affected binaries; report
   `docs/phase5/Implementation_Notes.UnknownMora_RED.md` with per-case exits.
   STOP on any deviation from §6.
3. **Lead audit**: each failure must be the predicted assertion at the predicted
   line; all non-predicted checks must pass.
4. **GREEN delegate** (fresh): change only `src/decoder/adapters.cpp:141`; run
   the three targets, then full ctest; report
   `docs/phase5/Implementation_Notes.UnknownMora_GREEN.md`.
5. **Lead REFACTOR + regression**: grep touched code for stale
   `local_score = -unknownPenalty` claims; run full ctest again.

GREEN acceptance: all three affected targets pass, full ctest 14/14, and no
test outside §4.3 changed.

## §8 Out of scope

- Kana-run multi-codepoint unknown generation (IMPLPLAN-11 §2.6). If added,
  that unit must make multi-cp fragments take the base penalty (gate the factor
  on `fragmentCodepoints() == 1`).
- Changing the `unknown_penalty` default (`3.0f`) or adding any config/CLI knob.
- Constraint, decoder, beam, RNN-scorer, dictionary, engine-rank or CLI changes
  (§23).
- §18 A/B/C evaluation sweeps and ranking opinions; the harness owns those.
- Rewriting historical plans or notes; §9 records supersession instead.

## §9 Correction record for superseded pricing text

Records only; do not edit the historical files.

- `docs/phase3/IMPLPLAN-11-unknown-fallback.md:52`, `:218`, `:243`: stated
  `local_score = -unknownPenalty` and `≈ −9.40` effective. Superseded by
  Unit 18: synthetic `−unknownPenalty × 2.0`, effective `≈ −12.40`.
- `docs/CONSULTATION.md:24-31` (C-4): the `≈ −9.40` / median-band rationale is
  superseded by the doubled formula; fallback availability is unchanged.
- `docs/phase3/WALKTHROUGH.md:134`, `:163`; `IMPLPLAN-12:181`, `:232`;
  `SPEC-GREEN-12:100`, `SPEC-RED-12:78`, `Perf_GREEN.md:58`: repeat the old
  formula as then-current. Superseded.
- `docs/phase5/IMPLPLAN-16-quality-fixes.md:182`, `:187`, `:192`, `:448`;
  `QualityB_GREEN.md:17`, `:97`: old synthetic branch. Superseded by §4.1.
- `docs/TASKS.md:42`: already describes Unit 18 correctly; no change.
