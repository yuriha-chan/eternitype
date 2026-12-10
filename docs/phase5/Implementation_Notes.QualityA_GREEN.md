# Implementation_Notes — Stage A GREEN (Unit 16)

## Gate results
- BUILD-OK: `cmake --build build/eternitype -j 2` (log `/tmp/opencode/build_16ag.log`), exit 0.
- `eternitype_decoder_test`: 20/20 cases passed, 233 assertions, exit 0.
- `ctest --test-dir build/eternitype`: 14/14 passed, exit 0.
  - `eternitype_score_compat_test` Passed, `eternitype_linear_test` Passed,
    `eternitype_adapters_test` Passed — the `finish` seam is untouched and the
    direct-caller fidelity gates stay green.

## Diff applied (only two files)
`src/decoder/beam_decoder.cpp` (~182), one site:
```diff
-    candidate.score = hyp.total + alpha * scorer.finish(states[hyp.rnnHandle]);
+    // Conversion segments are not sentence-split (design §10 ranking overridden
+    // for conversion): end-position ranking uses the accumulated search total.
+    candidate.score = hyp.total;
```
Nothing else in the file changed. `alpha` remains used at the step-total site
(`:149`), so no unused-variable warning. `scorer.finish` is now uncalled from
this file; `RnnScorer::finish`/`ProductionScorer::finish` and their direct
callers are unaffected.

`include/eternitype/decoder.h:45`, comment only:
```diff
-  float score = 0.0f;                 // final ranked total (EOS included)
+  float score = 0.0f;                 // final ranked total (excludes EOS; conversion segments are not sentence-split)
```
No type/layout/signature change.

## Judgment calls
- Comment text in `decoder.h`: §2.1 asks only for "excludes EOS / conversion
  segments are not sentence-split"; phrased as a single-line comment to avoid
  reflowing the struct block. Semantics match the pinned contract.
- No other edits: search/pruning/`tail.total` op order, sort, dedup, nbest,
  widening stop rule untouched; no test touched.

## Status
DONE — Stage A GREEN complete. No STOP condition encountered (BUILD-OK and all
targets green on first run after the two-line change). Untouched: Stage B
files, tests, CMake, git.
