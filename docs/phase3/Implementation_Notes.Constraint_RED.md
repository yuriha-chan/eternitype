# Implementation Notes — Unit 8 RED (ExactReadingConstraint)

Plan: `docs/phase3/IMPLPLAN-8-exact-reading-constraint.md` §6. File written:
`tests/constraint_test.cpp` (12 TEST_CASEs, C1–C12). No other file touched.

## Observed RED (stubs, BUILD-OK)

- Test cases: 12 | 5 passed | 7 failed
- Assertions: 54 | 36 passed | 18 failed
- Exit code: 18 (== failed assertion count)
- ctest: 7/8 — units 1–7 pass; `ime_constraint_test` fails by design (§7).
- Failing cases: C1, C2, C3, C4, C6, C10, C11.
- Passing (vacuous under empty expansions): C5, C7, C8, C9, C12.

## Deviation from §7's prediction

§7 predicted 6 failures with C10 "UNCERTAIN". C10 executed the
fails-if-the-index-matches branch: the live index DOES match inside
ぴぽぱぺぽをよんだ (transitions at offsets 0, 2, 5, 6, 7, 8; none at 1, 3, 4, 9),
so C10 fails. That is inside §7's stated uncertainty, not a contradiction; total
is 7 failures rather than ~6.

§5 pins were checked against the live model and hold:
- はし reading → exactly 7 morphemes (C3 pin passed).
- いった len-3 reading → exactly 11 morphemes (C11 pin passed; offset-0 oracle
  total 78 transitions).
- ۶۶۶ no matches: consistent with Unit-3 C4 (`commonPrefixSearch(...,0)` empty);
  C6's `expand` emptiness checks are vacuous against the stubs, only
  `accepting({3})` fails, as predicted.
- Empty input accepted at initial: the intended C2 failure.

## Judgment calls

1. **C2 is local** (default-constructed `ReadingIndex`, no model load), per the
   skeleton's "empty-input cases are local". Empty-input behavior is
   index-independent; a default index is a valid empty index per
   `reading_index.h`.
2. **Oracle helper**: `oracleTransitions(index, input, offset)` maps every
   `commonPrefixSearch` match to `{id, offset + reading.size(), 0.0f}` per §2.4
   and §4; no len-0 filtering needed in the oracle (index guarantees none).
3. **Comparison**: `checkExpandMatchesOracle` sorts both sides by
   `(morpheme, next_state.value, penalty)` with a strict-weak comparator and
   checks size first, then fields per index. `Transition` has no `operator==`
   in the final header, so comparison is field-wise.
4. **Pins tied to the oracle match, not to constants alone**: C3/C11 assert the
   `next_state == {2}/{3}` transition morpheme multiset (sorted ids) equals the
   oracle's はし/いった match list, in addition to size 7/11. This keeps the pin
   meaningful in GREEN without hardcoding ids.
5. **C4 "all ≤ 6"** implemented literally for both offsets {0, 3}. It holds
   because the longest matched reading from either offset is 3 codepoints
   (きょう at 0; はいしゃ at 3). This is a plan-specified positional bound, not
   oracle-derived. Also asserts `next_state > offset` and exact `penalty == 0.0f`.
6. **C5/C9/C12 loop `i` over `0..size` inclusive**, so the end position is
   covered too.
7. **C10 loops every position `0..size`** and compares to the live oracle at
   each; no pins, per §6/§5.
8. **C6 uses `\u0660` escapes** (`U"\u0660\u0660\u0660"`) for the
   Arabic-Indic zeros to keep the source encoding unambiguous.
9. **C12 checks `next_state.value != i` exactly** (the empty-reading ban);
   monotonicity (`i < next < = size`) is left to C5 to avoid duplicating its
   intent.
10. **`toUtf8` only in `INFO` messages**; no assertion depends on UTF-8
    conversion.
11. Inputs are hiragana and are passed raw to both the constraint and the
    oracle, so comparisons stay self-consistent regardless of what the
    project normalizer would do (the constraint must not normalize, §2.3).

## Fixture

Mirrors `tests/reading_index_test.cpp`: single `SharedFixture` static
(`JumanppEnv::loadModel` + `MorphemeDictionary::load` + `ReadingIndex::build`),
`REQUIRE(fx.ok)` in every model-dependent case. Constraint objects are
constructed per case. Full binary runtime ≈5.5 s, background model log
(`rnn_scorer_gbeam.cc:440`) is pre-existing fixture noise.
