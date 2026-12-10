# IMPLPLAN-9 — Beam decoder over input positions (design §10) — Phase 3, Unit 9

Authoritative plan for this TDD unit. Test file: `tests/decoder_test.cpp`
(+ test-only helper `tests/exhaustive_decoder.hpp`). Implementation:
`src/decoder/beam_decoder.cpp`. Header: `include/jumanpp_ime/decoder.h`.
CMake target: `ime_decoder_test`.

Design verbatim requirements covered by this unit:
- §10.1 `Hypothesis {constraint_state, rnn_state handle, linear_state,
  total/rnn/linear/local scores, parent HypothesisId, last_morpheme}` —
  internal search record; sequences reconstructed via BACKPOINTERS, never
  full-sequence copies.
- §10.2 beam search PER INPUT POSITION (§10.3 explicitly rejects
  morpheme-count beams): `beams = create_beams(len(input)+1)`;
  `beams[0].insert(initial_hypothesis())`; per position i: take that
  position's hypotheses, `transitions = constraint.expand(state)`;
  per (hyp, tr): step, score, insert into `beams[tr.next_state]`; completed
  = final-position hypotheses with EOS added; `unique_surface_top_k`.
- §10.2: "各位置のビームを有界優先度キュー等によって管理し、保持する仮説数を
  制限する" — bounded per-position beams.
- §10.3: beam_width=64, nbest=10 defaults; identical surface from different
  segmentations → keep highest-scoring sequence as representative; starved
  nbest → attempt widening the internal candidate count; results are
  APPROXIMATE, no exact-N-best API guarantee.
- §13 types `ConversionOptions{beam_width=64, nbest=10, rnn_weight=1.0f,
  linear_weight=0.0f, local_weight=1.0f}` and `Candidate{surface,
  morphemes, score, rnn_score, linear_score, local_score}` introduced here
  (the §13 engine in Phase 4 reuses them).
- §17.3: exhaustive reference decoder over a SMALL ARTIFICIAL dictionary
  and ARTIFICIAL LM; at sufficient beam width the beam decoder's result
  must equal the exhaustive result. Delivered as the test helper
  `tests/exhaustive_decoder.hpp` + fake-based cases (C12/C13).

## §2 Settled decisions

1. **Decoder-facing seams** (required by §17.3's artificial LM/dictionary):
   `DecoderScorer` (abstract: `initialState`, `step(const RnnState&,
   MorphemeId)`, `finish`) and `SurfaceLookup` (abstract: `surface(
   MorphemeId) -> std::string_view`). `RnnState`/`RnnStepResult` are reused
   from §9's public types (opaque state payload; fakes may key on
   `lastId`). Production adapters wrapping `RnnScorer` +
   `MorphemeDictionary` are **Unit 10** — deliberately NOT in this unit, so
   this unit's tests run entirely on fakes (fast, deterministic, no model
   load).
2. **`Constraint::inputLength()` becomes a base-class pure virtual**
   (narrow amendment to Unit 8, same pattern as IMPLPLAN-2 §9): the
   decoder's beam array is sized from the constraint's position domain
   (`beams = create_beams(len(input)+1)`). ExactReadingConstraint already
   implements it; only `constraint.h` changes (add pure virtual; mark the
   existing method `override`). §16 constraints will document their own
   position-domain semantics there.
3. **Scoring formula, fixed evaluation order** (§10.2 pseudocode + float
   determinism): per step
   `total' = ((hyp.total + α*res.score) + β*linear) + γ*local - tr.penalty`
   evaluated left-to-right; `linear = local = 0.0f` constants in this unit
   (no linear/local scorer exists yet — Phase 5 wires §12, §3 keeps
   S_local ≈ 0; adding 0.0f is float-exact). Completion adds
   `α * finish(state)` AFTER the last step. `rnn_score` accumulates
   `hyp.rnn + res.score` left-to-right. Tests compute expectations with
   the SAME op order → bitwise-comparable.
4. **EOS is α-weighted** (judgment call, documented): the §10.2 pseudocode
   shows `finish_score(hyp)` unweighted, but EOS is an RNN score and stock
   weights every lattice RNN score (incl. EOS) by rnnWeight (§17.2
   compat); also "終端位置については EOS スコアを含めて順位付けする".
   Settled: `total += α * finish`. No external contract contradicts this.
