# IMPLPLAN-14 — CLI `jumanpp-ime` (design §14) + engine-only RSS measurement

Unit 14 of Phase 4 (MVP completion). Predecessor: Unit 13 (ConversionEngine,
public API locked in `include/jumanpp_ime/engine.h` — FINAL, this unit only
CONSUMES it). This unit adds the executable named by the design and the
§18 engine-only RSS measurement vehicle.

Design citations (authoritative, /workspace/design.md):
- §14 line 533-539: `jumanpp-ime --model PATH --beam 64 --nbest 10 "きょうはいしゃにいく"`
- §14 line 543-548: plain output = one candidate surface per line
- §14 line 552-570: JSON shape `{input, candidates:[{surface, morphemes:[...]}]}`
- §14 line 572: real JSON ALSO includes each candidate's total + individual scores
- §14 line 574: stdin continuous conversion WITHOUT model reload
- §17.4/§19/§18: RSS/latency metrics ride the real binary (§18 peak RSS,
  engine-only — see b24/b23: the 803 MB probe VmHWM was probe-inflated).

## §1 Objective and scope

- `src/cli/cli.cpp` + `include/jumanpp_ime/cli.h` — testable CLI core.
- `src/cli/main.cpp` — thin entry point (parse → load → run).
- `tests/cli_test.cpp` — live-gated suite (RED target, target `ime_cli_test`).
- CMake: executable target `jumanpp-ime` + test target `ime_cli_test`.
- `scripts/measure_rss.sh` — `/usr/bin/time -v` engine-only RSS measurement
  (smoke test for the real binary doubles as the §18 measurement).
- NOT in scope: ConversionSession (§15, Phase 6), linear scorer (§12 Phase 5 —
  `--linear-weight` parses and plumbs but multiplies 0), parallelism,
  TUI interactivity (committing candidates is §15 business).

## §2 Design decisions (with rationale)

### §2.1 Thin main + pure CliApp over an injected engine

`main.cpp` = parse → load once → run loop. `CliApp::run` takes the loaded
`ConversionEngine&` plus injected streams — so tests reuse ONE fixture engine
(≈5.8 s load once, all cases) and the load-once contract is structural
(main loads once before any line is read; §14 line 574 satisfied by
construction). CliApp never touches disk/argv; it is pure I/O over the
public API. This mirrors the score_compat/engine_test fixture pattern and
keeps the untested sliver at ~15 lines of main().

### §2.2 Flag set (§14 verbatim + §18 readiness)

`--model PATH` (REQUIRED), `--beam N` (default 64 = §13 default),
`--nbest N` (default 10), `--json`, `--cache PATH` (default `""` =
memory-only index), `--unknown-penalty F` (default 3.0f),
`--rnn-weight F` / `--linear-weight F` / `--local-weight F` (defaults
1.0/0.0/1.0 = §13 defaults — the §18 configs A/B/C/D need these overrides),
positional argument = single-shot input; NO positional → stdin mode.

Rationale: design §14 names --model/--beam/--nbest; cache/penalty/weights
are configuration surface already present in ModelConfig/ConversionOptions
(no new mechanisms — §23: the CLI is a shell over existing knobs).
Validation at parse time: beam/nbest must be ≥ 1 (0 would make convert
return `{}` silently — a usage error is better), weights/penalty must be
finite; repeated flags: last wins (documented, simplest); > 1 positional →
usage error.

### §2.3 Exit codes and diagnostics

