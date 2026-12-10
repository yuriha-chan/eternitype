# Implementation Notes — Rename GREEN (jumanpp-ime → eternitpe)

Task: `docs/rename/SPEC-GREEN-rename.md` (PURE RENAME, behavior byte-identical).
Working tree: `/workspace/eternitpe`, started CLEAN at `60591a7`. **Not committed** —
the Lead audits and commits.

## Outcome

- Configure + build: **BUILD-OK** (full log, exit 0, 127 steps, no warning from our code).
- `ctest`: **13/13 targets PASS** (183 test cases / 9,973 assertions; see §Tests). No test expectation edited.
- Smoke (plain): 10 candidate lines, top `今日は医者に行く`, exit 0.
- Smoke (`--json`): valid pretty JSON, `input` + `candidates[10]` each with
  `surface`/`morphemes`/`score`/`rnn_score`/`linear_score`/`local_score`.
- `git status`: only intended files (headers renamed `include/jumanpp_ime/` →
  `include/eternitpe/`, sources, `CMakeLists.txt`, docs, `scripts/`). No
  `third_party/`, `LICENSE`, `NOTICE`, `docs/phase*/`, `docs/patches/`, `docs/rename/`.

## Rename map (what changed)

| Old | New |
|---|---|
| `project(jumanpp_ime CXX)` | `project(eternitpe CXX)` |
| `include/jumanpp_ime/` + `#include "jumanpp_ime/..."` | `include/eternitpe/` + `"eternitpe/..."` |
| `namespace jumanpp { namespace ime {` / `jumanpp::ime::` | `namespace eternitpe {` / `eternitpe::` |
| `ime_<suffix>_test` ×13 (targets + add_test names) | `eternitpe_<suffix>_test` |
| `add_executable(jumanpp-ime ...)` + usage/help text | `eternitpe` |
| `JUMANPP_IME_TEST_MODEL` | `ETERNITPE_TEST_MODEL` |
| `build/ime` in docs/scripts | `build/eternitpe` |
| README, docs/SETUP (current-facing) | eternitpe equivalents |

Unchanged by design: cache framing `"JPPIME"`, `kNormalizationVersion`,
`ReadingIndexIdentity::jumanppVersion` (a field name), all jpp names
(`jumanpp::core`, `jpp_core`, …), `LICENSE`/`NOTICE`, `docs/phase*/`,
`docs/patches/`.

## Per-hazard resolutions (§3)

### §3.1 Parent-scope resolution loss (jpp names formerly resolved via `jumanpp::`)
- **Headers**: every jpp name fully qualified (`jumanpp::Status`,
  `jumanpp::StringPiece`, `jumanpp::core::…`, `jumanpp::jumandic::…`). No
  namespace-scope `using` added to any header.
- **TUs**: targeted using-declarations / namespace aliases after the include
  block (see per-TU table below). This mirrors the macro fix and keeps the diff
  small.

### §3.2 `u8"..."` string-literal prefixes
Qualification was applied to public headers only; none contain `u8` literals.
Test TUs (which hold all 33 `u8"…"` literals, in `normalize_test.cpp`) were
**not** run through the qualifier, and the qualifier regex also refuses `u8`
followed by `"`. Literal prefixes untouched.

### §3.3 `le_bytes.h` member functions `u8()/…/i64()`
`src/dictionary/le_bytes.h` was excluded from qualification entirely (it needs
no jpp type names; it uses std `<cstdint>` types). The 4 member definitions and
all 28 member-call sites (`reader.u32()` etc. in
`reading_index.cpp`/`reading_index_cache.cpp`) are untouched — the qualifier
skips `.uN`/`->uN` (lookbehind on `.` and `>`).

### §3.4 `JPP_RETURN_IF_ERROR` macro expansion (blocker)
Grep confirms only two TUs use `JPP_*` macros:
`src/dictionary/reading_index_cache.cpp` (2 sites) and `src/engine/engine.cc`
(6 sites). Both received `using jumanpp::Status;` after includes (also needed by
their ordinary `Status` uses). No other `JPP_*` user exists in our tree.