5. **`Candidate.rnn_score` = Σ per-morpheme raw RNN scores, EXCLUDING
   EOS**; `Candidate.score` = final ranked total (incl. α·EOS);
   `linear_score = local_score = 0.0f` until Phase 5 / §11 wiring.
6. **Beams = `std::vector<BoundedBeam>` indexed by position 0..N** where
   N = `constraint.inputLength()`. Design §10.2 binds this decoder to the
   exact-match constraint, whose states ARE positions (§8). Insert index =
   `tr.next_state.value`; a state value outside (0, N] is defensively
   skipped. All hypotheses in `beams[pos]` share one `constraint_state`
   (they were inserted with it); `expand` is called ONCE per non-empty
   position using that state (matches the pseudocode's
   `transitions = constraint.expand(i)`).
7. **Bounded beam = min-heap on running `total_score`** (`std::vector` +
   `push_heap`/`pop_heap` with a worse-total comparator; when size exceeds
   width, pop the WORST). Pruning during search uses running totals (EOS
   enters only at completion ranking, per design).
8. **State/hypothesis pools per decode call**: `Hypothesis` stores a
   `RnnStateHandle` (u32 index into a local `std::vector<RnnState>` pool)
   and a `HypothesisId` parent (u32 index into a local hypothesis pool).
   Cheap copies; backpointer reconstruction per §10.1. `linear_state` is
   kept as an empty placeholder struct (§10.1-mandated field; Phase 5
   replaces it — `Hypothesis` is .cpp-internal).
9. **Completion**: drain `beams[N]`, keep only hypotheses with
   `constraint.accepting(hyp.constraint_state)` (§8), add α·EOS.
10. **Dedup + ordering (deterministic)**: sort completed by
    (total DESC, morpheme-sequence lexicographic ASC) — the tie-break
    makes keep-best and test outcomes deterministic under float ties;
    then keep the FIRST occurrence per surface string (best total since
    sorted), stop at `nbest`. Surfaces are concatenated per-morpheme
    lookups.
11. **Widen-on-starvation** (§10.3 "内部候補数の拡大を試みる"): if unique
    candidates < nbest after dedup, rerun the whole search with
    width ×= 2, up to cap = 8 × initial beam_width. Widen stops early on
    success (unique ≥ nbest). Bounded, cheap on short inputs; a universe
    with genuinely few completions simply exhausts the cap and returns
    what exists (approximate per design).
12. **Empty input** (inputLength 0): the initial hypothesis is already at
    the accepting position → exactly ONE candidate (empty surface, no
    morphemes, score = α·finish(BOS)). This is the §10.2 pseudocode taken
    literally (`completed` = beams[0] = {initial}).
13. **Unreachable input** (no transitions anywhere): beams beyond 0 stay
    empty → `decode` returns `{}`. No crash, no candidates. (§11 unknown
    transitions fix this case in a later unit.)
14. **Transition order / drain order unspecified** — results never depend
    on it (sorting + dedup make outcomes order-independent; tests avoid
    pruning-tie dependencies by giving fakes distinct scores wherever
    pruning decisions matter).
15. **§9 score/state sharing (memoization) is DEFERRED** to a measured
    optimization pass after Phase 3 (recorded as its own TASKS.md item;
    §9's requirement is enabled by the seam design but the beam first
    needs to exist and be measured — same deferral pattern as Unit 6's
    per-call vector allocation).
16. **`decode()` returns results, never errors**: no Status channel —
    no-match → `{}`; the constraint/scorer interfaces carry no Status.
17. **Reference decoder** (`tests/exhaustive_decoder.hpp`): DFS over
    `constraint.expand`, accumulates the SAME formula in the SAME order,
    adds α·EOS at accepting states, sorts/dedups identically (incl. the
    lex tie-break), returns top `nbest`. Precondition: acyclic states
    (§8 DAG). It is the §17.3 oracle and also backs C13's validity map.

## §3 API contract (final header — `include/jumanpp_ime/decoder.h`)

