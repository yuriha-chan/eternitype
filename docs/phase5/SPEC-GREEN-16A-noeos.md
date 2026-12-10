# SPEC-GREEN-16A — Stage A GREEN: drop the EOS term from decode() ranking

## Context
Stage A GREEN of @docs/phase5/IMPLPLAN-16-quality-fixes.md (§2.1, §4.1 normative). The RED suite (tests/decoder_test.cpp + tests/exhaustive_decoder.hpp, already edited and accepted) now expects EOS-free ranking and fails against the current implementation exactly as predicted. Make it green with the MINIMAL implementation change.

## Scope — edit ONLY
1. `src/decoder/beam_decoder.cpp` — the single site (~line 182, per §4.1): replace
   `candidate.score = hyp.total + alpha * scorer.finish(states[hyp.rnnHandle]);`
   with the §4.1 replacement verbatim (comment included):
   ```cpp
   // Conversion segments are not sentence-split (design §10 ranking overridden
   // for conversion): end-position ranking uses the accumulated search total.
   candidate.score = hyp.total;
   ```
   Nothing else in the file changes. `alpha` stays used (step scores); the `finish` SEAM itself is untouched (RnnScorer::finish and its direct callers — score-compat, linear tests — must be unaffected).
2. `include/eternitype/decoder.h` — COMMENT-ONLY update where docs still claim end-position ranking includes the EOS/finish score (plan §4.1 references the `decoder.h:45` comment). No API/signature/behavior change.
3. CREATE `docs/phase5/Implementation_Notes.QualityA_GREEN.md` — your report.
- NO other file. No test edits (if a test still fails, that is a defect in the implementation or a wrong RED literal — STOP, never adjust the test). Do not touch git.

## Gate (BUILD-OK first — a failed build leaves a STALE passing binary)
1. `export PATH="$HOME/.local/bin:$PATH"`; `cmake --build build/eternitype -j 2 > /tmp/opencode/build_16ag.log 2>&1 && echo BUILD-OK`.
2. Run the decoder binary with output redirected: expect 20/20, exit 0.
3. Full `ctest --test-dir build/eternitype` (redirect): expect 14/14. Especially confirm score-compat + linear + adapters stay green.
4. Do NOT forecast assertion counts; acceptance = every case in every target passes.
5. Any failure → STOP and report (with the failing assertion text); do not add compensating code or reorder float operations.

## Report (≤50 lines)
- Observed counts per binary; full-ctest result; the exact diff you applied; any judgment call (rationale); STOP status.
