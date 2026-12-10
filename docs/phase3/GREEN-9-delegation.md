# Unit 9 GREEN delegation — beam decoder implementation

## Objective

Make `tests/decoder_test.cpp` pass **14/14** by implementing
`src/decoder/beam_decoder.cpp`. The RED suite is honest and complete;
the observed RED shape is 14 cases | 1 passed | 13 failed (exit 13),
with C11 the documented trivial pass ({} == stub's {}).

## Binding references (read in this order)

1. `docs/phase3/IMPLPLAN-9-beam-decoder.md`
   - §2 settled decisions — §2.3 fixed float op order, §2.10 ordering +
     dedup, §2.11 widen-on-starvation, §2.6 defensive guards.
   - §3 API contract — `include/jumanpp_ime/decoder.h` is FINAL. Do not
     modify it.
   - §4 algorithm — the GREEN reference pseudocode. Follow it.
   - §6 test matrix (C1–C14) — includes the C4 correction (narrow
     decode now requests nbest=1; §9 correction record explains why).
   - §8 out of scope.
2. `docs/phase3/Implementation_Notes.Decoder_RED.md` — the RED
   delegate's report; §2 fake-universe mechanics (FakeScorer's
   pair-first lookup keyed on `from.lastId`, FakeConstraint's
   state-value-keyed transition map), §4 judgment calls.

## Edit scope (STRICT)

- You may edit **ONLY** `src/decoder/beam_decoder.cpp`.
- No header edits. No test edits. No CMake edits. No new files.
- If any test expectation looks wrong or internally inconsistent:
  **STOP and report — never adjust tests, never reshape the algorithm
  around a suspicious expectation.** (Standing project rule; the
  stock/design artifacts are the arbiter, escalation is cheap.)

## Implementation requirements (distilled from IMPLPLAN-9 §2/§4)

1. `decode()` = widen loop around an internal `runSearch`:
   `width = options.beam_width`, `cap = 8 * width`; rerun
   `runSearch(width)` while `result.uniqueSurfaces < options.nbest`
   and `width < cap`, doubling width each rerun; return top
   `options.nbest`. `uniqueSurfaces` = size of the deduped, sorted
   completion list (dedup stops at nbest kept, so unique == kept
   size when starved).
2. `runSearch`: per-input-position bounded beams
   (min-heap on running total, capacity = width). `N =
   constraint.inputLength()`; beams indexed by constraint STATE VALUE,
   size N+1. Initial hypothesis h0 (state = `constraint.initial()`,
   RNN state = `scorer.initialState()`, all scores 0.0f, parent/last
   NONE) is pushed directly into `beams[h0.state.value]` (beams[0]
   for §8-family states). For `pos in 0..N-1`: if beams[pos] empty,
   continue; expand ONCE per position (all hypotheses in beams[pos]
   share the state value pos — use any of them; the §8 family
   guarantees this); for each surviving hypothesis and each
   transition: score, then bounded-push into
   `beams[tr.next_state.value]`.
3. Defensive guards (§2.6): skip a transition whose
   `next_state.value == 0` or `> N`. (h0 is placed directly; zero
   consumption never happens via transitions.)
4. Score accumulation op order — EXACT (§2.3), tests assert bitwise:
   `total' = ((hyp.total + alpha*res.score) + beta*linear) +
             gamma*local - tr.penalty`
   with `linear = local = 0.0f` (Phase 5 replaces those terms — keep
   the full formula shape).
5. `rnn_score` accumulation is RAW and unweighted:
   `nh.rnn = hyp.rnn + res.score` — excludes the EOS/finish term.
6. Completion stage: drain `beams[N]`; keep only hypotheses where
   `constraint.accepting(hyp.constraint_state)`; completed total =
   `hyp.total + alpha * scorer.finish(rnnState)` (EOS IS alpha-weighted,
   §2.11); completed rnn_score unchanged (no finish term).
7. Ordering + dedup (§2.10): sort completions by (total DESC,
   morpheme-sequence lexicographic ASC) — a total order, so decode is
   deterministic; then walk the sorted list keeping the FIRST
   occurrence per surface (surface = concatenation of
   `surfaces_->surface(id)` over the reconstructed chain), stopping
   once `nbest` are kept.
8. Hypothesis storage: backpointers (parent hypothesis id + last
   MorphemeId) — NO full-sequence copies during search (§10.1); RNN
   states live in a side vector accessed by handle so branching from
   the same state is non-destructive (§9). Reconstruct the morpheme
   chain (and surface) only at the completion stage — needed for the
   sort tie-break, dedup key, and Candidate fields.
9. Empty input (N=0): the position loop does not run; h0 sits in
   beams[0]; if accepting → exactly one empty candidate with
   score = `alpha * finish(initialState)` (C1). No reachable
   completion → `{}` (C11).
10. Determinism (C14): no unordered/hash containers anywhere in the
    output-affecting path; identical inputs → identical output.

## Non-goals (IMPLPLAN-9 §8 — do NOT add)

- No memoized score/state sharing across hypotheses (separate future
  unit) — but do not FORBID sharing that falls out naturally of the
  §4 structure (e.g. the per-position expand result is shared).
- No linear/local scorer objects (fields stay 0.0f).
- No §16 prefix/fuzzy constraint support (state values are plain
  positions; the decoder indexes beams by state VALUE as §4 shows).
- No CLI/config exposure.

## Verification (BUILD-OK gate — a failed build leaves a STALE binary)

```bash
export PATH="$HOME/.local/bin:$PATH"
cd /workspace/jumanpp-ime
cmake --build build/ime --target ime_decoder_test && echo BUILD-OK && \
  ./build/ime/ime_decoder_test; echo "EXIT=$?"
# expect: 14 | 14 passed | 0 failed, EXIT=0
cd build/ime && ctest --output-on-failure   # expect 9/9
```

The `uncaught_exception()` deprecation warnings from the vendored
catch.hpp are pre-existing and harmless.

## Report

Write `docs/phase3/Implementation_Notes.Decoder_GREEN.md`:
- final test totals (cases + assertions) and ctest result;
- any deviation from §4 and why (none expected);
- judgment calls (e.g. how you reconstructed chains, how the
  bounded heap handles ties — ties must be resolved deterministically
  but the SPEC does not pin which equal-total hypothesis survives a
  bounded cut; document your rule);
- anything surprising. Also give the totals in your final message.