```cpp
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "jumanpp_ime/constraint.h"
#include "jumanpp_ime/rnn_scorer.h"  // RnnState, RnnStepResult

namespace jumanpp {
namespace ime {

// §13 conversion options. beam_width >= 1, nbest >= 0 are preconditions.
struct ConversionOptions {
  size_t beam_width = 64;
  size_t nbest = 10;
  float rnn_weight = 1.0f;     // alpha
  float linear_weight = 0.0f;  // beta  (Phase 5 wires the linear scorer)
  float local_weight = 1.0f;   // gamma (S_local ~ 0 in the MVP, design §3)
};

// §13 one conversion result.
struct Candidate {
  std::string surface;                // concatenated morpheme surfaces
  std::vector<MorphemeId> morphemes;  // backpointer-reconstructed ids
  float score = 0.0f;                 // final ranked total (EOS included)
  float rnn_score = 0.0f;             // sum of per-morpheme RNN scores
  float linear_score = 0.0f;          // 0.0 until Phase 5
  float local_score = 0.0f;           // 0.0 until §11 wiring
};

// The decoder's view of a morpheme-sequence scorer (§9 RnnScorer shape).
// Production adapter wraps RnnScorer + MorphemeDictionary (Unit 10);
// tests provide artificial LMs per §17.3. step() must be non-destructive
// (§9) — the decoder branches repeatedly from the same state.
class DecoderScorer {
 public:
  virtual ~DecoderScorer() = default;
  virtual RnnState initialState() const = 0;
  virtual RnnStepResult step(const RnnState& from, MorphemeId morpheme) const = 0;
  virtual float finish(const RnnState& from) const = 0;
};

// The decoder's view of per-morpheme surface lookup (dedup key +
// Candidate.surface materialization). Production adapter wraps
// MorphemeDictionary (Unit 10).
class SurfaceLookup {
 public:
  virtual ~SurfaceLookup() = default;
  virtual std::string_view surface(MorphemeId id) const = 0;
};

// §10.2 constrained beam decoder over INPUT POSITIONS. Scoped to the
// exact-reading constraint family (§8): constraint state values are input
// consumption positions in [0, inputLength()]. §16 constraints extend
// this decoder in later units.
class BeamDecoder {
 public:
  // Both references must outlive the decoder and every decode() call.
  BeamDecoder(const DecoderScorer& scorer, const SurfaceLookup& surfaces);

  // §10.2/§10.3. Approximate n-best — no exactness guarantee.
  // Empty input -> exactly one (empty) candidate; no-match -> {}.
  std::vector<Candidate> decode(const Constraint& constraint,
                                const ConversionOptions& options) const;

 private:
  const DecoderScorer* scorer_;
  const SurfaceLookup* surfaces_;
};

}  // namespace jumanpp
}  // namespace ime
}  // namespace jumanpp
```

`include/jumanpp_ime/constraint.h` amendment (lead-applied before
skeleton): `class Constraint` gains
`virtual size_t inputLength() const = 0;` and
`ExactReadingConstraint::inputLength()` gains `override` (implementation
unchanged — constraint.cpp already defines it).

## §4 Algorithm (GREEN reference)

```
decode(constraint, options):
  N = constraint.inputLength()
  width = options.beam_width; cap = 8 * width
  loop:                                   // widen loop (§2.11)
    result = runSearch(constraint, options, width)
    if result.unique >= options.nbest or width >= cap: return result.top(nbest)
    width *= 2

runSearch(constraint, options, width):
  beams = vector<N+1> of BoundedBeam(min-heap on running total, cap=width)
  hyps  = local vector<Hypothesis>; states = local vector<RnnState>
  h0: state = constraint.initial()
      rnn_handle = push(states, scorer.initialState())
      total = rnn = linear = local = 0.0f; parent = NONE; last = NONE
  beams[h0.state.value].push(h0)          // == beams[0] for §8 states
  for pos in 0 .. N-1:
    if beams[pos].empty(): continue
    trs = constraint.expand(hyps[beams[pos].any()].constraint_state)
    for hyp in drain(beams[pos]):          // all <= width, order unspecified
      for tr in trs:
        res = scorer.step(states[hyp.rnn_handle], tr.morpheme)
        linear = 0.0f; local = 0.0f       // §2.3; Phase 5 replaces
        total = ((hyp.total + alpha*res.score) + beta*linear)
                + gamma*local - tr.penalty
        if tr.next_state.value == 0 or tr.next_state.value > N: continue   // defensive (§2.6)
        nh: state=tr.next_state; rnn_handle=push(states,res.state)
            rnn=hyp.rnn+res.score; total/linear(=hyp.linear+0)/local as above
            parent=hyp.id; last=tr.morpheme
        beams[tr.next_state.value].push(nh) // bounded: pop worst past width
  completed = []
  for hyp in drain(beams[N]):
    if !constraint.accepting(hyp.constraint_state): continue      // §8
    completed.push({hyp, total=hyp.total + alpha*scorer.finish(states[hyp.rnn_handle])})
  sort completed by (total desc, morpheme-sequence lexicographic asc)  // §2.10
  dedup: walk sorted; keep first per surface (concat via surfaces_->surface);
         stop at nbest kept
  return kept
```

