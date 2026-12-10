# Implementation Notes — Unit 11 Unknown Fallback (GREEN)

## Observed final outputs (after a clean BUILD-OK)

Command (per task):
`cmake --build build/ime --target ime_unknown_test ime_decoder_test ime_adapters_test` → `BUILD-OK`.

| binary | test cases | assertions | exit |
|---|---|---|---|
| `ime_unknown_test` | 12 | 400 | 0 |
| `ime_decoder_test` | 16 | 208 | 0 |
| `ime_adapters_test` | 12 | 349 | 0 |

`ime_unknown_test`: `All tests passed (400 assertions in 12 test cases)`.
`ime_decoder_test`: `All tests passed (208 assertions in 16 test cases)`.
`ime_adapters_test`: `All tests passed (349 assertions in 12 test cases)`.

All three suites are green; no test was modified.

## Files changed

- `src/constraint/unknown.cpp` — generator fragment table, 1-cp expand rule, composite union.
- `src/decoder/adapters.cpp` — `ProductionScorer` unknown-id path; `DictionarySurfaces` fragment view.
- `src/decoder/beam_decoder.cpp` — wiring only (local slot + raw local accumulation).
- `docs/phase3/Implementation_Notes.Unknown_GREEN.md` — this report.

No files outside the assigned four were touched. Headers, tests, CMake, other src untouched.

## Judgment calls beyond the literal §4 text

1. **Where `γ·res.local_score` is applied.** §4 says "replace the hardcoded
   `γ·local = 0.0f` with `options.local_weight * res.local_score` in the EXACT
   §2.3 op-order position." The existing code computes `gamma * local` inside
   the `total` expression, with `local` previously hardcoded `0.0f`. To keep
   the §2.3 op order literally unchanged, I set `local = res.local_score`
   (leaving `+ gamma * local` in the total), so the slot evaluates to
   `γ·res.local_score` without reordering or adding a second multiplication.
   Net arithmetic is identical to `gamma * res.local_score` in that slot.
2. **Raw local accumulation is independent of γ.** `next.local` accumulates
   `res.local_score` (not the γ-scaled `local`), and
   `candidate.local_score = hyp.local`, per §2.2/§4 ("RAW per-step sum,
   γ-independent; EOS adds nothing"). Verified by D-C15 (γ=2, local_score=3)
   and D-C16 (γ=0, local_score still 3).
3. **`fragmentCount()`** returns `input_.size()` (also equal to
   `fragmentUtf8_.size()`), matching §4's "input size" wording.
4. **Fragment view construction** uses a local `const std::string&` then
   `StringPiece(bytes.data(), bytes.size())` — equivalent to the §4 shape,
   no behavior change.
5. **Single transition return** in the generator `expand` uses brace-init
   `return {Transition{...}}` instead of push_back into a vector; identical
   result.

## Deviations from §4

None. The implementation follows §4 exactly:
- synthetic id space `baseId_ + pos`, `penalty = 0.0f`, no fallback at the
  input end (`pos >= input_.size()` → `{}`);
- composite `expand` = `exact_.expand(state)` then appended
  `fallback_->expand(state)` (dictionary-first, fallback-last, §2.7);
- unknown adapter path: `resolveUnknownId(fragment)`, `numCodepoints =
  fragmentCodepoints(idx)`, `rnn_->step`, then `local_score = -penalty`;
- dictionary path byte-equivalent (untouched);
- linear slot stays `0.0f`; §2.3 op order unchanged.

## Stale comments flagged (NOT edited — for REFACTOR)

Per instruction, existing comments were preserved. The following are now
stale because they still describe the pre-GREEN honest stubs:

- `src/constraint/unknown.cpp:1-3` — header says "HONEST STUBS … deliberately
  inert (empty table; composite = exact only)".
- `src/constraint/unknown.cpp:61-62` — "Honest stub: dictionary transitions
  only (the fallback union is GREEN work…)".
- `src/decoder/adapters.cpp:4-5` — "synthetic-id unknown branches are HONEST
  STUBS pending the IMPLPLAN-11 §4 GREEN".
- `src/decoder/adapters.cpp:30-31` — "Unit 11 honest stub: synthetic ids get
  inert defaults".
- `src/decoder/adapters.cpp:62-63` — "Unit 11 honest stub: synthetic ids get
  an empty view".

No new comments were added and no version-dependent language was introduced.
