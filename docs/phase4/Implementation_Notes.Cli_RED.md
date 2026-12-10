# Implementation Notes — Cli RED (Unit 14)

Scope honored: only `tests/cli_test.cpp` replaced; this file is the only
created file. No source/header/CMake/doc edits.

## 1. What was built (fixture + helper design decisions)

- **Fixture** `SharedFixture` / `shared()`: verbatim engine_test pattern —
  lazy static singleton, one `ConversionEngine::load(ModelConfig{
  JUMANPP_IME_TEST_MODEL, "", 3.0f}, &eng)`, `bool loaded` +
  `const ConversionEngine& engine()`. Every R case starts with
  `REQUIRE(fx.loaded)` (per-case live gating). P cases touch no engine.
- **`parseArgs(tokens, &args)`**: prepends `argv[0] = "jumanpp-ime"` so
  `argv[0]` is always present, appends the listed tokens in order, calls
  `parseCliArgs(argc, argv.data(), args)`. `Status` stays move-only and is
  stored by value (`const Status status = ...`).
- **`splitLines(text)`**: this is the one shared line-splitter. It emits one
  line per `\n`-terminated record, consumes the single trailing newline as
  the last record's terminator, and — deliberately — maps an **empty stream
  to zero lines** while `"\n"` yields **one empty line**. This encodes the
  §2.4 "one newline per block" contract and is what makes R-C7's `≥1 line`
  fail honestly against the no-output stub (a naive `push_back("")` split
  would have let R-C7 pass vacuously and broken the §3 prediction).
- **`trim(text)`**: whitespace-only trim (space/tab/CR/LF) for the R-C2
  top-level `{`/`}` check.
- **`countOccurrences(haystack, needle)`**: non-overlapping count, used for
  R-C2's `"input":` / `"surface":` / `"score":` counts. Needle includes the
  leading `"`, so `"rnn_score":` cannot inflate the `"score":` count.
- **`singleShot(input)`**: builds `CliArgs{model_path="unused",
  has_input=true, input=...}` — `runCli` never loads, so the path is never
  touched. stdin cases build `CliArgs{model_path="unused",
  has_input=false}` directly.
- **R-case expectations** always come from `eng.convert(args.input or the
  stdin line, args.options)` in the same case — never a hardcoded
  surface/ranking/count.
- **One failed assertion per failing case**: first output-shape check is
  `REQUIRE` (stops the case); subsequent checks are `CHECK`. R-C6's three
  sub-runs each make their escape witness a `REQUIRE` for the same reason
  (otherwise the stub would produce 3 failures in one case and exit would
  exceed the predicted 12). R-C2 guards `front()/back()` with
  `REQUIRE(output.size() >= 2)`.

## 2. Observed RED (verbatim)

Build gate: first compile of the new test failed on Catch2 v2 rejecting
`&&` inside a `CHECK` (`static assertion failed: operator&& is not
supported inside assertions`); fixed by parenthesizing that one expression
(`CHECK((!line.empty() && line.back() == '}'))`) — no semantic change. Then:

```
[1/2] Building CXX object CMakeFiles/ime_cli_test.dir/tests/cli_test.cpp.o
[2/2] Linking CXX executable ime_cli_test
BUILD-OK

~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
ime_cli_test is a Catch v2.13.10 host application.
Run with -? for options

-------------------------------------------------------------------------------
Unit14 case 1: full flag set parses verbatim
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:103
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:117: FAILED:
  REQUIRE( status.isOk() )
with expansion:
  false

-------------------------------------------------------------------------------
Unit14 case 2: defaults apply with only model and input
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:131
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:135: FAILED:
  REQUIRE( status.isOk() )
with expansion:
  false

-------------------------------------------------------------------------------
Unit14 case 3: missing model is rejected with a model diagnostic
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:149
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:155: FAILED:
  CHECK( status.message().str().find("model") != std::string::npos )
with expansion:
  18446744073709551615 (0xffffffffffffffff)
  !=
  18446744073709551615 (0xffffffffffffffff)

-------------------------------------------------------------------------------
Unit14 case 5: repeated beam flag keeps the last value
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:199
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:204: FAILED:
  REQUIRE( status.isOk() )
with expansion:
  false

16:17:18.866 T src/core/analysis/rnn_scorer_gbeam.cc:440 Loaded RNN model header: nce_bias=5.62844 scale=0.0176
-------------------------------------------------------------------------------
Unit14 case 6: single-shot plain relays candidates
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:208
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:223: FAILED:
  REQUIRE( lines.size() == cands.size() )
with expansion:
  0 == 10

-------------------------------------------------------------------------------
Unit14 case 7: single-shot JSON carries candidates and scores
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:230
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:245: FAILED:
  REQUIRE( output.size() >= 2 )
with expansion:
  0 >= 2

-------------------------------------------------------------------------------
Unit14 case 8: stdin plain relays one block per input line
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:257
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:282: FAILED:
  REQUIRE( lines.size() == expected.size() )
with expansion:
  0 == 20

-------------------------------------------------------------------------------
Unit14 case 9: stdin JSON emits one compact object per line
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:289
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:306: FAILED:
  REQUIRE( lines.size() == 2u )
with expansion:
  0 == 2

-------------------------------------------------------------------------------
Unit14 case 10: empty stdin line yields one empty surface line
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:314
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:333: FAILED:
  CHECK( out.str() == "\n" )
with expansion:
  ""
  ==
  "
  "

-------------------------------------------------------------------------------
Unit14 case 11: JSON escapes quote, backslash, and tab
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:336
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:349: FAILED:
  REQUIRE( out.str().find("\\\"") != std::string::npos )
with expansion:
  18446744073709551615 (0xffffffffffffffff)
  !=
  18446744073709551615 (0xffffffffffffffff)

-------------------------------------------------------------------------------
Unit14 case 12: invalid UTF-8 stdin is a total function
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:371
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:386: FAILED:
  REQUIRE_FALSE( lines.empty() )
with expansion:
  !true

-------------------------------------------------------------------------------
Unit14 case 13: nbest option bounds single-shot output
-------------------------------------------------------------------------------
/workspace/jumanpp-ime/tests/cli_test.cpp:389
...............................................................................

/workspace/jumanpp-ime/tests/cli_test.cpp:405: FAILED:
  REQUIRE( lines.size() == cands.size() )
with expansion:
  0 == 2

===============================================================================
test cases: 13 |  1 passed | 12 failed
assertions: 39 | 27 passed | 12 failed

exit=12
```

