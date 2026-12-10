# IMPLPLAN-11 — Unknown-word fallback (§11) + unknown penalty via S_local

Binding plan for TDD unit 11 (Phase 3). Design refs: §11 (verbatim requirements
below), §3 (S_local is the surface-choice/unknown-handling term; additional
scores zero EXCEPT unknown handling), §8 (Transition.penalty stays 0.0 —
reserved for §16 constraints, per Unit 8's note), §10.2 (constraint = sole
transition source), §23 (new input modes = new Constraint classes; scoring
params stay in scoring components), §13 (Candidate fields), §14 (never pin
rankings), §17.2 (values gated — no score pins here).

§11 verbatim requirements (design.md §11, quoted):
- 辞書に存在しない入力に対しても変換結果を返せるようにする。
- 初期実装では、入力仮名をそのまま表層形とするフォールバック形態素を生成する
  (surface = input_fragment; reading = input_fragment; is_unknown = true)。
- 最低限、任意の入力位置から一文字を消費するフォールバック遷移を生成できること。
- 必要に応じて連続する仮名文字列を一つの未知語として扱う遷移も追加する。
- 未知語の RNN スコアには既存モデルの未知語処理を使用する。
- 辞書語よりも未知語が過度に優先されないよう、設定可能なペナルティを導入する。
- 未知語ペナルティは辞書語のスコア分布を調査した後に決定すること。

C-4 ruling (CONSULTATION.md Resolved): composite Constraint class; NO decoder
interface change; penalty = per-morpheme S_local on the adapter's unknown path.

## §1 Objective

Make conversion return results for inputs the dictionary cannot cover, per §11:

1. `UnknownMorphemeGenerator` — per-input fragment table + the 1-cp fallback
   transition rule (the mandated minimum).
2. `ExactReadingWithFallbackConstraint` — composite Constraint:
   `ExactReadingConstraint`'s dictionary transitions ∪ generator fallback
   transitions; sole transition source, decoder untouched.
3. Adapter extension — unknown id path in `ProductionScorer`
   (stock unknown scoring via `resolveUnknownId` + exception; local score
   −penalty) and `DictionarySurfaces` (fragment views).
4. Decoder local-slot wiring — `RnnStepResult.local_score` (additive field)
   flows through Unit 9's pre-designed γ·local op-order slot into
   `Candidate.local_score`.
5. Unknown penalty: configurable, default 3.0 from the live score
   distribution probe (§5).

## §2 Settled decisions and judgment calls

1. **Synthetic id space**: `MorphemeId` in [dic.size(), dic.size()+input.size())
   = unknown fragments; base = `dic.size()`. The generator is constructed with
   the base so its transitions carry global ids; the adapters hold `dic` and
   branch by `id < dic->size()`. No dictionary mutation; no Morpheme structs
   synthesized (adapters branch on the id space; §6.1 records stay frozen).
2. **Penalty = S_local, not Transition.penalty** (design-verbatim): §3 names
   未知語処理 as the local-score term; §3 note: additional scores are zero
   EXCEPT unknown handling. The fallback transitions carry `penalty = 0.0f`;
   `ProductionScorer`'s unknown path returns `local_score = -unknownPenalty`.
   γ scales it (default 1.0) and `Candidate.local_score` reports it (§14
   output observability). §8's Transition.penalty remains §16's.
3. **Where the penalty is configured**: `ProductionScorer` constructor
   parameter `unknownPenalty` (default 3.0f). A scoring parameter belongs to
   the scoring component (§23); §13's ConversionOptions stays unamended for
   now — Phase 4's engine maps CLI/config to component construction.
   Pinning a constructor DEFAULT (3.0f) in tests is API-contract testing,
   not a score pin (§17.2 does not gate configuration defaults).
4. **Unknown scoring is stock-identical**: `rnnId = rnn_->resolveUnknownId(
   fragment)` at score time (on this model always unkId — probe6/7; key
   faithfulness is correctness-by-construction), `numCodepoints` = fragment
   codepoint count; the exception + state-advance path is Unit 6's, untouched.
