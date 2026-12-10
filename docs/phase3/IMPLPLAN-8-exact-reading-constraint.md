# IMPLPLAN-8 — ExactReadingConstraint (design §8) — Phase 3, Unit 8

Authoritative plan for this TDD unit. Test file: `tests/constraint_test.cpp`.
Implementation: `src/constraint/constraint.cpp`. Header:
`include/jumanpp_ime/constraint.h`. CMake target: `ime_constraint_test`.

Design §8 verbatim requirements (design.md:262-309): a Constraint interface
independent of the decoder; `Transition {MorphemeId morpheme; ConstraintState
next_state; float penalty;}`; `ExactReadingConstraint` state = input
consumption position i; at position i only morphemes whose reading matches a
prefix of the remaining input are generatable; `i' = i + length(reading(m))`;
ONLY the input-end state is accepting; empty-reading morphemes are FORBIDDEN
in the initial implementation; the exact-match search space is a DAG.

Context: §10.2's decoder calls `constraint.expand(state)` as the sole
transition source; score adds `- tr.penalty` (exact constraint: all
penalties 0). §11 unknown fallback is a SEPARATE unit (TASKS.md Phase 3;
integration point recorded as CONSULTATION.md C-4).

## §2 Settled decisions

1. **ConstraintState** = `struct { uint64_t value = 0; }` — opaque
   per-constraint encoding; each constraint class documents its own encoding.
   ExactReadingConstraint encodes the codepoint consumption position directly.
   64-bit payload leaves room for §16 constraint states (prefix bounds,
   edit-distance state) without interface change. Free `operator==`/`!=`
   inline; tests may also compare `.value` directly.
2. **Transition / Constraint shapes = design §8 verbatim** (field order
   morpheme, next_state, penalty; virtual dtor defaulted).
3. **Caller-normalized input contract** (§7 one-normalizer rule, established
   in Unit 3 §2.2): the caller (engine, Phase 4) normalizes the input BEFORE
   constructing the constraint. `ExactReadingConstraint` NEVER re-normalizes.
   It keeps its own `std::u32string` copy (lifetime safety; input ≤ hundreds
   of codepoints).
4. **Transition source = ReadingIndex::commonPrefixSearch(input, i)** —
   Unit-3 component; the constraint is a thin adapter. next_state =
   `i + match.reading.size()` (codepoints, per §7 position rule).
5. **Penalty = 0.0f for ALL transitions** — the exact constraint has no
   per-transition penalties (§8). Unknown penalty is §11's business (C-4).
6. **Empty-reading prohibition** (§8 "空の読みを持つ形態素の生成は…禁止"):
   the index structurally guarantees it (Unit-3 §2.4: empty readings never
   inserted; verified emptyReading==0). `expand()` keeps a DEFENSIVE skip of
   zero-length matches so monotonicity can never break, even against a
   hypothetical future index that inserts empties.
7. **accepting = (state.value == input.size())** — purely positional.
   state.value > input.size() → NOT accepting (defensive).