`ctest` tail:

```
92% tests passed, 1 tests failed out of 13

Total Test time (real) = 101.96 sec

The following tests FAILED:
	 13 - ime_cli_test (Failed)
Errors while running CTest
ctest_exit=8
```

Deviations from SPEC §3: **none.** 13 cases; PASS vacuous = P-C4 (not
printed above because it passed); FAIL = the other 12, each at exactly the
predicted assertion (P-C1/P-C2/P-C5 at Ok-vs-non-Ok, P-C3 at the
message-mentions-model CHECK, R-C1..R-C8 at the first output-shape
assertion); exit=12 (12 failed assertions); ctest 12/13 with
`ime_cli_test` red.

## 3. Judgment calls + open questions for the Lead audit

1. **P-C4 input count.** SPEC §2 enumerates **eight** bad invocations
   (`--wat`; bare `--`; missing value; bad int; `--beam 0`; `--nbest 0`;
   non-finite; two positionals) but annotates "(7 inputs.)" — the IMPLPLAN
   §6 row groups "unknown flag (incl. `--`)" as one. I implemented all
   **eight** enumerated inputs (8 `CHECK_FALSE`s). This does not perturb the
   predicted RED (P-C4 still passes vacuously). Audit may want the SPEC note
   corrected to "8".
2. **`splitLines` empty-stream semantics** (see §1) is the one helper choice
   that controls R-C7's RED: empty output = 0 lines. If the Lead prefers a
   literal `std::getline` split (which would return one empty line for `""`),
   R-C7 would pass vacuously and the §3 prediction would shift.
3. **R-C2 pretty-spacing assumption.** `CHECK(output.find("\"morphemes\":
   [") != npos)` follows the SPEC literal, which assumes the pretty writer
   puts exactly one space after the colon and the key has no space before
   the colon (IMPLPLAN §2.4 shape). GREEN must emit `"morphemes": [`.
   Similarly `"input":` counting assumes the key is written exactly as
   `"input":` (space after colon allowed).
4. **R-C6 per-sub-run `REQUIRE`** (instead of `CHECK`): chosen so the stub
   produces exactly one failed assertion for the case (exit=12). At GREEN a
   failure in sub-run 1 hides sub-runs 2–3 until fixed; the Lead may prefer
   `CHECK` after GREEN for fuller diagnostics (would change nothing at
   GREEN, only at RED).
5. **P-C3 case sensitivity.** The diagnostic check is
   `find("model")`, lowercase. Any message naming `--model` satisfies it;
   a message saying only "Missing required argument" would fail. This is
   intentional per SPEC "message mentions model"; GREEN should name the
   flag.
6. **R cases use `model_path = "unused"`** for the synthetic `CliArgs`
   (runCli never loads), per SPEC. No filesystem access.
7. **`ConversionOptions` equality checks** in P-C1/P-C2 use exact `==` on
   float fields; the values (32/5, 2.5f, 0.5f, 1.5f, 0.75f, defaults
   1/0/1/3.0f) are exactly representable, so no Approx is needed.
8. **R-C4** asserts exactly 2 lines; a JSONL writer that emits an extra
   blank separator line between objects would fail — correct per the SPEC
   "EXACTLY 2 lines".
9. **R-C2 `"score":` count** relies on the leading quote in the needle to
   avoid counting `"rnn_score":` / `"linear_score":` / `"local_score":`.
   Confirmed by inspection of the needle; flagging so GREEN does not
   rename the total-score key (SPEC says 総合スコア = `score`).

## 4. Lead audit resolution (2026-12-10)

RED verified firsthand (BUILD-OK gate; exit 12, 13 cases | 1 passed |
12 failed — matches §3 exactly). Suite accepted as-is; all nine
judgment calls upheld: (1) P-C4 = eight inputs, SPEC §2 corrected;
(2) `splitLines` empty→0 is the right §2.4 encoding — keeps R-C7
honest; (3) pretty-JSON literal pins are now CONTRACT (IMPLPLAN-14
§9); (4) R-C6 REQUIRE-per-sub-run KEPT — at GREEN it changes nothing
and RED needed the exact exit=12 shape; (5)–(9) upheld as written.
Plan-side gap found and fixed: IMPLPLAN-14 §4.1 + `cli.h` now pin the
argv[0]-skip contract (§9 record). GREEN may proceed.
