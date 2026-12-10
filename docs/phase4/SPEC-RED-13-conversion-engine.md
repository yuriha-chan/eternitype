# SPEC-RED — Unit 13: ConversionEngine public API (design §13) + §17.4 conversion tests

Binding delegation spec for the RED step of the Unit 13 TDD cycle.
Skeleton is COMPLETE and verified (BUILD-OK, ctest 12/12 green): the public
API of `IMPLPLAN-13` §3 exists verbatim in `include/jumanpp_ime/engine.h`,
`src/engine/engine.cc` holds honest stubs (`load` valid-path → InvalidState,
its two InvalidParameter contracts are REAL skeleton code; `convert` → `{}`;
helpers → `""`/`{}`; accessors → 0/3.0f), and `tests/engine_test.cpp` is a
placeholder that compiles ("No tests ran"). Your job: write the failing
suite, observe it fail honestly, and report.

Authoritative plan: `docs/phase4/IMPLPLAN-13-conversion-engine.md` — §6 is
the binding test matrix, §5 the live ground truth (probe-verified), §2 the
settled contracts. Read it FIRST. TDD RED rules:
`/etc/opencode/skills/TDD/RED.md`.

## 1. Scope — STRICT

- You may edit **ONLY** this test file: `tests/engine_test.cpp`
  (replace the placeholder entirely).
- You must **create** exactly one report file:
  `docs/phase4/Implementation_Notes.Engine_RED.md`
- Everything else is Lead-owned and FINAL: `include/jumanpp_ime/engine.h`
  (API locked at skeleton), `src/engine/engine.cc` (stubs), every other
  source/header, `CMakeLists.txt` (target `ime_engine_test` exists),
  docs, probes.
- House test conventions: Catch2 v2 via `catch.hpp`; live-gated cases
  REQUIRE the fixture load FIRST (per-case diagnostics, score_compat
  pattern); Japanese only as quoted test data.