### §3.5 Shared namespace blocks (`engine.h`, `morphemes.h`, `rnn_scorer.h`)
Each now early-closes the jpp block (`}  // namespace jumanpp`) right after the
forward declarations, then opens `namespace eternitpe {`. The single trailing
closer becomes `}  // namespace eternitpe`.

## Qualification / using decision per TU (one line each)

| TU | decision |
|---|---|
| `src/cli/cli.cpp` | `using jumanpp::Status;` |
| `src/cli/main.cpp` | none (alias `namespace jime = eternitpe;` only) |
| `src/constraint/constraint.cpp` | none (no jpp names) |
| `src/constraint/unknown.cpp` | `using jumanpp::StringPiece;` |
| `src/decoder/adapters.cpp` | `using jumanpp::StringPiece;` |
| `src/decoder/beam_decoder.cpp` | none (no jpp names) |
| `src/util/normalize.cpp` | none (no jpp names) |
| `src/dictionary/morphemes.cpp` | `using jumanpp::Status; using jumanpp::StringPiece; namespace core = jumanpp::core; namespace jumandic = jumanpp::jumandic;` |
| `src/dictionary/reading_index.cpp` | `using jumanpp::Status; using jumanpp::StringPiece;` |
| `src/dictionary/reading_index_cache.cpp` | `using jumanpp::Status; using jumanpp::StringPiece; namespace core = jumanpp::core;` (macro TU) |
| `src/engine/engine.cc` | `using jumanpp::Status; using jumanpp::StringPiece; namespace core = jumanpp::core;` (macro TU) |
| `src/scorer/rnn_scorer.cpp` | `using jumanpp::i32; using jumanpp::u32; using jumanpp::Status; using jumanpp::StringPiece; namespace core/util/rnn = jumanpp::…;` |

`le_bytes.h` (internal header under `src/`) has no jpp names → no qualification.
Headers under `include/eternitpe/` are fully qualified (no `using`).

## Proof the change is purely mechanical (no behavior edits)

For every source file, `current == rename(HEAD)` (plus `qualify(...)` for public
headers, plus the documented using-block for the 8 TUs). Automated checks:

