# IMPLPLAN-10 — Production adapters + live-model structural smoke (Phase 3, Unit 10)

Binding plan for TDD unit 10. Design refs: §9 (RnnScorer component shape),
§10 (decoder seams `DecoderScorer`/`SurfaceLookup`, settled in IMPLPLAN-9 §3),
§11 (unknown handling — via the `rnnId == unkId` exception path ONLY here),
§13 (feeds the Phase-4 `ConversionEngine`), §14 (never pin rankings),
§17.4 (conversion-case inputs + readings-concat auto-verification).

## §1 Objective

Two thin production adapters that satisfy the Unit-9 decoder seams over the
live Phase-1/2 components:

- `ProductionScorer` (`DecoderScorer`): wraps `const RnnScorer&` +
  `const MorphemeDictionary&`; `step()` builds the per-record
  `RnnStepInput` and delegates.
- `DictionarySurfaces` (`SurfaceLookup`): zero-copy views into the model's
  string storage via `MorphemeDictionary::surface`.

Plus a live-model structural smoke: full chain
normalize → `ExactReadingConstraint` → `BeamDecoder(ProductionScorer,
DictionarySurfaces)` on real §17.4 inputs, asserting STRUCTURE only.

This unit wires the last seam the Phase-4 engine (§13 `ConversionEngine`)
needs; it deliberately adds no new mechanism (§23).

## §2 Settled decisions and judgment calls

1. **`numCodepoints` = the normalized reading's codepoint length.** Stock
   uses the node's INPUT SPAN for the unk-exception length
   (`Node` `end_ - start_`, core_types.h:86; resolver applies it,
   rnn_scorer_gbeam.cc:305 region). In exact-reading mode the input span a
   dictionary morpheme consumes IS its normalized reading. This path is
   NOT a corner case: 75% of records map to `unkId` (probe9 stats:
   1,331,478 misses / 1,778,692 total) and score through the exception.
2. **Per-`step()` normalization, no caching.** `normalize(reading)` is
   recomputed on every `step()` call. Correct-first; the measured
   optimization pass owns memoization/precomputation (deferred with
   Unit-9 §2.15, TASKS "RNN score/state sharing" line). No speculative
   feature (GREEN rule).
3. **No score pins anywhere.** Values are §17.2-gated (Unit 7); rankings
   are §14-forbidden. Adapter correctness = live delegation EQUALITY
   against the same `RnnScorer` called directly (bitwise `==`, no
   Approx — identical components and inputs run identical float ops;
   same no-tolerance contract as IMPLPLAN-9 §2.3).
4. **`StringPiece` → `std::string_view`** via `(sp.data(), sp.size())`
   (no implicit conversion exists).
5. **Bounds/validity are frozen caller contracts** (same stance as the
   Unit-2 audit): morpheme ids reaching `step()`/`surface()` come from
   `ReadingIndex` transitions built from the SAME dictionary, so they are
   valid by construction; `at()` asserts in debug and is documented as
   frozen otherwise. The caller (fixture/Phase-4 engine) must run
   `RnnScorer::load` + `buildVocabMap` on a `MorphemeDictionary` from the
   SAME env BEFORE constructing/using the adapters — `rnnId` fields are
   otherwise 0 (EOS id) and scores are silently wrong.
6. **Home**: `include/jumanpp_ime/adapters.h` (public — Phase 4 needs it),
   `src/decoder/adapters.cpp` (implements decoder.h interfaces).
7. **Test home**: `tests/adapters_test.cpp`, new CTest target
   `ime_adapters_test`, own lazy `SharedFixture` WITHOUT `JumanppExec`
   (no stock comparison in this unit). Separate target (not folded into
   `score_compat_test`) keeps the §17.2 gate file frozen; the ~20s
   fixture cost is accepted.
8. **C-4 (§11 unknowns) is NOT touched**: adapters score whatever records
   the constraint emits; unknown-morpheme GENERATION is the §11 unit's
   business.

## §3 Public header (skeleton verbatim)