`tests/exhaustive_decoder.hpp` (§17.3 oracle; same formula/order/dedup):

```
exhaustiveDecode(constraint, scorer, surfaces, options) -> vector<Candidate>:
  all = []
  dfs(state, rnn, total, rnnScore, chain):
    if constraint.accepting(state):
      all.push({chain, total + alpha*scorer.finish(rnn), rnnScore})
    for tr in constraint.expand(state):
      res = scorer.step(rnn, tr.morpheme)
      dfs(tr.next_state, res.state,
          total + alpha*res.score - tr.penalty,   // same op order as beam §2.3
          rnnScore + res.score, chain + [tr.morpheme])
  sort/dedux/top-nbest exactly as the beam's completion stage (§2.10)
```

Note the dfs continues past accepting states (harmless: §8 states have no
outgoing transitions at input end).

## §5 Ground truth — CONSTRUCTED (no model, no probes)

This unit runs on fakes; every expected value is arithmetic over the
tables below. Two §5-lessons apply nonetheless: expectations are computed
from these tables via the §2.3 op order (never observed-then-hardcoded),
and no pin relies on unverified live-model behavior. Fake universe
conventions (materialized in `tests/decoder_test.cpp`):

- `FakeScorer : DecoderScorer` — `step(from, m)`:
  score = `pairScore[(from.lastId, m)]` if present else `stepScore[m]`
  else 0.0f; returned state = `{from.hidden (copy), (i32)m}`.
  `initialState()` = `{{}, 0}`. `finish(s)` = `finishScore[s.lastId]`
  else 0.0f. (History-keyed pair table exists so the beam trap in C4 is
  constructible — LMs are history-dependent by nature.)
- `FakeConstraint : Constraint` — `length`, `transitions:
  map<state-value, vector<Transition>>`, `acceptValue`;
  `initial()` = {0}; `expand` = map lookup else {}; `accepting(s)` =
  `s.value == acceptValue`; `inputLength()` = `length`.
- `FakeSurfaces : SurfaceLookup` — map id -> string.
- Expected totals are written in tests as explicit left-to-right
  expressions, e.g. `float exp = ((1.5f) + (-0.25f)) + 2.0f + (-0.5f);`
  mirroring §2.3 exactly → `==` comparisons (no Approx).

All numeric values below are chosen representable/simple; float sums of
them in the given orders are exact.

## §6 Test matrix (tests/decoder_test.cpp — 14 cases, all fake-based)

Default options per case unless stated: `beam_width=64, nbest=10,
rnn_weight=1.0f, linear_weight=0.0f, local_weight=1.0f`.

- **C1 empty input**: FakeConstraint length 0, no transitions, accept
  value 0. decode → EXACTLY 1 candidate: surface "", morphemes empty,
  score == 1.0f·finishScore[0] (test: `1.0f * fx.finish0`), rnn_score 0.
- **C2 single chain (formula + backpointers)**: length 3;
  T(0)={m1→1}, T(1)={m2→2}, T(2)={m3→3}; accept 3.
  stepScore m1=+1.5, m2=−0.25, m3=+2.0; finish(m3)=−0.5; surfaces
  m1="き", m2="ょう", m3="は" (any strings). Result: 1 candidate;
  morphemes == {m1,m2,m3} (ORDER — backpointer reconstruction);
  surface == "きょうは"; score == ((1.5f −0.25f) +2.0f) −0.5f;
  rnn_score == ((1.5f −0.25f) +2.0f); linear/local == 0.
- **C3 branch competition (same position, distinct surfaces)**: length 1;
  T(0)={mA→1 (id 7), mB→1 (id 8)}; step mA=+0.5, mB=+1.5; finish(7)=−0.7,
  finish(8)=−0.8; surfaces "あ"/"い". Result: 2 candidates ordered
  [B (total 0.7f), A (−0.2f)] — assert exact scores AND order.
