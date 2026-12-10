# SPEC-GREEN-rename — Full rename jumanpp-ime → eternitpe

## 0. Task and authority

Rename OUR project's identifiers from `jumanpp-ime` to `eternitpe`, per the User's two directives (2026-12-10):

1. "please name our engine `eternitpe`" — scope approved by the User: FULL rename = C++ namespace `jumanpp::ime` → `eternitpe`, include dir `include/jumanpp_ime` → `include/eternitpe`, executable + CMake project + `ime_*_test` target names → `eternitpe_*`. (Repo dir is ALREADY renamed to /workspace/eternitpe — no action.)
2. "do not brute force. I think subagent is good at renaming. you should pass the intention, current python script, and clean reset directory (except LICENSE changes) maybe." — the Lead's scripted attempt was reset; YOU do the rename with the Lead's scripts as starting points.

This is a PURE RENAME: behavior must be byte-identical. No score pins, formats, algorithms, or test expectations may change. You do NOT commit — the Lead audits and commits.

## 1. Starting state (verified firsthand)

- Working tree CLEAN at commit `60591a7` (Apache-2.0 applied). Old identifiers are live again.
- Our code: 11 headers in `include/jumanpp_ime/`, sources under `src/{util,dictionary,scorer,constraint,decoder,engine,cli}` (+ `src/dictionary/le_bytes.h`), 14 files in `tests/`. `LICENSE`, `NOTICE`, `README.md`, `docs/SETUP.md` exist.
- Site inventory (our tree, excluding `third_party/` and `docs/phase*/`): `jumanpp::ime` 78 sites; `jumanpp_ime` 84; `jumanpp-ime` 10; `namespace jumanpp` 54 (incl. shared blocks, see §3.5); `ime_[a-z]*_test` 51; `add_executable` 14. All targets in root `CMakeLists.txt` (single file; no tests/CMakeLists.txt): `project(jumanpp_ime CXX)` line 2, 13 × `ime_*_test`, `add_executable(jumanpp-ime ...)` line 326.
- `build/eternitpe/` retains compiled jpp objects from the reset attempt (jpp_core complete, others partial) — reconfigure in place to reuse them; if configure acts weird, wipe `build/eternitpe` and reconfigure (full jpp rebuild ~10–15 min, acceptable).
- Starting scripts (Lead's, with KNOWN DEFECTS — review/fix, do not trust blindly): `/tmp/opencode/rename_eternitpe.py`, `/tmp/opencode/qualify_jpp_names.py`.

## 2. Rename map (what becomes what)

| Old | New |
|---|---|
| `project(jumanpp_ime CXX)` | `project(eternitpe CXX)` |
| include dir `include/jumanpp_ime/` (+ ALL `#include "jumanpp_ime/..."` and any `-I`/include refs) | `include/eternitpe/` |
| `namespace jumanpp::ime { ... }` (and `jumanpp::ime::` refs) | `namespace eternitpe { ... }` |
| CMake test targets + add_test names: `ime_normalize_test`, `ime_morphemes_test`, `ime_reading_index_test`, `ime_cache_test`, `ime_rnn_test`, `ime_rnn_step_test`, `ime_score_compat_test`, `ime_constraint_test`, `ime_decoder_test`, `ime_adapters_test`, `ime_unknown_test`, `ime_engine_test`, `ime_cli_test` | `eternitpe_<same suffix>_test` (13 targets) |
| executable `jumanpp-ime` (add_executable + any references) | `eternitpe` |
| README.md + docs/SETUP.md current-facing text (binary name, include paths, build commands, test names) | updated to `eternitpe` equivalents |
| usage/help text in `src/cli/cli.cpp` if it embeds the old binary name | `eternitpe` |
| `scripts/measure_rss.sh` if it hardcodes old binary/build paths | updated |
| `.gitignore` only if it names old paths | updated |

NOT renamed / NOT touched:
- `third_party/` — never.
- `docs/phase*/` and `docs/patches/` — HISTORICAL RECORDS; they keep old-path/old-name text (User-approved policy).
- `LICENSE`, `NOTICE`, and license-attribution wording in README — the Lead handles a separate license-correction commit AFTER this rename; do not edit attribution.
- Cache byte format: framing `"JPPIME"`, format/identity bytes, `kNormalizationVersion` — UNCHANGED (tests pin them; existing cache files stay valid).
- jpp's own names (`jumanpp::core`, `jumanpp::Status`, etc.) — obviously never.

## 3. Compile hazards (observed across 3 failed builds; all firsthand)

1. **Parent-scope resolution loss.** Our code previously lived inside `namespace jumanpp::ime`, so ~331 unqualified jpp names resolved via the enclosing `jumanpp` namespace. Under `namespace eternitpe` they break (first errors at morphemes.h:68/75/86). Survey: `Status` 112 sites/12 files; `StringPiece` 33/10; `core::` 40/8; `util::` 41/1 (rnn_scorer.cpp); `rnn::` 8/1; `jumandic::` 2/1; typedefs `u8/u16/u32/u64/i8/i16/i32/i64` ~90/8. (`dic::` was survey-inflated — real uses flow through `core::`.)
2. **`u8"..."` string-literal prefixes** (34 sites, tests) must NEVER be qualified — `jumanpp::u8"…"` is invalid. Exclude literal prefixes from any qualification pass.
3. **`le_bytes.h` member functions named `u8()/u16()/u32()/u64()/i8()/i16()/i32()/i64()`** (33 call sites) — member names must never be qualified (jpp typedefs are types, never callable). Exclude member-call sites.
4. **jpp macro expansion (BLOCKER, small:)** `JPP_RETURN_IF_ERROR` (third_party/jumanpp/src/util/status.hpp:79-129) expands an UNQUALIFIED `Status __status__` token inside OUR namespace. Only TWO TUs use these macros: `src/dictionary/reading_index_cache.cpp` and `src/engine/engine.cc` (verified by grep, m1109). Fix: per-TU `using jumanpp::Status;` (safe in .cpp after includes) in both. Grep once more for any other `JPP_*` macro users before declaring done.
5. **Shared namespace blocks.** 3 headers (`engine.h`, `morphemes.h`, `rnn_scorer.h`) share one `namespace jumanpp {` block with jpp fwd-declarations. After renaming, early-close the jpp block (`}  // namespace jumanpp`) right after the fwd-decls, then open `namespace eternitpe {`. (Verified-correct forms existed in the reset attempt.)

## 4. Strategy (Lead's decision, micro-tactics yours)

- HEADERS: fully qualify every jpp name (`jumanpp::Status`, `jumanpp::StringPiece`, `jumanpp::core::...`, `jumanpp::u32`, ...). NEVER add namespace-scope `using`-declarations to headers.
- TUs (.cpp/.cc): after includes, add targeted using-declarations for the jpp names that TU actually uses (`using jumanpp::Status;` etc.). This mirrors the macro fix, keeps the diff small and reviewable. Compiler errors enumerate the needed names — the efficient loop is: rename → configure/build → read FULL error log → fix sites → repeat.
- Existing intra-TU `using namespace jumanpp::core::analysis;`-style directives: keep them working (they are unaffected by our rename — they refer to jpp namespaces), but beware `rnn::` ambiguity (jumanpp::rnn vs core::analysis::rnn) — fully qualify `jumanpp::rnn::mikolov::` where needed (Unit-5 lesson).

## 5. Working commands (verified in this env)

```bash
export PATH="$HOME/.local/bin:$PATH"
cd /workspace/eternitpe
cmake -S . -B build/eternitpe -G Ninja -DCMAKE_BUILD_TYPE=Release   # root CMakeLists embeds all jpp settings
cmake --build build/eternitpe -j 2 > /tmp/opencode/build_rename.log 2>&1 && echo BUILD-OK
ctest --test-dir build/eternitpe -j 2 --output-on-failure
./build/eternitpe/eternitpe --model third_party/jumanpp/model/jumandic.jppmdl "きょうはいしゃにいく"
```

Process rules (each violated at real cost before):
- Build with FULL log redirect; NEVER observe through `cmd | tail -N` (truncated pipes hid real errors twice and once reported a bogus exit).
- A failed ninja build leaves STALE binaries that can pass tests — gate every test run on BUILD-OK (`&&`, not `;`).
- Long builds: background shells still enforce their timeout — use ≥3600000 ms.
- CMake target names with hyphens are fine under Ninja.

## 6. Acceptance gates (all required, observe each firsthand)

1. Configure + BUILD-OK (full log clean).
2. `ctest` 13/13 targets ALL PASS (same suites, same expectations — totals should match pre-rename: 14+12+12+12+12+12+12+13+12+16+12+12+17 CLI cases etc.; if ANY test expectation was edited to pass, that is a violation — revert it and fix the rename instead).
3. Smoke (plain): the command in §5 prints 10 candidate lines, top line `今日は医者に行く`, exit 0.
4. Smoke (--json): same input with `--json` emits one pretty JSON object with `input`, `candidates` array with `surface`/`morphemes`/`score`/`rnn_score`/`linear_score`/`local_score`.
5. `git status` shows ONLY intended files modified (no third_party/, no LICENSE/NOTICE, no docs/phase*/).

## 7. Reporting

Write `docs/rename/Implementation_Notes.Rename_GREEN.md`:
- per-hazard resolutions (§3.1–§3.5) with the final approach taken;
- the qualification/using decision per TU (one line each);
- observed build + ctest output (paste the ctest summary);
- smoke outputs (plain top-1 line + JSON first candidate);
- any deviation from this spec, with rationale.
Do NOT `git commit` — the Lead audits, then commits.

## 8. STOP rules

- If a test would only pass by CHANGING an expectation/pin → STOP, report (that means the rename broke behavior — a real defect, not a test problem).
- If jpp source under `third_party/jumanpp/` appears to need modification → STOP, report (forbidden).
- If you cannot reach BUILD-OK after exhausting the hazard classes → STOP, report the full log's first errors and your analysis. Do not invent new hazard fixes blindly.