```cpp
// Unit 10 (Phase 3): production adapters over the live components —
// IMPLPLAN-10 §3. Design refs: §9 (scorer shape), §10 (decoder seams),
// §11 (rnnId==unkId exception path only), §13 (Phase-4 engine feed).
#pragma once

#include <string_view>

#include "jumanpp_ime/decoder.h"
#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/rnn_scorer.h"

namespace jumanpp {
namespace ime {

// Production DecoderScorer: delegates to RnnScorer with per-record
// RnnStepInput. numCodepoints = normalized reading length == the input
// span the morpheme consumes in exact-reading mode (stock uses the
// node's input span for the unk-exception length; core_types.h:86).
// Preconditions (caller contract, §2.5): rnn and dic loaded from the
// SAME env; buildVocabMap already ran on dic.
class ProductionScorer final : public DecoderScorer {
 public:
  ProductionScorer(const RnnScorer& rnn, const MorphemeDictionary& dic);

  RnnState initialState() const override;
  RnnStepResult step(const RnnState& from, MorphemeId morpheme) const override;
  float finish(const RnnState& from) const override;

 private:
  const RnnScorer* rnn_;
  const MorphemeDictionary* dic_;
};

// Production SurfaceLookup: zero-copy views into the model's mmap'd
// string storage. Valid while the JumanppEnv stays alive.
class DictionarySurfaces final : public SurfaceLookup {
 public:
  explicit DictionarySurfaces(const MorphemeDictionary& dic);

  std::string_view surface(MorphemeId id) const override;

 private:
  const MorphemeDictionary* dic_;
};

}  // namespace ime
}  // namespace jumanpp
```

## §4 Implementation algorithm (GREEN delegate's contract)

`src/decoder/adapters.cpp`, exactly this behavior and nothing else:

- `ProductionScorer::ProductionScorer(rnn, dic)` — store both addresses.
- `initialState()` — `return rnn_->initialState();`
- `finish(from)` — `return rnn_->finish(from);`
- `step(from, morpheme)`:
  1. `const Morpheme& m = dic_->at(morpheme);`
  2. `RnnStepInput in;`
     `in.rnnId = m.rnnId;`
     `in.numCodepoints = static_cast<uint32_t>(normalize(readingView(morpheme)).size());`
     where `readingView` = `dic_->reading(morpheme)` converted via
     `(sp.data(), sp.size())`.
  3. `return rnn_->step(from, in);`
- `DictionarySurfaces::surface(id)` — `sp = dic_->surface(id);`
  `return std::string_view(sp.data(), sp.size());`
- No bounds checks beyond `at()`; no caching; no logging.

Honest stubs (lead skeleton, pre-RED): constructors store; all three
scorer methods return default values (`RnnState{}`,
`RnnStepResult{}`, `0.0f`); `surface()` returns `""`.

## §5 Ground truth (all self-provenancing — NO hardcoded ids or counts)

- Fixture (`SharedFixture`, lazy static, score_compat pattern minus exec):
  `env.loadModel(JUMANPP_IME_TEST_MODEL)` → `MorphemeDictionary::load` →
  `RnnScorer::load` → `buildVocabMap(&dic, &stats)` →
  `ReadingIndex::build`. Each stage gates the next; per-case
  `REQUIRE(fixture.ok())` keeps failures diagnostic (established Unit-5
  RED pattern).
- Record classes picked PROGRAMMATICALLY in each case (or in the
  fixture):
  - `firstKnownHit` = first idx with `at(idx).rnnId != scorer.unkId()`;
  - `firstKnownMiss` = first idx with `at(idx).rnnId == scorer.unkId()`
    AND `normalize(reading(idx)).size() > 0`.
  `REQUIRE`s on the stats back their existence: `stats.total ==
  dic.size()`, `stats.knownHits > 0`, `stats.knownMisses > 0`
  (probe9: 447,214 / 1,331,478).
- Smoke inputs (§17.4): `きょうはいしゃにいく`, `はし` (homophone-rich,
  7 records), `ほんをよんだ`. The test computes `normalize(input)` itself;
  never hand-count codepoints (standing lesson).
- No-match probe input: a non-Japanese codepoint run that starts no
  dictionary reading (Unit-8 §5 used the U+0660-class probe `U"۶۶۶"`;
  reuse that or any equivalent — verify by `index.exactSearch`-style
  reasoning, NOT by hand).
- The decoder's own Unit-9 contract governs decode() shapes:
  empty input → exactly 1 candidate; no-match → `{}`.

## §6 Test matrix (RED delegate authors these, `tests/adapters_test.cpp`)

All equality on floats/`RnnState` is exact `==` (no Approx, §2.3 contract).
A `checkCandidateStructure(candidate, u32input)` helper asserts, for every
decode result: morphemes nonempty (nonempty inputs only); per-morpheme
`normalize(reading)` concatenated == input (§17.4 auto-verify);
`candidate.surface` == concatenated `dic.surface(id)` bytes; all surfaces
within one result DISTINCT (§10.3 keep-best-per-surface);
`std::isfinite(score) && std::isfinite(rnn_score)`.

- **C1 fixture integrity**: `REQUIRE(ok())`; stats sanity per §5.
- **C2 initialState delegation**: adapter `initialState() ==`
  `scorer.initialState()` (hidden vector `==`, `lastId ==`).
- **C3 step delegation, known-hit record**: from BOS state;
  `adapter.step(from, firstKnownHit)` == direct
  `scorer.step(from, {m.rnnId, len})` — score and state bitwise, where
  `len = normalize(reading(firstKnownHit)).size()` computed IN the test.