- **C4 width-1 pruning + honest approximation (beam trap)**: length 2;
  T(0)={mA→1 (id 10, s=+5.0), mB→1 (id 11, s=+1.0)}; T(1)={mEnd→2 (id 12)};
  pairScore[(mA,mEnd)]=+0.2, pairScore[(mB,mEnd)]=+9.0; finish(12)=−0.6.
  Width 1, nbest 1: pos-1 beam keeps only mA → result 1 candidate == A-path
  (score == 5.0f+0.2f−0.6f; morphemes {mA,mEnd}) — the beam MISSES the
  global best by design (approximate §10.3). Width 8: 2 candidates, top ==
  B-path (score == 1.0f+9.0f−0.6f). Assert both decodes.
- **C5 dedup keep-best (same surface, different sequences)**: length 2;
  T(0)={mA→1 (s=+2.0), mB→1 (s=+1.0)}, surfaces(mA)=surfaces(mB)="か";
  T(1)={mEnd→2 (s=+0.1)}; finish flat 0. Result: EXACTLY 1 candidate;
  surface "か"+s(mEnd); morphemes == {mA, mEnd} (best sequence kept);
  score == 2.0f+0.1f.
- **C6 widen-on-starvation (§10.3)**: length 2; T(0)={mX1→2 (s=3.0,
  surface "S"), mX2→2 (s=2.9, surface "S"), mY→2 (s=1.0, surface "T")};
  accept 2; finish flat 0; options beam_width=2, nbest=2. Width 2 keeps
  the two "S" paths → unique=1 < 2 → widen ×2 → 3 completions → unique=2.
  Result: exactly 2 candidates ordered [S(3.0f), T(1.0f)]; morphemes of
  the S candidate == {mX1} (best of the dup pair).
- **C7 EOS decides ranking**: length 1; T(0)={mA→1 (id 7, s=+1.0), mB→1
  (id 8, s=+1.0)}; finish(7)=+0.3, finish(8)=−0.3. Equal running totals;
  result ordered [A (1.3f), B (0.7f)] — EOS breaks the tie.
- **C8 rnn_weight (α)**: C2 universe decoded with α=3.0f: score ==
  ((3.0f*1.5f + 3.0f*(−0.25f)) + 3.0f*2.0f) + 3.0f*(−0.5f) computed
  left-to-right in the test; rnn_score unchanged (raw sums);
  REQUIRE(result.size()==1) first (guards against a vacuous α-check).
- **C9 penalty (− tr.penalty)**: C2 universe but T(1)'s transition
  penalty=2.5f: score == C2's expected minus 2.5f at the same position in
  the op order; assert exact.
- **C10 long chain reconstruction**: length 6 single path m1..m6 (ids
  21..26), surfaces "あ","い","う","え","お","か", stepScore each +0.1f,
  finish(m6)=−0.3f. surface == "あいうえおか"; morphemes exact order
  21..26; rnn_score == accumulated six +0.1f steps in order; score ==
  that sum −0.3f.
- **C11 no-match**: length 3, transitions empty everywhere, accept 3.
  decode → EMPTY vector (nbest unsatisfiable; no crash).
- **C12 §17.3 beam == exhaustive at sufficient width**: branching
  universe: length 4; T(0)={a1→1 s1.0, a2→1 s0.8, a3→1 s0.5};
  T(1)={b1→2 s1.2, b2→2 s0.4}; T(2)={c1→3 s0.9, c2→3 s0.3};
  T(3)={d1→4 s0.7, d2→4 s1.1}; surfaces: d1 and d2 BOTH "終" (forces
  dedup work); others distinct; finish flat 0; 3·2·2·2 = 24 paths.
  beam_width=512, nbest=10: assert beam result == exhaustiveDecode result
  — same size, same surfaces in the same order, each morpheme sequence
  equal, each score bitwise equal.
- **C13 §17.3 validity under pruning (width 2)**: same universe,
  beam_width=2, nbest=10: for EVERY returned candidate, look its
  morpheme sequence up in exhaustiveDecode(nbest=1000)'s ranked list;
  REQUIRE found, score bitwise equal, surface equal. Also: all returned
  surfaces unique; size <= 10. (Beam may drop good paths; it must never
  return a mis-scored or invalid one. REQUIRE(result.size()>0) first so
  the case has RED power.)
