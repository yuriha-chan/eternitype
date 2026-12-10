# Implementation Notes — Unit 11 Unknown Fallback (RED)

TDD RED phase for IMPLPLAN-11. Tests only; production code untouched.
Commands run (from `/workspace/jumanpp-ime`, `PATH=$HOME/.local/bin:$PATH`):

```
cmake --build build/ime --target ime_unknown_test ime_decoder_test && echo BUILD-OK \
  && ./build/ime/ime_unknown_test; echo U-EXIT=$?; \
     ./build/ime/ime_decoder_test; echo D-EXIT=$?
```

Result: `BUILD-OK`, then the two runs below.

## Observed RED

### ime_unknown_test — 12 cases | 4 passed | 8 failed, 165 assertions (156 ok / 9 failed), U-EXIT=9

| Case | Result | First failing assertion |
|---|---|---|
| U-C1 generator table | FAIL | `gen.fragmentCount() == input.size()` → `0 == 3` |
| U-C2 generator expand | FAIL | `transitions.size() == 1` → `0 == 1` at position 0 |
| U-C3 composite union | FAIL | `unionTransitions.size() == dictionaryTransitions.size() + 1` → `28 == 29` |
| U-C4 adapter unknown delegation | FAIL | `actual.state.hidden == expected.state.hidden` → `{}` vs 96-float BOS-step state |
| U-C5 adapter unknown surface | FAIL | `utf8Of(fragment) == expected` → `""` vs `"٠"`; also `REQUIRE(!fragment.empty())` false |
| U-C6 unknown-only conversion | FAIL | `REQUIRE(!result.empty())` → false |
| U-C7 mixed conversion | FAIL | `REQUIRE(!result.empty())` → false |
| U-C8 extreme penalty | FAIL | `REQUIRE(fallbackAvailable)` → false |
| U-C9 zero penalty | PASS (vacuous, covered input) | — |
| U-C10 default penalty | PASS (vacuous; 3.0f header default stored by stub) | — |
| U-C11 empty via composite | PASS (vacuous; stub composite == exact) | — |
| U-C12 pure-mode regression | PASS (real dictionary path) | — |

### ime_decoder_test — 16 cases | 14 passed | 2 failed, 208 assertions (205 ok / 3 failed), D-EXIT=3

| Case | Result | Failing assertion(s) |
|---|---|---|
| Unit9 cases 1–14 | PASS | unchanged behavior (verified byte-for-byte in output) |
| D-C15 local accumulation + γ=2 total | FAIL | `local_score` `0.0f == 3.0f`; `score` `2.75f == 8.75f` |
| D-C16 γ=0 total | FAIL | `local_score` `0.0f == 3.0f` (total-without-local already matches the stub) |

## Deviation from §7 (recorded, not fixed)

§7 predicted `ime_unknown_test` `12 | 4 | 8, exit 8`. Observed **case shape is exactly
12 total / 4 pass / 8 fail**, and the failing-case set is exactly {U-C1,C2,C3,C4,C5,C6,C7,C8}.
The **exit code is 9, not 8**: Catch2 v2 exits with the number of failed *assertions*,
and U-C5 carries two failing assertions (content mismatch + non-empty guard), so the
prediction's "exit 8" implicitly assumed one failed assertion per failing case.
`ime_decoder_test` likewise matches the predicted case shape `16 | 14 | 2`; its exit is 3
because D-C15 has two failing assertions and D-C16 one.

Per the STOP rule I did **not** trim U-C5/D-C16 assertions to force exit 8. The case-level
distribution matches §7; the assertion-count/exit-code part does not.

## Judgment calls

1. **Fixture**: replicated `tests/adapters_test.cpp`'s lazy `SharedFixture`
   (`JumanppEnv`, `MorphemeDictionary`, `RnnScorer`, `RnnVocabStats`, `ReadingIndex`;
   no `JumanppExec`). Each case starts with `REQUIRE(fx.ok())`.
