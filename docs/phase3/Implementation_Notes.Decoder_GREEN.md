# Implementation Notes — Unit 9 Beam Decoder (GREEN)

Scope: GREEN phase of IMPLPLAN-9. Only file edited:
- `src/decoder/beam_decoder.cpp` — full §4 implementation.
- `docs/phase3/Implementation_Notes.Decoder_GREEN.md` — this report.

No header, test, CMake, or other source edits. No new files.

## 1. Final test totals

Build-OK gate (stale-binary guard): the `ime_decoder_test` target rebuilt
cleanly (only the pre-existing vendored `std::uncaught_exception`
deprecation warnings from `third_party/jumanpp/src/util/assert.h`); the
binary was run only after `BUILD-OK`.

```
./build/ime/ime_decoder_test
===============================================================================
All tests passed (196 assertions in 14 test cases)
EXIT=0
```

```
cd build/ime && ctest --output-on-failure
100% tests passed out of 9
```

- ime_decoder_test: **14/14 cases, 196/196 assertions, exit 0**.
- Full suite: **9/9 targets pass**; units 1–8 unregressed.

RED baseline reproduced first for contrast: 14 cases | 1 passed | 13 failed
(assertions 14 | 1 | 13), C11 the documented trivial pass.

## 2. Deviations from IMPLPLAN-9 §4

None. The implementation follows the §4 reference directly:

- `decode()` = widen loop: `cap = 8 * initial width`, rerun `runSearch(width)`
  while `unique < nbest` and `width < cap`, doubling; return the kept list.
- `runSearch()`: `N+1` bounded beams indexed by constraint STATE value;
  `h0` placed directly in `beams[initial.value]`; one `expand` per non-empty
  position; per (hyp, transition) step + bounded push into
  `beams[next_state.value]`.
- Defensive guard `next_state.value == 0 || > N` skips the transition (§2.6).
- Exact scoring op order (§2.3):
  `total = (((hyp.total + α·res.score) + β·linear) + γ·local) - tr.penalty`
  with `linear = local = 0.0f`; `nh.rnn = hyp.rnn + res.score` (raw,
  unweighted).
- Completion: drain `beams[N]`, keep `accepting`, total
  `= hyp.total + α·scorer.finish(...)` (EOS α-weighted); `rnn_score` unchanged.
- Ordering/dedup (§2.10): sort by `(total DESC, morphemes lexicographic ASC)`
  then keep first per surface, stop at `nbest`; `unique = kept.size()`.
- Backpointers only during search; RNN states in a side vector by handle;
  chains/surfaces materialized only at completion.
- No unordered/hash containers in the output path (C14 determinism).

## 3. Judgment calls (spec silent)

1. **Hypothesis storage.** Beams hold `Hypothesis` by value; a parallel
   `hypotheses` pool stores each created record at index == its `id`, and
   parents reference that pool by `id`. RNN states live in a side
   `std::vector<RnnState>` addressed by `rnnHandle`. Pruned hypotheses stay
   in the pools (unreachable, hence harmless) — reconstruction only walks
   surviving backpointers. This keeps copies cheap and satisfies §10.1
   (no full-sequence copies during search).
2. **Bounded-heap tie rule.** The beam is a min-heap on running total whose
   root is the worst hypothesis and is evicted when width is exceeded. On
   equal totals the larger insertion `id` is "worse", i.e. **the
   earlier-inserted hypothesis survives an equal-total bounded cut**. This
   makes pruning deterministic (the §2.6 tie ambiguity is resolved, not
   left to heap internals). The cross-position expand order therefore never
   affects output.
3. **Drain by move.** Each processed position's heap is `std::move`d into a
   local vector before expansion, isolating iteration from any pushes into
   the same beam index (defensive only; §8 transitions strictly increase the
   position, so self-push cannot occur).
4. **Completion sort/dedup** deliberately mirrors `tests/exhaustive_decoder.hpp`
   byte-for-byte (`score !=` → desc; else morpheme vector `<`; first-per-
   surface against already-kept candidates, stop at `nbest`), so C12 compares
   equal by construction and C13's validity map lookup is exact.
5. **`unique` definition.** `unique` is `kept.size()` (dedup capped at
   `nbest`). When starved it equals the true distinct-surface count; when
   saturated it equals `nbest` (≥ `nbest`, so widening stops). This is the
   reading prescribed by the delegation §1/§2.11.
6. **`h0` index.** `h0` is pushed directly into `beams[initial().value]`
   without a range guard (the §8 initial is always position 0); only
   transitions get the §2.6 guard, as specified.
7. **File header comment.** The RED header ("HONEST STUBS … return empty
   results until GREEN") was replaced with an accurate implementation
   header. This is the single comment change in the file; no other existing
   comments were removed and no behavior is affected.

## 4. Surprising observations

- Widening fires even for single-completion universes (C1, C2, C5, C8, C9,
  C10, C14) and for C5's one-unique-surface-but-nbest=10 shape: the search
  reruns at 2×/4×/8× width, finds no additional unique surface, exhausts the
  `8·width` cap, and returns the same single candidate. This is the §2.11
  behavior taken literally (bounded, cheap on these short inputs), and every
  such case still asserts the exact single expected candidate — notably
  C1's empty-input candidate and C5's best-of-duplicates.
- C4's narrow decode works only because the RED arbitration set `nbest=1`
  on it (IMPLPLAN-9 §9 correction record): at width 1 the request is already
  satisfied, so widening never fires and the width-1 beam trap (better-scoring
  B-path pruned) is preserved as `AE 4.6`; the wide `beam_width=8, nbest=10`
  decode widens to the cap and returns `[BE 9.4, AE 4.6]`. Both match the
  test exactly.
- C12 (width 512 ≥ 24 paths) has zero pruning, so it is a full equality
  check against the exhaustive oracle on size, order, surfaces, morphemes,
  and bitwise scores — it passed on the first build, confirming the shared
  formula/op-order/sort/dedup.

## 5. Anything incomplete

None. `src/decoder/beam_decoder.cpp` alone was changed; the full suite is
green.