8. **Defensive expand**: state.value > input.size() → `{}` (mirrors the
   index's offset contract).
9. **`is_unknown` stays false** — all constraint transitions are dictionary
   morphemes. Runtime unknowns are §11's unit.
10. **MorphemeId reuse** — `constraint.h` includes `reading_index.h` (which
    owns the alias). If a future constraint needs no index, move the alias to
    a tiny types header then; no speculative move now.
11. **Transition order unspecified** — flows from the index; tests are
    order-independent (sort before compare).

## §3 API contract (final header — `include/jumanpp_ime/constraint.h`)

```cpp
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "jumanpp_ime/reading_index.h"

namespace jumanpp {
namespace ime {

struct ConstraintState {
  // Opaque per-constraint encoding.
  // ExactReadingConstraint: input consumption position (codepoints).
  uint64_t value = 0;
};
inline bool operator==(const ConstraintState& a, const ConstraintState& b) { return a.value == b.value; }
inline bool operator!=(const ConstraintState& a, const ConstraintState& b) { return !(a == b); }

struct Transition {
  MorphemeId morpheme;
  ConstraintState next_state;
  float penalty;
};

class Constraint {
 public:
  virtual ~Constraint() = default;
  virtual ConstraintState initial() const = 0;
  virtual std::vector<Transition> expand(const ConstraintState& state) const = 0;
  virtual bool accepting(const ConstraintState& state) const = 0;
};

class ExactReadingConstraint final : public Constraint {
 public:
  // `input` MUST already be normalized (§7 one-normalizer rule — the CALLER
  // normalizes; this class never re-normalizes). Owns a copy.
  ExactReadingConstraint(const ReadingIndex& index, std::u32string input);

  ConstraintState initial() const override;
  std::vector<Transition> expand(const ConstraintState& state) const override;
  bool accepting(const ConstraintState& state) const override;

  // Normalized input length in codepoints (decoder sizing + tests).
  size_t inputLength() const;

 private:
  const ReadingIndex* index_;
  std::u32string input_;
};

}  // namespace jumanpp
}  // namespace jumanpp::ime
```

## §4 Algorithm (GREEN reference)

```
initial()      -> ConstraintState{0}
accepting(s)   -> s.value == input_.size()
expand(s):
  i = s.value
  if i > input_.size(): return {}
  matches = index_->commonPrefixSearch(input_, i)
  out = {}
  for match in matches:            // ReadingMatch{reading, morphemes}
    len = match.reading.size()
    if len == 0: continue           // defensive (§2.6; index guarantees none)
    for id in match.morphemes:
      out.push_back(Transition{id, ConstraintState{i + len}, 0.0f})
  return out
```

## §5 Verified ground truth (established in Units 3–7; do NOT re-probe)

- Reading はし → **7 morpheme records** (nouns 橋/端/箸/ハシ/はし + verbs
  はし(stem はしる)/走(stem 走る)) — IMPLPLAN-2 §5.
- きょう (今日), いしゃ (医者), いく (行く) are dictionary readings;
  きょう has prefix readings き, きょ, きょう (Unit-3: はしっこ showed 3
  prefix readings at は, はし + 1).
- いった → **11 records** (Unit-3 verified).
- **U+0660 (۶, Arabic-Indic zero) NEVER starts any reading** (Unit-3 §5) →
  input U"۶۶۶" has NO matches at any position.
- Index metrics: emptyReading == 0 (§2.6 defensive skip unobservable).
- distinctReadings = 1,151,411; dictionary size 1,778,692.
- ぴ (ぴぽぱぺぽをよんだ's first char): matches NOT verified either way →
  tests must compare against the LIVE index (oracle), never pin.
- Unit-3 index contract: `commonPrefixSearch(input, offset)` with
  offset > size → {}; offset == size → {}.

### §5.1 Correction record (GREEN STOP arbitration, 2026-12-10)

- The §6 C4 bound originally read "all ≤ 6" — WRONG. Cause: はいしゃ
  was miscounted as 3 codepoints; per design §7, positions are
  CODEPOINTS and ゃ (U+3083) is distinct from し, so はいしゃ has length
  4 → at offset 3 of きょうはいしゃにいく the max next_state is
  3 + 4 = 7.
- Live facts (GREEN delegate probe + Lead binary observation: 10
  failures, all line 177 `offset: 3 / next_state: 7`, everything else
  green): offset-3 matches are は (len 1, 21 morphemes), はい (2, 41),
  はいし (3, 27), はいしゃ (4, 10) — max next_state exactly 7; no
  len-5+ match (no `next_state: 8` failure). Offset 0 passed the old
  ≤ 6 bound, so ≤ 7 is safe there too.
- Resolution: bound corrected to `<= 7` (tight, verified); the GREEN
  implementation was NOT rewired (oracle equality passed throughout —
  the implementation was already correct); STOP rule worked as
  designed.

## §6 Test matrix (tests/constraint_test.cpp; oracle = LIVE ReadingIndex)

Shared lazy fixture: env (loadModel) + MorphemeDictionary::load + ReadingIndex
build (same pattern as prior units; build ≈4s once). Constraint instances are
CHEAP (copy of input) — construct per case. All comparisons order-independent
(sort both sides by (morpheme, next_state.value, penalty)). Approx not needed
(penalty is exact 0.0f).

- **C1 initial + accepting**: input はし: `initial().value == 0`;
  `accepting(initial())` false; `accepting(ConstraintState{2})` true;
  `accepting(ConstraintState{3})` false (beyond end);
  `inputLength() == 2`.
- **C2 empty input**: input U"": `accepting(initial())` true;
  `expand(initial())` empty; `accepting(ConstraintState{1})` false.
- **C3 はし expand(0) vs oracle**: expected = for each
  `commonPrefixSearch(input, 0)` match (includes は len-1 and はし len-2),
  per morpheme: `{id, {len}, 0.0f}`; equality as sorted lists; ALSO pin:
  the len-2 match (reading はし) contributes exactly 7 morphemes, each
  next_state == {2}.
- **C4 きょうはいしゃにいく expand(0) + expand({3}) vs oracle**: sorted
  equality; every transition's next_state.value == i + matched reading
  length; all ≤ 7 (tight verified bound — max is きょう len 3 at
  offset 0, はいしゃ len 4 at offset 3; see §5.1 correction record);
  penalties all 0.0f.
- **C5 monotone DAG property (§8)**: for inputs {はし, きょうはいしゃにいく,
  とうきょうだいがく}, for EVERY state i in 0..size: every transition from
  `expand({i})` satisfies `i < next_state.value <= size`.
- **C6 no-match probe**: input U"۶۶۶" (U+0660 ×3): `expand({0})`,
  `expand({1})`, `expand({2})` each empty; `accepting({3})` true
  (positional, regardless of reachability).
- **C7 end position**: for はし: `expand({2})` empty (nothing left).
- **C8 defensive out-of-range**: `expand({3})` empty (size+1);
  `accepting({3})` false; `expand({99})` empty.
- **C9 penalty invariant**: for きょうはいしゃにいく at every position,
  every transition penalty == 0.0f exactly.
- **C10 unknown-heavy input**: input ぴぽぱぺぽをよんだ (9 cps): for every
  position, sorted equality vs oracle (whatever matches — LIVE, no pins);
  asserts the constraint adds NOTHING beyond the index (pure dictionary
  transitions; §11 is a separate unit).
- **C11 multiplicity**: input いった: `expand({0})` vs oracle; the len-3
  match (reading いった) contributes exactly 11 transitions with
  next_state == {3}.
- **C12 zero-length ban (§8)**: for all inputs/positions above, no
  transition has next_state.value == i (empty-reading generation impossible).

## §7 RED protocol

Lead writes skeleton FIRST (header final + honest stubs):
`initial()` → `ConstraintState{}` (value 0 — trivially correct for all
inputs); `expand()` → `{}` always; `accepting()` → false always;
`inputLength()` → 0. CMake target `ime_constraint_test`
(test_main + constraint_test + src/constraint/constraint.cpp +
reading_index.cpp + morphemes.cpp + normalize.cpp; links jpp_core
jpp_jumandic utf8proc_static — NO jpp_rnn; JUMANPP_IME_TEST_MODEL def).
Skeleton verification: BUILD-OK, "No tests ran", ctest 8/8 (units 1–7
unregressed).

Predicted honest RED vs stubs:
- FAIL: C1 (accepting{2} expected true, stub false), C2 (accepting(initial)
  expected true), C3, C4 (oracle comparisons empty), C6 (accepting{3}
  expected true), C11 (empty vs 11 records).
- UNCERTAIN: C10 (fails only if the index matches somewhere in
  ぴぽぱぺぽをよんだ — unverified; if no matches at any position it passes
  vacuously).
- TRIVIAL PASS (documented): C5, C7, C8, C9, C12 (vacuous under empty
  expansions — their failure power arrives with GREEN, and C5/C12 are then
  real invariants).
This RED is weaker than prior units' — honest consequence of a thin adapter
over an already-verified index; failure power concentrates in the oracle
comparisons (C3/C4/C10/C11) + accepting (C1/C2/C6).

RED delegate (Senior-Programmer; edits ONLY tests/constraint_test.cpp):
12 cases per §6, sort-then-compare helpers, STOP if §5 ground truth looks
wrong, report → docs/phase3/Implementation_Notes.Constraint_RED.md + in-chat
case counts. ctest 7/8 BY DESIGN during RED.

## §8 Out of scope

- §11 unknown fallback transitions (separate unit; C-4 records the
  integration decision to settle in THAT unit's plan).
- §10.2 beam decoder, §17.3 reference decoder (later Phase-3 units).
- PrefixReadingConstraint / FuzzyReadingConstraint (§16, Phases 7–8).
- Input normalization inside the constraint (§7: caller's job).
- Any serialization of constraints (states are transient per conversion).

### §9 Amendment record (Unit 9, 2026-12-10 — lead-applied)

- `Constraint` gained `virtual size_t inputLength() const = 0;`
  (IMPLPLAN-9 §2.2: the §10.2 decoder sizes its per-position beam array
  from the constraint's position domain; the design pseudocode's
  `create_beams(len(input)+1)` needs it through the base interface).
- `ExactReadingConstraint::inputLength()` gained `override`; its
  implementation in constraint.cpp is UNCHANGED (already returned
  `input_.size()`).
- Behavior-neutral by construction; regression observed firsthand:
  ime_constraint_test 12/12 (unchanged 5069 assertions), full ctest
  green at Unit-9 skeleton verification.
- Same narrow-amendment pattern as IMPLPLAN-2 §9 (Morpheme raw-pointer
  fields for §17.2 row matching).
