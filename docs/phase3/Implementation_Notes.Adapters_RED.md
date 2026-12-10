# Implementation Notes — Unit 10 Production Adapters (RED)

Scope: RED phase of IMPLPLAN-10. Files edited/created (only these):

- `tests/adapters_test.cpp` — replaced the include-only shell with the
  C1–C12 fixture + suite (§6).
- `docs/phase3/Implementation_Notes.Adapters_RED.md` — this report.

No production file, header, CMake file, or other test file was touched.

## 1. Observed RED (BUILD-OK, verbatim summary)

Build gate:

```
cmake --build build/ime --target ime_adapters_test   -> BUILD-OK
```
(only the pre-existing third-party `std::uncaught_exception` deprecation
warning from `util/assert.h`). The binary below was rebuilt and only then run.

```
test cases: 12 |  3 passed | 9 failed
assertions: 67 | 58 passed | 9 failed
EXIT=9
```

Per-case result (single failed case per §7):

| Case | Content | Result | First failing assertion |
|---|---|---|---|
| C1 | live fixture integrity | PASS | — |
| C2 | `initialState` delegation | FAIL | `actual.hidden == expected.hidden`: `{}` == 96 floats |
| C3 | `step` known-hit delegation | FAIL | `actual.state.hidden == expected.state.hidden`: `{}` vs 96 floats |
| C4 | `step` known-miss (unk) delegation | FAIL | same: `{}` vs 96 floats |
| C5 | `step` mid-chain delegation | FAIL | same: `{}` vs 96 floats |
| C6 | `finish` delegation | FAIL | `0.0f == -5.47928f` (BOS) |
| C7 | `surface` view | FAIL | `"" == "とれる"` (firstKnownHit = index 0) |
| C8 | empty-input live chain | PASS | — |
| C9 | smoke `きょうはいしゃにいく` | FAIL | `candidate.surface == surfaceConcat`: `"" == "きょうはいシャニいく"` |
| C10 | smoke `はし` | FAIL | same: `"" == "はし"` |
| C11 | smoke `ほんをよんだ` | FAIL | same: `"" == "ほんをよんだ"` |
| C12 | no-match input | PASS | — |

`12 cases | 3 passed | 9 failed, exit 9` is exactly §7's prediction
(IMPLPLAN-10:217). Per-case failures also have the predicted causes: C2–C5
empty state vs real state, C6 `0.0f` vs real EOS, C7 `""` vs bytes,
C9–C11 stub-surface concatenation vs real bytes. No STOP-rule deviation.

C1/C8/C12 are vacuous passes against the honest stubs, as predicted
(IMPLPLAN-10:209-211); they were not "fixed".

## 2. Fixture structure (judgment calls)

`SharedFixture` (anonymous namespace) = lazy `static const` singleton,
mirroring IMPLPLAN-10 §5:144-149 and the `score_compat_test.cpp:38-84`
gating pattern **minus** `JumanppExec`/`JumanppConf`:

- members: `JumanppEnv env`, `MorphemeDictionary dict`, `RnnScorer scorer`,
  `ReadingIndex index`, `RnnVocabStats stats`; one `bool` per stage plus
  `ok()` = conjunction.
- ctor order: `env.loadModel(JUMANPP_IME_TEST_MODEL)` →
  `MorphemeDictionary::load` → `RnnScorer::load` → `buildVocabMap(&dict,
  &stats)` → `ReadingIndex::build(dict, &index)`; each stage returns early
  on failure (mirrors `score_compat_test.cpp:57-78`).
- every `TEST_CASE` starts with `REQUIRE(fx.ok())`, so a fixture failure
  surfaces once per case instead of cascading (established Unit-5/8/9
  pattern).
- `const SharedFixture& shared()` returns a `static const` object (as in
  `constraint_test.cpp:48-51`). No mutation is needed after construction.

Observed fixture facts (from `-s` runs; all match IMPLPLAN-10 §5):
`stats.total == dict.size() == 1,778,692`, `stats.knownHits == 447,214`,
`stats.knownMisses == 1,331,478` (the probe9 numbers quoted at
IMPLPLAN-10:34-35,155-157).

## 3. Record-class selection (judgment calls)

All ids are derived programmatically; nothing is pinned. Helpers:

- `isUnkMapped(fx, idx)` = `dict.at(idx).rnnId == (uint32_t)scorer.unkId()`
  (`Morpheme::rnnId` is `uint32_t`, `RnnScorer::unkId()` is `int32_t`; the
  cast makes the comparison type-clean).
- `firstKnownHit(fx)`: first index with `!isUnkMapped`.
- `firstKnownMiss(fx)`: first index with `isUnkMapped` **and**
  `normalize(reading(idx))` non-empty (§5:152-154).
- both return the `kNoIndex` sentinel; each case `REQUIRE`s the pick
  succeeded, so a fixture-class regression is diagnostic, not a crash.

Observed live values (not asserted as literals): `firstKnownHit = 0`
(surface `とれる`); `firstKnownMiss = 1` (`rnnId == unkId() == 11`,
normalized-reading length 3). `MorphemeId` is the enumeration index
(`morphemes.cpp:96`), so passing `idx` as `MorphemeId` is sound; the cast is
explicit at each call site.