- **tests/**: all 15 `.cpp`/`.hpp` files — **0 mismatches** vs
  `rename(HEAD)` (proves no test case/expectation changed: every `CHECK`/`REQUIRE`
  line is byte-identical modulo `jumanpp::ime`→`eternitpe`,
  `JUMANPP_IME_TEST_MODEL`→`ETERNITPE_TEST_MODEL`, include paths, `argv[0]`).
- **src/ + include/**: 24 files — **0 mismatches** vs
  `rename(HEAD)` [+ `qualify` for headers] [+ documented using-block].
- **CMakeLists.txt, README.md, docs/SETUP.md, docs/TASKS.md,
  docs/CONSULTATION.md, scripts/measure_rss.sh**: **0 mismatches** vs `rename(HEAD)`.

## Build

```sh
export PATH="$HOME/.local/bin:$PATH"
cmake -S . -B build/eternitpe -G Ninja -DCMAKE_BUILD_TYPE=Release   # reconfigured in place
cmake --build build/eternitpe -j 2 > /tmp/opencode/build_rename.log 2>&1   # exit 0
```

Full log: 1603 lines, `[127/127]` reached, exit 0. The only diagnostics are
pre-existing deprecation warnings from
`third_party/jumanpp/src/util/assert.h` (`std::uncaught_exception`); **zero**
warnings/errors from our code. `build/eternitpe` was reconfigured in place and
reused the prior jpp objects (no wipe needed).

## Tests

`ctest --test-dir build/eternitpe -j 2 --output-on-failure` (gated on build
exit 0), summary:

```text
 1/13 Test  #1: eternitpe_normalize_test .........   Passed    0.00 sec
 2/13 Test  #3: eternitpe_reading_index_test .....   Passed    6.08 sec
 3/13 Test  #2: eternitpe_morphemes_test .........   Passed   14.88 sec
 4/13 Test  #5: eternitpe_rnn_test ...............   Passed    1.78 sec
 5/13 Test  #6: eternitpe_rnn_step_test ..........   Passed    0.03 sec
 6/13 Test  #7: eternitpe_score_compat_test ......   Passed    6.41 sec
 7/13 Test  #8: eternitpe_constraint_test ........   Passed    6.23 sec
 8/13 Test  #9: eternitpe_decoder_test ...........   Passed    0.00 sec
 9/13 Test  #4: eternitpe_cache_test .............   Passed   29.28 sec
10/13 Test #10: eternitpe_adapters_test ..........   Passed    6.70 sec
11/13 Test #11: eternitpe_unknown_test ...........   Passed    6.26 sec
12/13 Test #13: eternitpe_cli_test ...............   Passed    6.82 sec
13/13 Test #12: eternitpe_engine_test ............   Passed   15.15 sec

100% tests passed out of 13
Total Test time (real) =  51.19 sec
```

Per-suite Catch2 counts (cases / assertions):

| suite | cases | assertions |
|---|---|---|
| normalize | 14 | 63 |
| morphemes | 12 | 67 |
| reading_index | 12 | 119 |
| cache | 12 | 117 |
| rnn | 12 | 57 |
| rnn_step | 20 | 1753 |
| score_compat | 13 | 321 |
| constraint | 12 | 5069 |
| decoder | 20 | 233 |
| adapters | 14 | 1004 |
| unknown | 12 | 400 |
| engine | 17 | 663 |
| cli | 13 | 107 |

## Smoke

Plain:

```text
$ ./build/eternitpe/eternitpe --model third_party/jumanpp/model/jumandic.jppmdl "きょうはいしゃにいく"
今日は医者に行く
今日歯医者に行く
今日は医者に逝く
今日歯医者に逝く
きょうは医者に行く
今日は言車に行く
今日は行車に行く
今日はい車に行く
きょうは言車に行く
今日は医者にいく
```
10 stdout lines, top `今日は医者に行く`, exit 0. (stderr carries jpp's usual
`Loaded RNN model header` log line.)

JSON (`--json`), first candidate:

```json
{
  "input": "きょうはいしゃにいく",
  "candidates": [
    {
      "surface": "今日は医者に行く",
      "morphemes": ["今日","は","医者","に","行く"],
      "score": -10.6962,
      "rnn_score": -7.46355,
      "linear_score": 0,
      "local_score": 0
    },
    …
```

10 candidates; keys present as required; top candidate `今日は医者に行く`.

## Deviations / notes for Lead

1. **docs/TASKS.md, docs/CONSULTATION.md were renamed** (titles/one mention),
   matching the Lead's starting script's file set. They are docs/-root project
   ledgers, not `docs/phase*/` cycle records, and are not in the spec's
   not-touched list. If you consider them historical, `git checkout -- docs/TASKS.md
   docs/CONSULTATION.md` reverts these two (2 + 4 lines) with no functional impact.
2. **No reformatting.** A few qualified header signatures now exceed 80 columns
   (e.g. `include/eternitpe/morphemes.h:67`). Left as-is to keep the diff a pure
   rename; no clang-format pass was run.
3. **Two test-source strings renamed mechanically**, not expectations:
   `tests/cli_test.cpp` `argv[0]="jumanpp-ime"` → `"eternitpe"` (label only, not
   asserted), and `tests/morphemes_test.cpp` nonexistent path
   `/nonexistent/jumanpp_ime_bogus_model.jppmdl` → `…/eternitpe_bogus_model…`
   (still nonexistent; behavior identical).
4. **Spec §6.2 listed totals** (14+12+…+17) do not match the observed case
   counts. The byte-level check above (tests == `rename(HEAD)`) proves the suites
   and expectations are unchanged; the observed counts are the pre-rename counts
   by construction.
5. **Not committed**, per spec §7.

## Qualification helper scripts (corrected)

The Lead's starting scripts had the compile-hazard defects from §3. Reviewing
and fixing them produced:
- `/tmp/opencode/rename_eternitpe_fixed.py` — rename + header qualification,
  with `u8"`/member-call/`le_bytes.h` exclusions and per-pattern match counts.
- `/tmp/opencode/verify_exact.py`, `/tmp/opencode/verify_src.py` — byte-level
  proofs that every file equals the mechanical transform of `HEAD`.