`Status::Ok` → 0; parse/usage error → 1 (usage text + reason on stderr);
model load failure → 2 (the load Status message on stderr — §2.1 of
IMPLPLAN-13: failures reach the CLI user as a message, not an exception).
Stream I/O errors: stdout/stderr are not checked (the CLI is a pipe citizen;
line-buffered flush at end of each input's output).

### §2.4 Output formats

- Plain: one candidate surface per line (design line 543-548 shape).
- JSON single-shot: design-verbatim pretty shape (2-space indent):
  `{"input": ..., "candidates": [{"surface": ..., "morphemes": [...],
  "score": ..., "rnn_score": ..., "linear_score": ..., "local_score": ...}]}`.
  Score key names mirror the §13 Candidate fields (総合スコア = `score`).
- JSON stdin mode: one COMPACT object per input line (JSONL) — streaming
  machines read it line-by-line; the design's JSON example is single-shot
  (no continuous-mode JSON shape is specified, JSONL is the minimal
  faithful extension; one writer with an indent switch covers both).
- `morphemes` = `engine.surfaceOf(raw, id)` per id (design's example shows
  surface strings, not ids; §17.4 auto-check already guarantees
  concat == candidate.surface).
- Escaping: minimal JSON string escaping — `"` → `\"`, `\` → `\\`,
  control chars < 0x20 → `\uXXXX`; raw UTF-8 bytes pass through
  (JSON is UTF-8; engine outputs are valid UTF-8 or byte-passthrough
  fragments of normalized input — both encode transparently).

## §3 Public API (cli.h — FINAL for the skeleton)

```cpp
// Unit 14 (Phase 4): CLI core (design §14). main.cpp = parse -> load once
// -> CliApp::run; this header is the testable seam. No disk, no argv here.
#pragma once

#include <string>

#include "util/status.hpp"

#include "jumanpp_ime/decoder.h"  // ConversionOptions
#include "jumanpp_ime/engine.h"

namespace jumanpp {
namespace ime {

struct CliArgs {
  std::string model_path;                // --model (REQUIRED)
  std::string cache_path;                // --cache ("" = memory-only)
  float unknown_penalty = 3.0f;           // --unknown-penalty
  ConversionOptions options;              // --beam/--nbest/--{rnn,linear,local}-weight
  bool json = false;                     // --json
  bool has_input = false;                // positional single-shot input?
  std::string input;                     // the single-shot input if has_input
};

// Parses argv into args. Errors: missing --model, unknown flag, missing
// flag value, invalid/non-positive beam/nbest, non-finite floats, > 1
// positional. Last occurrence of a repeated flag wins.
Status parseCliArgs(int argc, const char* const* argv, CliArgs* args);

// §14 conversion loop over an ALREADY-LOADED engine. Single-shot
// (args.has_input): convert once, write, return 0. Otherwise read lines
// from `in` until EOF (continuous mode, no model reload — §14 line 574),
// converting each (empty line included: total-function contract).
// Plain mode: one surface per line. JSON: single-shot pretty (§2.4),
// continuous compact JSONL. Returns 0 on success (writes never fail the
// run; diagnostics use `err`).
int runCli(const CliArgs& args, const ConversionEngine& engine,
           std::istream& in, std::ostream& out, std::ostream& err);

}  // namespace ime
}  // namespace jumanpp
```

`runCli` is a free function (no class state — the loop is stateless I/O).

## §4 Implementation (cli.cpp + main.cpp + CMake + RSS script)

### §4.1 parseCliArgs

`argv[0]` is the program name and is NEVER parsed — the scan starts at
index 1 (`argc` ≤ 1 → the missing-`--model` error). Contract pinned by
the RED suite's `parseArgs` helper (it prepends a dummy `argv[0]`); see
§9.

Sequential scan, no external deps: `--flag value` consumes two slots;
`--json` is boolean; anything starting with `--` and unknown → error;
non-flag token → positional (second one → error). `--` is NOT special
(readings never start with `--`; documented). Numbers: `std::strtol` /
`std::strtod` with full-string + range validation (errno, endptr);
beam/nbest stored via `size_t` after ≥1 check. Error messages carry the
offending token. On error return `Status::InvalidParameter() << ...`.

### §4.2 runCli

```
writeOutput(raw, cands, jsonMode, pretty):
  plain: for each cand: out << cand.surface << '\n'
  json:  one object (pretty or compact per §2.4) with input, candidates,
         each {surface, morphemes[surfaceOf...], score, rnn_score,
         linear_score, local_score}; minimal escaping per §2.4
if (args.has_input): cands = engine.convert(args.input, args.options);
  writeOutput(...); return 0
else: std::string line; while std::getline(in, line):
  cands = engine.convert(line, args.options); writeOutput(..., JSONL if json)
return 0
```

getline keeps raw bytes (invalid UTF-8 passes through — total function,
E-C16 contract). `out.flush()` after each input's block (pipe friendliness).

### §4.3 main.cpp (~15 lines)

```
CliArgs args; auto st = parseCliArgs(argc, argv, &args);
if (!st.isOk()) { err << st.message() << usage; return 1; }
ConversionEngine engine;
auto lst = ConversionEngine::load(ModelConfig{args.model_path,
  args.cache_path, args.unknown_penalty}, &engine);
if (!lst.isOk()) { err << lst.message() << '\n'; return 2; }
return runCli(args, engine, std::cin, std::cout, std::cerr);
```

### §4.4 CMake (root CMakeLists.txt, appended)

`add_executable(jumanpp-ime ...)` = main.cpp + cli.cpp + the SAME 10
library sources as ime_engine_test (engine/adapters/beam_decoder/
constraint/unknown/rnn_scorer/reading_index(+cache)/morphemes/normalize);
same include dirs + link set + no test-model define needed at build time
(model path arrives via argv).
`add_executable(ime_cli_test ...)` = test_main.cpp + cli_test.cpp + cli.cpp
+ the same 10 sources; `JUMANPP_IME_TEST_MODEL` define; link as engine
test; `add_test(NAME ime_cli_test COMMAND ime_cli_test)`.

### §4.5 scripts/measure_rss.sh

`/usr/bin/time -v` does NOT exist in this environment (verified
2026-12-10) — the script uses python3 `resource.getrusage(
RUSAGE_CHILDREN).ru_maxrss` around a single-shot invocation of the
binary (`--model <jppmdl> --beam 64 --nbest 10 "きょうはいしゃにいく"`),
which is the kernel-maintained high-water mark: same metric, no polling
race. The script doubles as the binary's smoke test (exit status +
nonempty stdout checked in-script). Run at close-out; record in
PERF_MEASUREMENT.md §F6 (engine-only RSS at MVP, resolving the b23
probe-inflation caveat).

## §5 Ground truth (live; CLI adds none beyond Unit-13 contracts)

| Fact | Value | Provenance |
|---|---|---|
| きょうはいしゃにいく candidates | 10 (== nbest), all-dictionary, autocheck=1 | probe_engine_run.log |
| はし candidates | ≥1 (7 records) | Unit-8 §5 + probe |
| Empty input via CLI | 1 candidate, empty surface (plain mode: one empty line) | E-C13 |
| Invalid UTF-8 via CLI | total function, 1 candidate | E-C16 |
| Escaping witness | input `"` → all-synthetic candidate whose JSON surface must be `\"`-escaped | E-C12 shape + §2.4 |
| Engine load (CLI path) | same ModelConfig contract as E-C1..E-C4 | Unit 13 |

NEVER pin: rankings, exact surfaces, score magnitudes (§14: the design's
output example is explicitly illustrative, line 541).

## §6 Test matrix (tests/cli_test.cpp; Catch2 v2)

Shared fixture: lazy singleton loading ONE engine (engine_test pattern;
≈5.8 s once). parseCliArgs cases need NO engine (pure).

| Case | Action | Assertions |
|---|---|---|
| P-C1 | full flag set + positional | every Args field parsed verbatim (model/beam/nbest/json/cache/penalty/weights/input) |
| P-C2 | defaults (only --model + input) | beam==64, nbest==10, weights 1/0/1, penalty 3.0f, cache=="", json==false |
| P-C3 | missing --model | non-Ok; message mentions model |
| P-C4 | bad invocations: unknown flag (incl. `--`); missing flag value; bad int; beam 0; nbest 0; non-finite float; two positionals | each: CHECK_FALSE(isOk) + INFO per input (independent negative contracts — no abort) |
| P-C5 | repeated --beam: last wins | Ok; parsed value == last occurrence |
| R-C1 | single-shot plain きょうはいしゃにいく (fixture) | runCli==0 (REQUIRE); #output lines == in-test engine.convert(...).size(); line i == candidate i's surface (order + content = faithful relay, NOT a ranking pin) |
| R-C2 | single-shot --json same input | runCli==0; trimmed output starts `{` ends `}`; one `"input":`; `"surface":` count == candidate count; `"score":` count == candidate count; `"morphemes": [` present |
| R-C3 | stdin plain: はし + きょうはいしゃにいく two lines | runCli==0; lines == concat of the two in-test candidate surface vectors in order |
| R-C4 | stdin --json: two lines → JSONL | runCli==0; exactly 2 output lines; each starts `{` ends `}` (compact, no internal newline) |
| R-C5 | empty line in stdin plain | runCli==0; out == exactly one empty line (the one empty-surface candidate) |
| R-C6 | escaping witnesses: single-shot --json with inputs `"`, `\`, `a\tb` | each runCli==0; quote → output contains the 2-char sequence `\"`; backslash → contains `\\`; tab input → NO raw 0x09 byte in output (escape form-agnostic) |
| R-C7 | invalid UTF-8 `\xff\xfe\x80` stdin plain | runCli==0; ≥1 line (total function, no crash; E-C16 contract) |
| R-C8 | --nbest 2 single-shot | runCli==0; #lines == #candidates of the in-test nbest=2 convert (≤2) |

Predicted RED at skeleton (honest stubs: parseCliArgs → blanket
non-Ok with the "not implemented" message; runCli → 0, no output):
- FAIL (12): P-C1, P-C2, P-C5 (Ok expected, stub non-Ok); P-C3 (non-Ok
  passes vacuously but its message-mentions-model CHECK fails against the
  stub's generic message); R-C1..R-C8 (exit-0 REQUIRE passes at the stub,
  first output-shape assertion fails — no output).
- PASS vacuous (1): P-C4 (non-Ok expected, stub non-Ok; its 7 CHECK_FALSEs
  all hold; regression-bearing after GREEN).
- Exit ≈ 12 (one failed assertion per failing case); ctest 12/13 with
  `ime_cli_test` red by design. R-C9 was folded away (runCli==0 is
  asserted inside every R case where it is meaningful); `--` folded into
  P-C4's unknown-flag list.

## §7 Process

1. Lead skeleton: cli.h (§3 verbatim), cli.cpp honest stubs, main.cpp
   (real — it is 15 lines over FINAL APIs; a stub main cannot exercise
   parse/load), CMake per §4.4, placeholder tests/cli_test.cpp, RSS
   script per §4.5. Gate: BUILD-OK + ctest all green (13 → 14 targets,
   new test target passes with 0 assertions only at this stage —
   consistent with Unit 11/13 skeleton precedent) + `jumanpp-ime`
   binary exists and `--help`-less invocation with missing --model
   exits 1 with usage (manual smoke, since main is real at skeleton).
2. RED delegation (fresh Senior-Programmer): writes tests/cli_test.cpp
   ONLY per §6 + SPEC-RED-14, observes honest RED, reports
   docs/phase4/Implementation_Notes.Cli_RED.md. STOP rule verbatim from
   prior specs.
3. Lead semantic audit (TestCodeReviewer.md; fix myself).
4. GREEN delegation (fresh Senior-Programmer, writer ≠ implementer):
   implements cli.cpp ONLY per §4.1/§4.2; all cases green; ctest 14/14.
5. Lead REFACTOR + full regression + RSS script run (PERF_MEASUREMENT.md
   §F6 entry) + WALKTHROUGH.md phase-4 entry + lean TASKS.md line.

## §8 Out of scope / deferred (with rationale)

- `--help` flag: design §14 does not name it; usage-on-error covers
  discovery. Revisit if §18 harness wants it.
- Output of morpheme READINGS in JSON: not in the design shape (§14 shows
  surfaces only); surfaceOf already serves the auto-check path.
- Streaming/incremental getline with embedded NUL bytes: getline splits on
  `\n`; NUL inside a line passes through as a raw byte (total function);
  documenting rather than special-casing.
- Locale/iconv: none — UTF-8 end to end.
- Binary install/packaging rules: §22 build docs come at Phase 8 wrap-up
  with the deliverables list.

## §9 Corrections (Lead, post-RED audit 2026-12-10)

- §4.1 as amended above: the argv[0]-skip contract was implicit in §3's
  signature but never stated in prose; the RED helper pins it. Added
  after the RED audit, before GREEN.
- §6 P-C4's "(7 inputs.)" annotated flag GROUPS (`--wat` and bare `--`
  are one group); the suite correctly implements EIGHT distinct
  invocations. SPEC-RED-14 §2 wording corrected to "8".
- §2.4 key spellings are CONTRACT, not illustration: the suite
  needle-checks `"input":`, `"surface":`, `"score":` (the leading quote
  in each needle keeps `"rnn_score":`/`"linear_score":`/`"local_score":`
  from inflating the count) and the literal `"morphemes": [` (exactly
  one space after that colon, none before — the only needle that pins
  spacing). GREEN must emit exactly these spellings.
- Escaping applies to EVERY JSON string — the input echo AND candidate
  and morpheme surfaces: synthetic fragments carry raw input bytes (a
  tab in the input reaches candidate surfaces through the fallback),
  and R-C6's third witness requires NO raw 0x09 byte anywhere in the
  output.