Reading views: `utf8Of(dic.reading(idx))` = `std::string(sp.data(),
sp.size())` per IMPLPLAN-10 §2.4 (`StringPiece` has no implicit
`string_view` conversion). `codepointLength()` = `normalize(view).size()`
cast to `uint32_t`, computed in the test for every step — as required.

## 4. `checkCandidateStructure` / `checkDecodeStructure` (judgment calls)

`checkCandidateStructure(candidate, input, dict)` implements §6:170-176 for
one candidate:

- `CHECK(!candidate.morphemes.empty())` **only when `input` is non-empty**
  (the plan's "nonempty inputs only" carve-out, so C8 can reuse it).
- `readingConcat == input`: per-morpheme `normalize(dic.reading(id))`
  accumulated as `std::u32string` (no second normalization of the
  concatenation; the plan asks for the per-morpheme concat).
- `candidate.surface == surfaceConcat`: raw `dic.surface(id)` bytes appended
  (not normalized — the surface field can differ from the reading; observed
  C9 concat `きょうはいシャニいく` vs normalized input
  `きょうはいしゃにいく`; the §17.4 auto-verify is about readings).
- `std::isfinite(candidate.score)` and `std::isfinite(candidate.rnn_score)`.

`checkDecodeStructure(result, input, dict)` = `REQUIRE(!result.empty())`,
one `INFO`-tagged structural check per candidate, then the §10.3 pairwise
`surface != surface` distinctness checks.

Smoke-case assertion detail (C8–C11):

- the input is `normalize(<UTF-8 literal>)` computed by the test; C9–C11
  also `REQUIRE(!input.empty())` — no hand-counted codepoints anywhere.
- `ConversionOptions{}` is passed untouched (defaults beam 64 / nbest 10;
  no field is pinned).
- C8 additionally pins `result.size() == 1`, `surface == ""`,
  `morphemes.empty()` (no score pin).
- C9/C11 assert `result.size() >= 1`; C10 adds `result.size() <= 10` (the
  nbest cap). No ranking assertion anywhere (§14).

C12: probe `U"\u0660\u0660\u0660"` is round-tripped through
`toUtf8` + `normalize`, then gated by
`REQUIRE(index.commonPrefixSearch(input, 0).empty())` before asserting
`decode(...).empty()`. Recentering the probe on the index itself satisfies
§5:161-164's "verify by `index.exactSearch`-style reasoning".

## 5. Assertion ordering (deliberate, for the exit-code shape)

In every delegation case the first failing assertion is a `REQUIRE`
(state-hidden equality in C2–C5, BOS `finish` equality in C6, byte equality
in C7), so a failing case aborts after exactly one failed assertion. This
makes `12 | 3 | 9` and `EXIT=9` hold regardless of Catch2's pass/fail
accounting, and matches the Unit-9 RED convention. All secondary
assertions (`lastId`, `score`, `finish(mid)`, non-emptiness) are `CHECK`s
that execute at GREEN.

Two non-vacuity guards were added, both fixture-derived, not adapter-pinned:

- C2 `REQUIRE(!expected.hidden.empty())` — a direct `initialState()` on the
  loaded scorer yields a non-empty hidden vector, so the equality cannot
  pass as `{} == {}` (IMPLPLAN-10 §5:145-149 gates that the scorer loaded).
- C5 `REQUIRE(from2.lastId != 0)` — §6:188-191 explicitly wants the
  `lastId != 0` mid-chain context; the state comes from the real scorer, not
  the adapter, so it passes at RED and only guards GREEN meaningfulness.

## 6. Plan ambiguities / errors (recorded, not fixed)

1. **No-match probe literal is mis-encoded in the plan.**
   IMPLPLAN-10:162 writes the probe as `U"۶۶۶"` while the same line calls it
   the "U+0660-class probe". The rendered glyph is U+06F6 (EXTENDED
   ARABIC-INDIC DIGIT SIX), not U+0660 (ARABIC-INDIC DIGIT ZERO). The
   verified Unit-3/Unit-8 probe is `U"\u0660\u0660\u0660"`
   (`tests/constraint_test.cpp:212`, `tests/reading_index_test.cpp:100`).
   I used the U+0660 escape form and additionally gate on
   `commonPrefixSearch(...).empty()`, so the case does not depend on which
   codepoint the plan intended. Plan text left as-is.

2. **§7's wording for C8 is imprecise.** IMPLPLAN-10:209-210 says the
   empty-input case "needs no scorer output". In fact `BeamDecoder::decode`
   calls `scorer.initialState()` (`src/decoder/beam_decoder.cpp:98`) and
   `scorer.finish(...)` for the empty candidate's score
   (`src/decoder/beam_decoder.cpp:154`); C8 passes against the stub only
   because it pins no score and `0.0f` is finite. This does not change the
   predicted shape, but GREEN must not infer that C8 exercises no scorer
   call.

3. **§6:194-196's "and is nonempty" for C7 is not independently provable
   from the adapter.** The dictionary enumeration skips empty surface
   strings (`src/dictionary/morphemes.cpp:61`), so the chosen records are
   non-empty by construction; the `CHECK(!actual.empty())` therefore only
   re-asserts a fixture property. Kept as specified, ordered after the
   content `REQUIRE`.

No other §5/§6 fact contradicted the live model or the plan.

## 7. Deviations from the plan

None in test content. The suite's RED shape matches §7 exactly
(12 | 3 passed | 9 failed, exit 9). No lead-owned file was modified.