- **C4 step delegation, known-miss record** (unk-exception path,
  exercises `numCodepoints`): same shape with the first known-miss
  record whose normalized READING and SURFACE differ in codepoint count
  (lead-audit strengthening, §9 record 4): `REQUIRE(len > 0)`,
  `m.rnnId == scorer.unkId()`, and `REQUIRE(len != surfaceLen)` — a
  surface-length-wired adapter scores such records differently through
  the unk-exception penalty (252,860 live records; probe
  docs/phase3/probes/probe_misslen.cpp).
- **C5 step delegation, mid-chain state**: `from2 = direct
  step(BOS, firstKnownHit).state`; then adapter `step(from2,
  firstKnownMiss)` == direct `step(from2, {...})`. Covers `lastId != 0`
  context.
- **C6 finish delegation**: `adapter.finish(s) == scorer.finish(s)` for
  `s` = BOS state and `s` = the mid-chain state.
- **C7 surface view**: for `{firstKnownHit, firstKnownMiss}`:
  `DictionarySurfaces::surface(idx)` content-equals `dic.surface(idx)`
  bytes and is nonempty.
- **C8 empty-input conversion (live chain)**: `normalize("")` →
  `ExactReadingConstraint(index, {})` → `decode` (defaults) → exactly 1
  candidate, `surface == ""`, `morphemes` empty. (No score pin.)
- **C9 live smoke `きょうはいしゃにいく`**: defaults (beam 64, nbest 10);
  `REQUIRE(result.size() >= 1)`; every candidate passes
  `checkCandidateStructure`.
- **C10 live smoke `はし`**: same; additionally `result.size() <= 10`.
- **C11 live smoke `ほんをよんだ`**: same structural assertions.
- **C12 no-match input**: the §5 no-match probe → `decode` returns `{}`.

## §7 Predicted RED (against lead's honest stubs)

- PASS (vacuous vs stubs): C1 (fixture is real), C8 (decode's
  empty-input contract needs no scorer output), C12 (no-match → `{}` is
  the decoder/index path).
- FAIL: C2 (empty `RnnState` vs 96 floats), C3, C4, C5 (score 0/empty
  state vs real), C6 (0.0f vs real), C7 (`""` vs bytes), C9, C10, C11
  (decode proceeds over the real constraint+index with stub scores, but
  `candidate.surface` concatenates stub `""` views → surface/unique
  assertions fail).
- Expected shape: **12 cases | 3 passed | 9 failed, exit 9**.
  A materially different shape = STOP and report (standing rule).

## §8 Out of scope (do not touch)

- Memoization/precomputation of `numCodepoints` or state sharing
  (deferred measured unit, §2.2).
- §11 unknown-morpheme generation (C-4 open; adapters only SCORE).
- Linear scorer (Phase 5), `ConversionEngine`/CLI (Phase 4 §13/§14).
- Any edit outside `tests/adapters_test.cpp` (+ its notes file) for RED;
  outside `src/decoder/adapters.cpp` for GREEN.

## §9 Correction record

(append here if RED/GREEN reveals a plan error — established pattern)

- **(1) No-match probe glyph (RED delegate report, 2026-12-10)**: §5
  drafted the no-match probe as `U"۶۶۶"` (U+06F6) while calling it the
  "U+0660-class probe" — visual-conflation authoring error. The
  delegate used the escape form `U"\u0660\u0660\u0660"` plus a live
  `commonPrefixSearch(...).empty()` gate, making the case
  self-provenancing regardless of the glyph confusion. Plan text stands
  corrected by this record; no test change needed.
- **(2) C8 vacuity rationale (RED delegate report)**: §7 said the
  empty-input decode "needs no scorer output" — wrong: `decode()` DOES
  call `initialState()` and `finish()` (beam_decoder.cpp:98,154). C8
  still passes vs the stubs because no score is pinned and `0.0f` is
  finite. Predicted outcome stands; rationale corrected here.
- **(3) C7 "nonempty" (RED delegate report)**: re-asserts a fixture
  property (enumeration skips empty surfaces, morphemes.cpp:61) rather
  than adapter behavior. Kept deliberately as a cheap documented
  guard.
- **(4) C4 strengthened (lead audit, 2026-12-10)**: as drafted, C4's
  `firstKnownMiss` (とれる: surface = reading = 3 cps) could not
  distinguish reading-length from surface-length wiring. Live probe
  (docs/phase3/probes/probe_misslen.cpp): 252,860 known-miss records
  differ in surface/reading cp counts; the first is 強じんだ (4 cps) /
  きょうじんだ (6 cps). C4 now selects the first such record
  (`firstDivergentMiss`) and `REQUIRE`s the divergence; §6 amended.
  RED shape re-observed UNCHANGED (12 | 3 | 9) after the strengthening.