5. **1-cp fallback from EVERY position** (< input length): §11 任意の入力位置.
   Availability everywhere; beam pruning handles the added branching. The
   input end emits NO fallback (accepting stays exact's end-only).
6. **Kana-run single-unknown transitions DEFERRED** (§11's 必要に応じて =
   optional): the 1-cp minimum already guarantees coverage; 1-cp chains
   concatenate to the same surface (dedup keeps the best); multi-cp unknowns
   differ only in segmentation/score aggregation. Revisit at §18 evaluation
   if ranking shows harm. The generator's table stores per-fragment cp counts
   so multi-cp fragments later need no adapter changes.
7. **Union order is documented**: composite `expand()` = dictionary
   transitions first, fallback last. The decoder is order-agnostic by
   construction except deterministic tie-cuts (Unit-9 worseFirst) —
   dictionary-first is the sensible stable order.
8. **Existing tests unaffected**: adapters constructed without the new
   optional arguments keep dictionary-only behavior (nullptr/0 semantics);
   `RnnStepResult.local_score` defaults 0.0f so Unit-9 fakes and cases stay
   green; the pure `ExactReadingConstraint` and `adapters_test` C12 ({}) are
   untouched semantics.
9. **Decoder edit is wiring-only**: `beam_decoder.cpp` currently hardcodes
   linear/local as 0.0f (Unit-9 REFACTOR note: "the documented §10.1 Phase-5
   placeholder shape"). This unit wires ONLY the γ·res.local_score slot and
   `Candidate.local_score` accumulation; linear stays 0.0f; the §2.3 op order
   is unchanged: total' = ((hyp.total + α·res.score) + β·linear) + γ·local −
   tr.penalty. Existing decoder cases (local 0) must stay green unchanged.

## §3 Public headers (skeleton verbatim)

`include/jumanpp_ime/unknown.h` (NEW):

```cpp
// Unit 11 (Phase 3): §11 unknown-word fallback. IMPLPLAN-11 §3.
// C-4 ruling: composite constraint = sole transition source; the generator
// is the per-input fragment table + 1-cp transition rule (§11 minimum).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "util/string_piece.h"

#include "jumanpp_ime/constraint.h"

namespace jumanpp {
namespace ime {

// Per-input fallback morpheme table. Fragments are 1-codepoint slices of
// the normalized input (§11 minimum): surface = reading = the fragment,
// is_unknown. Id space: [baseId, baseId + fragmentCount()) — the caller
// passes baseId = dictionary size; ids are global MorphemeIds.
// Kana-run multi-cp fragments (§11 optional) are deferred (IMPLPLAN-11 §2.6).
class UnknownMorphemeGenerator {
 public:
  UnknownMorphemeGenerator(std::u32string input, uint32_t baseId);

  size_t fragmentCount() const;             // == input length
  uint32_t baseId() const;                 // id of fragment 0
  StringPiece fragment(size_t idx) const;   // UTF-8 bytes, stable storage
  uint32_t fragmentCodepoints(size_t idx) const;  // 1 (until §2.6 extension)
  size_t inputLength() const;

  // §11: a fallback transition consuming one character from `state`'s
  // position; none at the input end. penalty = 0.0f (the unknown penalty is
  // the adapter's local score, IMPLPLAN-11 §2.2).
  std::vector<Transition> expand(const ConstraintState& state) const;

 private:
  std::u32string input_;
  uint32_t baseId_;
  std::vector<std::string> fragmentUtf8_;  // stable storage for views
};

// §11 input mode: exact dictionary readings ∪ unknown fallback, as ONE
// Constraint (§23: new input modes = new Constraint classes). Dictionary
// transitions first, fallback last (IMPLPLAN-11 §2.7). accepting and
// inputLength delegate to the exact part (end position only).
class ExactReadingWithFallbackConstraint final : public Constraint {
 public:
  ExactReadingWithFallbackConstraint(
      const ReadingIndex& index, std::u32string input,
      const UnknownMorphemeGenerator& fallback);

  ConstraintState initial() const override;
  std::vector<Transition> expand(const ConstraintState& state) const override;
  bool accepting(const ConstraintState& state) const override;
  size_t inputLength() const override;

 private:
  ExactReadingConstraint exact_;  // owned: pure §8 dictionary transitions
  const UnknownMorphemeGenerator* fallback_;
};

}  // namespace ime
}  // namespace jumanpp
```

`include/jumanpp_ime/rnn_scorer.h` (AMENDMENT — additive field):

```cpp
struct RnnStepResult {
  float score = 0.0f;
  RnnState state;
  float local_score = 0.0f;  // §11 wiring: per-morpheme S_local (γ-scaled by
                             // the decoder; dictionary path keeps 0.0f)
};
```

`include/jumanpp_ime/adapters.h` (AMENDMENT — extended constructors; both new
parameters optional so all existing constructions are unchanged):

```cpp
class ProductionScorer final : public DecoderScorer {
 public:
  // unknowns: fallback fragment table (synthetic ids >= dic.size());
  // nullptr = dictionary-only mode. unknownPenalty: §11 configurable
  // penalty, subtracted as S_local per unknown morpheme (§2.2); default
  // 3.0f from the live score-distribution probe (IMPLPLAN-11 §5).
  ProductionScorer(const RnnScorer& rnn, const MorphemeDictionary& dic,
                   const UnknownMorphemeGenerator* unknowns = nullptr,
                   float unknownPenalty = 3.0f);
  ...  // interface unchanged
};

class DictionarySurfaces final : public SurfaceLookup {
 public:
  explicit DictionarySurfaces(const MorphemeDictionary& dic,
                              const UnknownMorphemeGenerator* unknowns = nullptr);
  ...  // interface unchanged
};
```

## §4 Implementation algorithm (GREEN delegate's contract)

`src/constraint/unknown.cpp` (NEW):

- `UnknownMorphemeGenerator` ctor: store input + base; build
  `fragmentUtf8_` = `toUtf8(input.substr(i, 1))` per position.
- `fragmentCount()` = input size; `fragmentCodepoints(idx)` = 1.
- `fragment(idx)` = StringPiece over `fragmentUtf8_[idx]`.
- `expand(state)`: `pos = state.value`; if `pos >= input_.size()` → `{}`;
  else one `Transition{baseId_ + pos, ConstraintState{pos + 1}, 0.0f}`.
- Composite ctor: `exact_(index, input)`, store `&fallback`.
- `initial()/accepting()/inputLength()`: delegate to `exact_`.
- `expand(state)`: `auto trs = exact_.expand(state);` append
  `fallback_->expand(state)` entries; return (dictionary-first, §2.7).

`src/decoder/adapters.cpp` (AMEND):

- `ProductionScorer::step`: `id < dic_->size()` → existing dictionary path
  (unchanged) with `local_score = 0.0f`; else `idx = id - dic_->size()`:
  `fragment = unknowns_->fragment(idx)`, `in.rnnId = static_cast<uint32_t>(
  rnn_->resolveUnknownId(fragment))`, `in.numCodepoints =
  unknowns_->fragmentCodepoints(idx)`, `result = rnn_->step(from, in)`,
  `result.local_score = -unknownPenalty_`.
  Precondition (frozen caller contract): unknown ids arrive only from a
  composite built with THIS generator.
- `DictionarySurfaces::surface`: `id < dic_->size()` → existing path; else
  fragment view via `(sp.data(), sp.size())`.
- Stores the new members; nullptr generator + synthetic id = caller-contract
  violation (asserted by the branch, not checked).

`src/decoder/beam_decoder.cpp` (AMEND — wiring only, §2.9):

- Replace the hardcoded `γ·local = 0.0f` with `options.local_weight *
  res.local_score` in the EXACT §2.3 op-order position; accumulate
  `Candidate.local_score` = Σ per-morpheme `res.local_score` (EOS adds
  nothing). Linear slot stays hardcoded 0.0f (Phase 5).

Honest stubs (lead skeleton, pre-RED): new classes compile with inert
bodies (generator table empty, `expand` → `{}`, composite delegates to
`exact_` only); adapters accept-and-ignore the new ctor args, unknown path
returns defaults; decoder unchanged (the wiring edit is GREEN work).

## §5 Ground truth (self-provenancing — NO hardcoded ids/scores/counts)

- Score-distribution probe (persisted:
  `docs/phase3/probes/probe_unkdist.cpp` + `_run.log`): over the 7 §17.4
  inputs, n=1845 dictionary step scores from BOS (min −18.12, p10 −12.71,
  p25 −10.81, p50 −9.15, p75 −7.15, p90 −6.08, max −1.99); 1-cp unknown
  exception −6.4048 (live-computed). Interpretation: unpenalized unknowns
  sit ABOVE the typical dictionary step → §11's 過度に優先 concern is real.
  Default 3.0f: 1-cp unknown ≈ −9.40 effective — below the dic median band;
  whole-span unknown chains (one step per cp) lose to any reasonable dic
  parse; availability when no dic parse exists is untouched. The probe is
  directional (BOS + one mid-chain context); the knob (設定可能) is the
  design's tuning mechanism.
- Live-gated input classes (constructed in-test, never assumed):
  - **unknown-only**: pure `ExactReadingConstraint` decode returns `{}`
    FIRST (coverage gate), then the fallback decode asserts structure.
  - **mixed**: construct as dic-covered prefix + unknown-only suffix,
    each half verified live (prefix: pure decode ≥1; suffix: pure decode
    {}), e.g. from §17.4 words; never hand-assert coverage.
  - **fully-covered**: e.g. はし (pure decode ≥1 verified live).
- Fragment readings for structural checks come from the GENERATOR table
  (synthetic ids never touch `MorphemeDictionary` accessors): a
  `checkUnknownCandidate` helper branches on `id < dic.size()` to build the
  readings concat (§17.4 auto-verify).
- The decoder's contracts (empty → 1 candidate; no-match pure → {}) are
  Unit-9's, re-verified through the composite here.

## §6 Test matrix

`tests/unknown_test.cpp` (NEW, live fixture = adapters_test pattern + the
generator/composite/penalty pieces). `tests/decoder_test.cpp` (AMEND —
additive fake-local cases only; the local-slot wiring changes decoder
behavior, so coverage lives with the decoder's own fakes).

- **U-C1 fixture + generator table**: fixture ok; for a live-gated
  unknown-only input: `fragmentCount() == input.size()`, every
  `fragmentCodepoints == 1`, `fragment(i)` nonempty; `baseId() ==
  dict.size()`.
- **U-C2 generator expand**: at `i < len` exactly one transition
  `{base+i, i+1, 0.0f}`; at `len` → `{}` (penalty 0.0 per §2.2 — assert it).
- **U-C3 composite expand union**: at a live-covered position (prefix of a
  §17.4 input): dictionary matches present AND exactly one fallback
  transition, fallback LAST; at a live-uncovered position: exactly one
  (the fallback); `accepting`/`inputLength` delegate to exact (end-only).
- **U-C4 adapter unknown delegation** (no pins): `adapter.step(bos,
  base+i) == scorer.step(bos, {resolveUnknownId(fragment), 1})` bitwise
  score/state, and `local_score == -P` for the constructed P; a dictionary
  id from the same call returns `local_score == 0.0f`.
- **U-C5 adapter unknown surface**: `surfaces(base+i)` content-equals
  generator fragment bytes; dictionary ids unchanged.
- **U-C6 unknown-only conversion** (live-gated): fallback decode ≥1
  candidate; EVERY candidate: `morphemes.size() == input.size()` (1-cp
  rule), all ids ≥ base, readings-concat == input (generator fragments),
  `surface == toUtf8(input)`, `local_score == -P * input.size()`,
  finite scores, distinct surfaces.
- **U-C7 mixed conversion** (live-gated halves): ≥1 candidate; per
  candidate readings-concat == input (branching helper); ≥1 candidate
  contains BOTH id kinds? — NO (would pin ranking); just structure.
- **U-C8 penalty effect, extreme** (fully-covered input, P = 1e6f):
  top-1 candidate's morphemes are ALL < dic.size() (structural property
  induced by an extreme setting — Unit-9 beam-trap pattern; not a ranking
  pin of realistic settings).
- **U-C9 penalty zero still converts** (same input, P = 0.0f): ≥1
  candidate, structure intact (contract only, no ranking assertion).
- **U-C10 penalty default**: `ProductionScorer(rnn, dic)` has
  `unknownPenalty == 3.0f` — exposed via a constructor-echo accessor
  `unknownPenalty()` on ProductionScorer (default-value contract, §2.3).
- **U-C11 empty input via composite**: exactly 1 empty candidate,
  `local_score == 0.0f`.
- **U-C12 pure-mode regression**: 2-arg adapters + pure exact constraint on
  a covered input decode ≥1 (dictionary-only path intact).
- **D-C15/D-C16 (decoder_test.cpp additions)**: fake scorer returning
  `local_score = 1.0f` per step: (a) `Candidate.local_score` == steps ×
  1.0f and total reflects `γ·local` with γ=2 exactly (§2.3 op order,
  literal expressions); (b) γ=0 nullifies local (total without it) —
  both via the existing fake families; existing 14 cases unchanged.

## §7 Predicted RED (against lead's honest stubs)

`ime_unknown_test` (12 cases): FAIL U-C1 (empty table), U-C2, U-C3 (no
fallback in union), U-C4 (default vs real), U-C5 ("" vs fragment bytes),
U-C6, U-C7 (no fallback → no/short candidates), U-C8 — on its
`fallbackAvailable` witness (the stub emits NO fallback transitions, so
no unknown id can reach the decoder; the bare top-1 assertion would pass
vacuously. The witness REQUIREs the composite's initial expansion offers
a fallback transition, making the property meaningfully tested at GREEN);
PASS vacuously U-C9 (covered input, no fallback needed), U-C10 (the 3.0f
default lives in the HEADER signature, which the skeleton stores
faithfully — value-contract pin, vacuous at RED), U-C11 (empty contract
via stub composite = exact behavior), U-C12 (pure path real).
→ **12 | 4 | 8**; exit = Catch2's failed-ASSERTION count, 9 (U-C5
carries two failing assertions).
`ime_decoder_test`: existing 14 PASS; the 2 NEW fake-local cases FAIL
(decoder hardcodes local 0 → totals/local_score wrong) → **16 | 14 | 2**;
exit 3 (D-C15 carries two failing assertions).
A materially different CASE shape = STOP and report (standing rule).

## §8 Out of scope (do not touch)

- Kana-run multi-cp unknown transitions (deferred, §2.6).
- Transition.penalty usage (§16's; stays 0.0f everywhere here).
- Linear slot wiring (Phase 5), CLI/engine (Phase 4), §16 constraints.
- ConversionOptions amendment (penalty is a component ctor param, §2.3).
- Any edit to `src/decoder/beam_decoder.cpp` beyond the §4 local wiring.

## §9 Correction record

(append here if RED/GREEN reveals a plan error — established pattern)

- **(1) §7 exit-code arithmetic (RED delegate report, 2026-12-10)**: §7's
  "exit 8" assumed one failed assertion per failing case; Catch2 v2 exits
  with the failed-ASSERTION count. Observed: ime_unknown_test exit 9
  (U-C5 fails on content + non-empty guard), ime_decoder_test exit 3
  (D-C15 fails on local_score + score). Case-level shapes matched §7
  exactly. §7 amended (case shape + assertion-count exits).
- **(2) §7 U-C8 RED rationale unachievable (RED delegate report)**: the
  stub emits NO fallback transitions, so no unknown id reaches the
  decoder — the bare "top-1 all-dictionary" assertion would pass
  vacuously. Delegate repair (accepted): a `fallbackAvailable` witness
  REQUIREs the composite's initial expansion offers a fallback
  transition; U-C8 fails on the witness at RED and meaningfully tests
  the penalty-effect property at GREEN. §7 amended.
- **(3) §6 D-C16 wording (RED delegate report)**: §6 did not state
  whether `Candidate.local_score` accumulates at γ=0. §4 defines the
  accumulation as the RAW per-step sum (γ-independent; γ applies only in
  the total). D-C16 asserts the raw accumulation; §4 governs.
- **(4) §5 mixed gate strengthened (RED delegate report)**: beyond the
  per-half live gates, the suite live-verifies `pureDecode(mixed).empty()`
  so "fallback is actually required" is a live fact and U-C7's stub
  failure is deterministic rather than incidental.
