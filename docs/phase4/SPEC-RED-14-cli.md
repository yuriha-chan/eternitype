# SPEC-RED — Unit 14: CLI `jumanpp-ime` (design §14) + engine-only RSS vehicle

Binding delegation spec for the RED step of the Unit 14 TDD cycle.
Skeleton is COMPLETE and verified (BUILD-OK; ctest 13/13 with the new
`ime_cli_test` passing 0 assertions; `jumanpp-ime` binary exists, exits 1
with usage at the stub): the public API of IMPLPLAN-14 §3 exists verbatim
in `include/jumanpp_ime/cli.h`, `src/cli/cli.cpp` holds honest stubs
(blanket non-Ok `parseCliArgs`; `runCli` → 0, no output), `main.cpp` is
REAL (thin: parse → load once → runCli; exit 1 usage / 2 load-failure),
`scripts/measure_rss.sh` exists (Lead's §18 vehicle, not yours to touch).
Your job: write the failing suite, observe it fail honestly, and report.

Authoritative plan: `docs/phase4/IMPLPLAN-14-cli.md` — §6 is the binding
test matrix (finalized below), §2 the settled contracts, §5 ground truth.
Read it FIRST. TDD RED rules: `/etc/opencode/skills/TDD/RED.md`.

## 1. Scope — STRICT

- You may edit **ONLY** this test file: `tests/cli_test.cpp`
  (replace the placeholder entirely).
- You must **create** exactly one report file:
  `docs/phase4/Implementation_Notes.Cli_RED.md`
- Everything else is Lead-owned and FINAL: `include/jumanpp_ime/cli.h`,
  `src/cli/cli.cpp`, `src/cli/main.cpp`, every other source/header,
  `CMakeLists.txt` (targets `jumanpp-ime` + `ime_cli_test` exist),
  `scripts/measure_rss.sh`, docs, probes.
- House test conventions: Catch2 v2 via `catch.hpp`; live-gated cases
  REQUIRE the fixture load FIRST (per-case diagnostics, engine_test
  pattern); Japanese only as quoted test data.
- NEVER pin rankings, exact surfaces of conversion inputs, or score
  magnitudes (§14: the design's output example is explicitly
  illustrative). The in-test `engine.convert(...)` comparison IS the
  expectation source for R cases (faithful relay, not hardcoded strings).

## 2. The cases (IMPLPLAN-14 §6 verbatim — final form)

Fixture: lazy singleton (Catch2 v2 sequential) loading ONE
`ConversionEngine` via `ConversionEngine::load(ModelConfig{
JUMANPP_IME_TEST_MODEL, "", 3.0f}, &eng)`; expose `bool loaded` +
`const ConversionEngine& engine()` — exactly the engine_test pattern.
P cases are pure (no engine). R cases REQUIRE `fx.loaded` first.

`runCli` is called with `std::istringstream` in / `std::ostringstream`
out/err; capture the return value (REQUIRE == 0) then assert on
`out.str()`. Build `CliArgs` DIRECTLY in tests for R cases (set
`model_path` to anything — runCli never loads; set `has_input`/`input`
or feed the `istringstream` for stdin mode).

- **P-C1** full flag set + positional
  (`--model M --beam 32 --nbest 5 --json --cache C --unknown-penalty 2.5
  --rnn-weight 0.5 --linear-weight 1.5 --local-weight 0.75 READING`):
  Ok; every field parsed verbatim (beam==32, nbest==5, json==true,
  cache=="C", penalty==2.5f, weights 0.5/1.5/0.75, has_input, input).
- **P-C2** defaults (`--model M READING` only): beam==64, nbest==10,
  weights 1/0/1, penalty==3.0f, cache=="", json==false, has_input.
- **P-C3** missing `--model` (no other flags, one positional): non-Ok
  (REQUIRE_FALSE) + CHECK the Status message mentions "model".
- **P-C4** bad invocations, each: CHECK_FALSE(isOk) + INFO(label), no
  abort: unknown flag `--wat`; bare `--`; missing value
  (`--beam` at argv end); bad int `--beam x`; `--beam 0`; `--nbest 0`;
  non-finite `--rnn-weight nan`; two positionals. (8 inputs.)
- **P-C5** repeated `--beam 8 --beam 24`: Ok; beam==24 (last wins).
- **R-C1** single-shot plain きょうはいしゃにいく (default options):
  runCli==0; in-test `engine.convert(same, opts)` gives `cands`;
  #output lines == cands.size(); line i == cands[i].surface.
- **R-C2** single-shot --json same input: runCli==0; trimmed output
  starts `{` ends `}`; exactly one `"input":`; `"surface":` count ==
  cands.size(); `"score":` count == cands.size(); `"morphemes": [`
  present.
- **R-C3** stdin plain: `istringstream` with `はし\nきょうはいしゃにいく\n`;
  has_input=false: runCli==0; output lines == concat of the two in-test
  candidate surface vectors, in order.
- **R-C4** stdin --json: same two input lines: runCli==0; output has
  EXACTLY 2 lines (split on '\n', ignore a single trailing empty from
  the final newline); each line starts `{` and ends `}` (compact JSONL,
  no internal newline).
- **R-C5** stdin plain with just `"\n"` (one empty line): runCli==0;
  out == exactly one empty line (the one empty-surface candidate —
  E-C13 contract: 1 candidate, empty surface).
- **R-C6** escaping witnesses, single-shot --json, three sub-runs:
  input `"\""` → out contains the 2-char sequence `\"`; input `"\\"` →
  out contains `\\`; input `"a\tb"` (raw tab byte) → out contains NO
  raw 0x09 byte (escape-form-agnostic: \t or \u0009 both legal).
- **R-C7** stdin plain with `"\xff\xfe\x80"` line: runCli==0; ≥1 output
  line (total function; E-C16 contract; NO crash).
- **R-C8** `options.nbest = 2`, single-shot plain きょうはいしゃにいく:
  runCli==0; #lines == in-test nbest=2 convert's candidate count (≤2).

Helper for line-splitting is yours to write once (trim ONE trailing
newline before splitting, per §2.4's one-newline-per-block contract).

## 3. Predicted honest RED (IMPLPLAN-14 §6 final block)

- FAIL (12 cases): P-C1, P-C2, P-C5 (Ok expected; stub blanket non-Ok);
  P-C3 (REQUIRE_FALSE passes vacuously; the message-mentions-model CHECK
  fails against the stub's generic message); R-C1..R-C8 (fixture gate +
  runCli==0 REQUIRE pass; the first output-shape assertion fails — the
  stub writes nothing).
- PASS vacuous (1): P-C4 (all 8 CHECK_FALSEs hold against the blanket
  non-Ok; regression-bearing after GREEN).
- Exit code ≈ 12 (Catch2 v2: failed-ASSERTION count; one per failing
  case). ctest: 12/13 targets green, `ime_cli_test` red — by design.
- If your observation deviates from this table, report the deviation
  verbatim in §2 of your report and do not "fix" anything outside your
  file scope to match it.

## 4. Rules of engagement

- Working build command (BUILD-OK gate before EVERY observation — a
  failed ninja build leaves the STALE test binary):
  `export PATH="$HOME/.local/bin:$PATH" && cmake --build build/ime -j2 &&
  echo BUILD-OK && ./build/ime/ime_cli_test; echo exit=$?`
- R cases need the fixture: ONE engine load ≈ 5.8 s (memory-only index);
  converts are milliseconds except きょうはいしゃにいく ≈36 ms. Suite
  wall ≈ 7–10 s once green; at RED everything past the gates fails fast.
- Working directory: /workspace/jumanpp-ime.
- STOP rule (house): if a live observation contradicts IMPLPLAN-14 §5/§6
  (a case fails for a reason OTHER than the stub shapes above, or a
  ground-truth fact is wrong on this model), STOP and escalate in the
  report — never rewire expectations to make RED "look right".
- Include order house style: project headers first (`jumanpp_ime/cli.h`,
  `jumanpp_ime/engine.h`, `jumanpp_ime/normalize.h` as needed), then
  `catch.hpp`, then std.
- Report contents (Implementation_Notes.Cli_RED.md):
  1. what you built (fixture + helper design decisions worth recording);
  2. observed RED output VERBATIM (case counts, assertion counts, exit
     code, ctest tail) + deviations from §3 if any;
  3. judgment calls + open questions for the Lead audit.