- **C14 determinism / non-destructive stepping**: C2 universe, decode
  twice with identical options → both results size 1 and bitwise-equal
  (surface, morphemes, all four scores). REQUIRE(size==1) first.

## §7 RED protocol

Lead writes skeleton FIRST (all lead-owned, verified firsthand):
- `constraint.h` amendment (§3) + regression of ime_constraint_test
  (12/12 must hold — the amendment is behavior-neutral).
- `include/jumanpp_ime/decoder.h` (final per §3);
  `src/decoder/beam_decoder.cpp` honest stubs: ctor stores pointers;
  `decode()` → `{}` always (no crash paths);
  `tests/decoder_test.cpp` include shell only;
  `tests/exhaustive_decoder.hpp` NOT pre-written (delegate owns it as
  test-side helper per §4).
- CMake `ime_decoder_test`: test_main + decoder_test +
  src/decoder/beam_decoder.cpp ONLY (no constraint.cpp — no
  ExactReadingConstraint or jpp symbols are referenced; Constraint's
  virtuals are all inline/pure so the vtable is emitted per-TU). If
  skeleton verification hits undefined refs, add the missing minimal
  source/link and re-verify BEFORE delegation. No
  JUMANPP_IME_TEST_MODEL def (no model used).
- Skeleton verification: BUILD-OK, ime_decoder_test "No tests ran" exit 0,
  ctest 9/9 (units 1–8 unregressed).

Predicted honest RED vs stub (`decode` → {}):
- FAIL (13): C1 (0 ≠ 1), C2, C3, C4, C5, C6, C7, C8 (size REQUIRE), C9,
  C10, C12 (empty vs oracle), C13 (size REQUIRE), C14 (size REQUIRE).
- TRIVIAL PASS (documented): C11 ({} == expected {}).
ctest 8/9 BY DESIGN during honest RED (ime_decoder_test fails).

RED delegate (Senior-Programmer; edits ONLY tests/decoder_test.cpp,
tests/exhaustive_decoder.hpp, and the RED notes file):
14 cases per §6 + the two fake component families per §5; expected totals
as explicit left-to-right float expressions (bitwise ==, no Approx);
STOP if any §5/§6 fact looks internally inconsistent (report, don't
"fix" expectations); report → docs/phase3/Implementation_Notes.Decoder_RED.md
+ in-chat case counts.

## §8 Out of scope

- Production adapters (RnnScorer+MorphemeDictionary → DecoderScorer /
  SurfaceLookup) + real-model integration smoke = **Unit 10** (feeds
  Phase 4's §13 ConversionEngine and §17.4 conversion tests).
- §11 unknown fallback transitions + unknown penalty (C-4 decision in that
  unit's plan; C11's no-match behavior changes there by design).
- §9 memoized score/state sharing (deferred, own TASKS.md item).
- Linear/local scorer objects (Phase 5); `linear_state` stays a
  placeholder (§10.1 shape kept).
- §16 PrefixReadingConstraint / FuzzyReadingConstraint (decoder extension
  units in Phases 7–8 — the position-domain loop is documented as
  exact-constraint-scoped per design §10.2).
- Config file / CLI exposure of ConversionOptions (§14, Phase 4).
- Exhaustive decoder hardening against cyclic constraints (tests control
  their fakes; §8 guarantees the DAG).

## §9 Correction record

- **C4 narrow-decode nbest (post-RED arbitration, 2026-12-10)**: §6 C4 as
  originally drafted expected the width-1 decode (default nbest=10) to
  return exactly one candidate. That shape is unreachable through the
  public API: with unique(1) < 10, §2.11 widen-on-starvation reruns at
  width 2/4/8 and decode() returns BOTH candidates [BE, AE]. Lead
  authoring error (same category as the 未定義語/未知語 and はいしゃ pins:
  expectation written without tracing the rule it must pass through).
  Ruling applied: narrow decode requests nbest=1 — the request is already
  satisfied at width 1, widening legitimately never fires, and the
  beam-trap demonstration (better-scoring B-path lost to width-1
  pruning) is preserved. Escalated by the RED delegate under the STOP
  rule; verified by independent simulation; totals 4.6/9.4 unchanged.