- NEVER pin rankings, exact surfaces of the §17.4 inputs, or score
  magnitudes (the two documented exceptions: E-C12's `local_score ==
  -9.0f` — the §11 penalty contract at default — and E-C1's constants).

## 2. The cases (IMPLPLAN-13 §6 verbatim — restated for convenience)

Shared fixture: lazy singleton (Catch2 v2 sequential cases) loading ONE
engine with `ModelConfig{JUMANPP_IME_TEST_MODEL, /*cache_path=*/"",
/*unknown_penalty default*/}`; expose `bool loaded` + `const
ConversionEngine& engine()`. Cases REQUIRE `fx.loaded` (or their own
local load's Ok) FIRST.

The §17.4 auto-check helper (design line 698) — write ONCE, use everywhere:

```cpp
void checkCandidates(const ConversionEngine& eng, std::string_view raw,
                     const std::vector<Candidate>& cands) {
  const auto norm = normalize(raw);
  for (const auto& c : cands) {
    std::u32string readings;
    std::string surfaces;
    for (MorphemeId id : c.morphemes) {
      REQUIRE(id < eng.dictionarySize() + norm.size());
      readings += eng.readingOf(raw, id);
      surfaces += eng.surfaceOf(raw, id);
    }
    REQUIRE(readings == norm);
    REQUIRE(surfaces == c.surface);
  }
}
```

- **E-C1** fixture load: `loaded`; `dictionarySize() == 1'778'692`;
  `unknownPenalty() == 3.0f`.
- **E-C2** `load(ModelConfig{/*model_path=*/"/nonexistent.jppmdl"})` →
  non-Ok Status.
- **E-C3** `load(ModelConfig{/*model_path=*/""})` → non-Ok.
- **E-C4** cache round-trip: path
  `/tmp/opencode/jppime_engine_test_cache.ridx` (follow the
  `reading_index_cache_test.cpp` tempPath pattern: `std::filesystem::remove`
  first, create parent dirs). Engine A with that cfg (local load, NOT the
  shared fixture — default penalty 3.0f) → Ok AND cache file exists after.
  stat mtime → load engine B (same cfg) → Ok; stat mtime again — REQUIRE
  unchanged (proves cache HIT: no rebuild+rewrite); `A.convert("きょうはいしゃにいく",
  default opts)` == `B.convert(same)` — identical candidate vectors
  (surface, score, rnn/linear/local, morpheme ids; plain `==`, no Approx);
  `B.unknownPenalty() == 3.0f`.
- **E-C5** `はし` (default opts): ≥1 candidate; size ≤ nbest; auto-check;
  surfaces pairwise unique.
- **E-C6** `きょうはいしゃにいく`: ≥1; auto-check; ≥1 candidate whose ids
  are ALL `< dictionarySize()` (probe: all 10 are).
- **E-C7** `ほんをよんだ`: ≥1; auto-check.
- **E-C8** `にわにはにわにわとりがいる`: ≥1; ≤ nbest; auto-check.
- **E-C9** `とうきょうだいがく`: ≥1; auto-check.
- **E-C10** `コンピューター` (raw katakana — engine normalizes internally):
  ≥1; auto-check (which thereby asserts readings-concat ==
  `normalize("コンピューター")`); ≥1 all-dictionary candidate (probe: top-1
  single record id 1370238 — do NOT pin the id or the surface).
- **E-C11** `てすとようみとうろくご`: ≥1; auto-check (probe: fully
  dictionary-covered — do NOT require synthetic ids).
- **E-C12** no-match: raw UTF-8 `"\xdb\xb0\xdb\xb0\xdb\xb0"` (U+0660 ×3;
  b8 ground truth: U+0660 never starts any reading): exactly 1 candidate;
  every id `>= dictionarySize()`; `surface == toUtf8(normalize(input))`;
  `local_score == -9.0f` (3 fragments × default 3.0f penalty — §11 wiring
  contract, documented exception to the no-score-pins rule).
- **E-C13** empty input `""`: exactly 1 candidate; empty surface; 0
  morphemes.
- **E-C14** conversion independence: `convert(きょう…)` twice with
  `convert(はし)` in between → the two きょう… results identical (all
  fields, plain `==`).
- **E-C15** options (fixture engine): `nbest=3` → ≥1 and ≤3;
  `nbest=1, beam_width=1` → exactly 1; `nbest=0` → `{}`;
  `beam_width=0` → `{}`.
- **E-C16** invalid UTF-8 `"\xff\xfe\x80"`: total function — exactly 1
  candidate; auto-check holds (normalize passes byte-valued codepoints
  through; readings = the 3 fragments).
- **E-C17** helper defensive contract (fixture engine, input `はし`):
  `surfaceOf("はし", dictionarySize() + 2)` == `""` and
  `readingOf("はし", dictionarySize() + 2)` == `{}` (just past the id
  space); `surfaceOf("", 0)` nonempty (dictionary ids ignore rawReading).

## 3. Predicted honest RED (IMPLPLAN-13 §6.1)

- FAIL (15 cases): E-C1, E-C4–E-C17 — each aborts at its first load-gate
  REQUIRE (`fx.loaded` false / local `load(...).isOk()` false; the stub
  returns InvalidState for every valid model path).
- PASS (2 cases): E-C2, E-C3 (stub returns non-Ok for every load → these
  hold vacuously at RED; regression-bearing after GREEN).
- Exit code = failed-ASSERTION count (Catch2 v2) ≈ 15 (one per gated case,
  aborts at the gate). `ctest`: 12/13 targets green, `ime_engine_test` red
  — by design.
- If your observation deviates from this table, report the deviation
  verbatim in §2 of your report and do not "fix" anything outside your
  file scope to match it.

## 4. Rules of engagement

- Working build command (BUILD-OK gate before EVERY observation — a failed
  ninja build leaves the STALE test binary):
  `export PATH="$HOME/.local/bin:$PATH" && cmake --build build/ime -j2 &&
  echo BUILD-OK && ./build/ime/ime_engine_test; echo exit=$?`
- One engine load ≈ 5 s wall (index build ≈ 4 s of it); E-C4 does two extra
  loads. Expect the suite to take ≈ 15–25 s once green (at RED everything
  aborts at the gates, so the RED run is fast).
- STOP rule (house): if a live observation contradicts IMPLPLAN-13 §5/§6
  (e.g. a case fails for a reason OTHER than the stub gates, or a
  ground-truth value in §5 is wrong on this model), STOP and escalate in
  the report — never rewire expectations to make RED "look right".
- Include order house style: project headers first, `catch.hpp`, then std.
- Report contents (Implementation_Notes.Engine_RED.md):
  1. what you built (fixture + helper design decisions worth recording);
  2. observed RED output VERBATIM (case counts, assertion counts, exit
     code) + deviations from §3 if any;
  3. judgment calls + open questions for the Lead audit.
