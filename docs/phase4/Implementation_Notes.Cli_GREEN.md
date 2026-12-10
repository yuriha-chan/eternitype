# Implementation Notes — Cli GREEN (Unit 14)

Scope honored: only `src/cli/cli.cpp` edited (honest stubs replaced);
this file is the only file created. No edits to tests, `cli.h`,
`main.cpp`, CMake, or other docs.

## 1. Deviations and judgment calls

**Deviations from SPEC §2/§3:** none. The parser and `runCli` follow
IMPLPLAN-14 §4.1/§4.2 as amended by §9 (argv[0]-skip, contract JSON
key spellings, escaping on every JSON string).

Judgment calls (line refs into `src/cli/cli.cpp`):

1. **Header comment (lines 1-3).** The skeleton's "HONEST STUBS …
   arrive with Unit 14 GREEN" status note is now false, so the two
   stale status lines were replaced with a factual one-line description;
   the `BINDING plan` line was kept. No logic impact.
2. **Positive-integer parse (lines 20-31).** `std::strtol` base 10, full-
   string validation (`endptr` on the terminator), `errno == ERANGE`
   rejection, and `value < 1` rejection. Stored via `size_t`. Values
   beyond `LONG_MAX` are ERANGE-rejected (reasonable; not exercised).
3. **Finite-float parse (lines 33-46).** `std::strtod`, full-string +
   ERANGE validation, and `std::isfinite` on BOTH the `double` and the
   `float`-narrowed value. The narrowing check also rejects inputs that
   are finite as `double` but overflow `float` (e.g. `1e40`); this is
   slightly stricter than the literal `"nan"` witness but faithful to
   "floats … must be finite".
4. **Control-byte escaping (lines 55-59).** Every byte `< 0x20` is emitted
   as `\u00xx` (lowercase hex), never as a short escape such as `\t`.
   This matches SPEC §3 ("any byte < 0x20 → `\uXXXX`") and guarantees no
   raw `0x09` can appear (R-C6's third witness).
5. **One escaping helper for all JSON strings.** `writeJsonString`
   (lines 48-65) is used for the input echo (lines 85, 118), candidate
   surfaces (lines 97, 126), and morpheme surfaces (line 75) — satisfying
   SPEC §3's "escape EVERY JSON string" and §9's synthetic-fragment note.
6. **Pretty vs compact selection (lines 238, 246).** Single-shot JSON is
   pretty (`pretty = args.json`); stdin JSON is compact JSONL
   (`pretty = false`). Plain mode ignores `pretty`.
7. **Pretty layout / exact keys.** Candidate list and members are emitted
   one-per-line; the literal `"morphemes": [` comes from the `"morphemes":
   ` text plus the shared `[` opener (lines 99-100). Exact key spellings
   (`input`, `surface`, `morphemes`, `score`, `rnn_score`,
   `linear_score`, `local_score`) match IMPLPLAN §9. Morpheme separators
   in both writers use `,` with no space (lines 71-74).
8. **Unknown-flag detection (line 214).** Any token whose first two bytes
   are `--` and that is not a known flag (including bare `--`) is
   rejected. A single `-` is treated as positional, consistent with
   "starting with `--`" (not exercised by the suite).
9. **Missing-model check after the scan (lines 226-228).** Token-level
   errors are reported as encountered; `argc <= 1` (and any scan with no
   `--model`) reaches the trailing missing-model error, whose message
   contains "model" (P-C3).
10. **Move-only `Status`.** Local statuses are non-`const` (e.g. lines
    176, 182) so `return status;` moves. A `const` local would select the
    deleted copy constructor — see §3.
11. **Flush per block (lines 239, 247)**, per SPEC §3. `err` is untouched
    on success and explicitly voided (line 234).

## 2. Observed GREEN (verbatim)

Build/observe gate:

```
BUILD-OK
16:26:04.642 T src/core/analysis/rnn_scorer_gbeam.cc:440 Loaded RNN model header: nce_bias=5.62844 scale=0.0176
===============================================================================
All tests passed (107 assertions in 13 test cases)

exit=0
```

Full `ctest` tail:

```
13/13 Test #13: ime_cli_test .....................   Passed    7.25 sec

100% tests passed out of 13

Total Test time (real) =  98.17 sec
ctest_exit=0
```

`ime_cli_test` wall = 7.25 s (within the 7–10 s band); 13 cases, 0
failures, exit 0; full ctest 13/13, `ctest_exit=0`.

### Assertion-count forecast correction (not a failure)

SPEC-GREEN-14 §4 and the task brief predict **39 assertions**; the live
GREEN run reports **107 assertions**. This is a stale RED-derived figure,
not a contract or implementation failure:

- RED (honest stubs): 39 assertions = 27 passed + 12 failed. Every R case
  stopped at its first early-output `REQUIRE`, so the per-candidate
  `CHECK` loops inside the R cases never ran.
- GREEN: those early `REQUIRE` gates now open, so every loop-bodied
  `CHECK` executes. Per-case GREEN counts sum to exactly 107:
  P-C1 12, P-C2 12, P-C3 2, P-C4 8, P-C5 2, R-C1 13 (3 REQUIRE + 10
  loop), R-C2 9 (3 REQUIRE + 6 CHECK), R-C3 23 (3 REQUIRE + 20 loop),
  R-C4 7 (3 REQUIRE + 4 CHECK), R-C5 5, R-C6 7, R-C7 3, R-C8 4.
- The binding acceptance points — 13 cases, 0 failures, exit 0, full
  ctest 13/13 — all hold. No test was modified, weakened, or rewired.
  Recommend correcting "39" to "107" in the GREEN spec/plan forecast.

## 3. Iterations

One build iteration, no behavioral iteration:

1. **Build error (move-only `Status`).** The first compile failed with
   "use of deleted function `Status::Status(const Status&)`" at the six
   `return status;` sites: the locals were declared `const Status`, which
   forces a copy on return and blocks the implicit move. Fix: dropped
   `const` on those locals (no semantic change). After that the build
   succeeded and all 13 cases passed on the first test run.

No case required more than one implementation attempt.
