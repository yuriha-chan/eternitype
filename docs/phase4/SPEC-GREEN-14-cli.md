# SPEC-GREEN — Unit 14: CLI `jumanpp-ime` (design §14)

Binding delegation spec for the GREEN step of the Unit 14 TDD cycle.
RED is complete and honest: 13 cases | 1 vacuous pass (P-C4) | 12
failed, exit=12, only `ime_cli_test` red — verbatim record +
Lead-audit resolution in `docs/phase4/Implementation_Notes.Cli_RED.md`
(read it first: §1 helper contracts, §3 judgment calls — all upheld).

Authoritative plan: `docs/phase4/IMPLPLAN-14-cli.md` — §4.1/§4.2 are the
binding algorithms, AMENDED by §9 (argv[0]-skip contract; JSON key
spellings are contract; escaping applies to every JSON string). §2.4 =
output shapes. Header contract: `include/jumanpp_ime/cli.h` (FINAL —
do not edit).

## 1. Scope — STRICT

- You may edit ONLY: `src/cli/cli.cpp` (replace the honest stubs).
- You must create exactly one report:
  `docs/phase4/Implementation_Notes.Cli_GREEN.md`.
- Everything else is FINAL and Lead-owned: `cli.h`, `main.cpp`
  (already REAL), `tests/cli_test.cpp` (the audited RED suite — NEVER
  modify a test to make it pass), CMake, docs, scripts.
- If a case fails for a reason other than your implementation slip
  (i.e. a plan contract looks wrong against live behavior), STOP and
  escalate in the report. Never rewire the suite or weaken a check.

## 2. parseCliArgs (IMPLPLAN-14 §4.1 + §9)

- `argv[0]` is the program name and is NEVER parsed; the scan starts at
  index 1. `argc` ≤ 1 → the missing-`--model` error.
- Sequential scan. Value flags: `--model`, `--cache`, `--beam`,
  `--nbest`, `--unknown-penalty`, `--rnn-weight`, `--linear-weight`,
  `--local-weight` — each consumes the NEXT slot as its value (missing
  at argv end → error). Boolean flag: `--json`. Any other token starting
  with `--` (including a bare `--`) → unknown-flag error. Every other
  token is positional; a SECOND positional → error.
- Numbers: `std::strtol` / `std::strtod` with FULL-STRING validation
  (endptr must land on the string terminator; check errno). beam/nbest
  must be ≥ 1 (0 is a usage error — convert would silently return {});
  store them as `size_t` into `args.options.beam_width` / `.nbest`.
  Floats (penalty/weights) must be finite (`std::isfinite`; `"nan"`
  parses via strtod and must be rejected).
- Repeated flags: LAST occurrence wins (assign on each occurrence).
- Every error message names the offending token; the missing-`--model`
  message must contain "model" (P-C3 CHECKs it).
- Return `Status::InvalidParameter() << "..."` on every error path.

## 3. runCli (IMPLPLAN-14 §4.2 + §9)

- `args.has_input`: convert `args.input` once, write one block, return 0.
  Otherwise: `std::string line; while (std::getline(in, line))` — convert
  each line (EMPTY LINE INCLUDED — total-function contract) and write
  one block per line. No model reload anywhere in this function (the
  engine reference is already loaded; §14 line 574).
- Plain block: `out << cand.surface << '\n'` per candidate, in order.
- JSON block: single-shot = PRETTY (2-space indent); stdin mode =
  COMPACT JSONL — one object per line, NO internal newline.
  Design-verbatim shape, EXACT key spellings (§9 contract):
  `{"input": <raw CLI input string>, "candidates": [{"surface": ...,
  "morphemes": [<surfaceOf per id>], "score": ..., "rnn_score": ...,
  "linear_score": ..., "local_score": ...}, ...]}`
  - `"morphemes": [` literally in the pretty form: exactly one space
    after that colon, none before.
  - morpheme strings = `engine.surfaceOf(rawInput, id)` per candidate
    id, where rawInput is THIS block's CLI input (raw, not normalized).
  - Escape EVERY JSON string (input echo + surface + morpheme
    surfaces): `"` → `\"`, `\` → `\\`, any byte < 0x20 → `\uXXXX`
    (lowercase or uppercase hex both fine — the suite is form-agnostic
    except the two char-literal witnesses); raw UTF-8 bytes pass
    through untouched. R-C6's witnesses ride the input echo; R-C6's
    third sub-run requires NO raw 0x09 byte anywhere in the output.
  - Scores: stream the float fields as-is (default ostream precision;
    nothing pins number formatting).
- `out.flush()` after each block (pipe friendliness). On success never
  write to `err`; ALWAYS return 0 (writes never fail the run).
- Re-entrancy: everything per-call, no static/global state.

## 4. Expected observation (BUILD-OK gated — a failed ninja build
leaves the STALE test binary)

- `ime_cli_test`: 13 cases, 107 assertions, 0 failures, exit 0 (39 was
  the RED count — at GREEN the early output REQUIRE gates open, so the
  per-candidate CHECK loops execute). Suite
  wall ≈ 7–10 s (fixture loads the engine once ≈ 5.8 s; converts are
  milliseconds each).
- Full `ctest`: 13/13 targets green.
- Working directory: /workspace/jumanpp-ime. Commands:
  `export PATH="$HOME/.local/bin:$PATH" && cmake --build build/ime -j2
  && echo BUILD-OK && ./build/ime/ime_cli_test; echo exit=$?`
  then `ctest --test-dir build/ime --output-on-failure`.
  Catch2 v2 exit code = failed-ASSERTION count.

## 5. Report contents (Implementation_Notes.Cli_GREEN.md)

1. Deviations from §2/§3 if any (none expected); judgment calls with
   line references.
2. Observed GREEN verbatim (case/assertion counts, exit code, ctest
   tail).
3. Any case that needed more than one implementation iteration — what
   failed, what you changed.