2. **Live-gated input classes** (all computed, never asserted by hand):
   - unknown-only: `normalize(toUtf8(U"\u0660\u0660\u0660"))`, gated by
     `isDictionaryFree` (every offset's `commonPrefixSearch` empty) **and**
     `pureDecode(...).empty()`. The all-offset gate (stronger than §5's pure-decode-{})
     ensures no dictionary reading exists anywhere, which is what U-C6's
     `morphemes.size() == input.size()` requires.
   - covered prefix: `normalize("はし")`, gated `pureDecode(...)` non-empty.
   - unknown suffix: `normalize(toUtf8(U"\u0660\u0660"))`, gated dictionary-free and
     `pureDecode(...).empty()`.
   - mixed: prefix + suffix, both halves gated; additionally `pureDecode(mixed).empty()`
     is required. This whole-input gate goes beyond §5's halves-only wording: it makes
     "fallback is actually required" a live fact (and makes U-C7's stub failure
     deterministic) without pinning any value.
3. **Branching readings helper** (`readingFor` / `surfaceFor`): branch on
   `id < dic.size()`. Dictionary ids use `normalize(dic.reading(id))` /
   `dic.surface(id)`; synthetic ids use `gen.fragment(id - dic.size())` and
   `normalize(...)` of that fragment. `MorphemeDictionary` accessors are never reached
   for synthetic ids. `id - dic.size()` equals `id - gen.baseId()` because U-C1 asserts
   `gen.baseId() == dic.size()`.
4. **U-C8 non-vacuity witness**: the bare "top-1 ids all `< dic.size()`" assertion would
   *pass* against the inert composite (no fallback transitions ⇒ no unknown ids ⇒ every
   candidate is dictionary-only), contradicting §7's claim that U-C8 fails. I added a
   precondition `REQUIRE(fallbackAvailable)` (the composite's initial expansion offers
   a `morpheme >= gen.baseId()` transition) so the case actually exercises "fallback
   exists but is penalized out". This is the minimum needed to make the planned
   assertion meaningful; no production change.
5. **U-C5 non-vacuity**: comparing `surfaces.surface(base+i)` to `gen.fragment(i)` alone
   is `"" == ""` against the stub. I also compare the fragment to the expected 1-cp
   input slice (`toUtf8(u32string(1, input[i]))`) and require it non-empty. This is the
   source of U-C5's second failed assertion and the exit-9 deviation (see above).
6. **decoder_test FakeScorer extension**: added `float localScore = 0.0f;` and
   `result.local_score = localScore;` in `step`. Existing 14 cases never set it, so it
   stays 0.0f and behavior is unchanged. This is the only edit to the fake family;
   no existing case was modified. The two new cases are additive.
7. **D-C16 local assertion**: besides "total without local", D-C16 asserts the raw
   `Candidate.local_score == steps × 1.0f` even at γ=0. §4 says `Candidate.local_score`
   is Σ per-morpheme `res.local_score` independent of γ. Without this assertion D-C16
   would pass against the hardcoded-local-0 decoder (its total already equals the
   no-local total), contradicting the predicted 2 failing decoder cases.

## Plan ambiguities / errors found (recorded, not fixed)

1. **§7 vs §4/stub on U-C8** — `docs/phase3/IMPLPLAN-11-unknown-fallback.md:322`
   predicts U-C8 fails because "stub unknowns score 0 → top-1 contains unknown ids",
   but §4 (`:233-236`) and the actual stub `src/constraint/unknown.cpp:35-39,50-55`
   emit **no** fallback transitions at all, so no unknown id can reach the decoder.
   The bare U-C8 would pass vacuously. Handled with the `fallbackAvailable` witness
   (judgment call 4); the prediction's rationale is not achievable with the described
   stub.
2. **§6 D-C15/D-C16 wording** — `:309-313`: "(b) γ=0 nullifies local (total without
   it)" does not state whether `Candidate.local_score` still accumulates the raw
   per-step values. §4 (`:229-230`) says it does; D-C16 asserts that (judgment call 7).
3. **§7 "exit 8"** — `:325`: Catch2's exit code is the failed-*assertion* count, not the
   failed-*case* count. Cases with multiple assertions (U-C5, D-C15) make the exit code
   exceed the case count. Observed 9 (unknown) and 3 (decoder) against case counts
   12|4|8 and 16|14|2.
4. **§5 mixed gate wording** — `:255-256` specifies only per-half live verification;
   this suite additionally live-verifies the whole mixed input is not exactly decodable
   (judgment call 2) so that U-C7's stub failure is deterministic rather than incidental.

## Files changed

- `tests/unknown_test.cpp` — authored U-C1–U-C12.
- `tests/decoder_test.cpp` — additive `localScore` support in `FakeScorer` (behavior-preserving) + D-C15/D-C16.
- `docs/phase3/Implementation_Notes.Unknown_RED.md` — this report.

No `src/**`, `include/**`, `CMakeLists.txt`, or other test file was modified.
