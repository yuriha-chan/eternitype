# SPEC-GREEN-17 — Unit 17 engine re-rank (§12 Phase A)

Implementer: fresh session (writer ≠ implementer). English only.

## Scope
Edit ONLY `src/engine/engine.cc` (plus, if §4.2 requires it, a declaration already present in `include/eternitype/engine.h` — the header is FINAL, do not change it). Do NOT touch tests, other src files, headers, or CMake.

## Binding documents
- @docs/phase5/IMPLPLAN-17-engine-rerank.md §4.2 (algorithm), §2.4 (mixture), §9a (reconciled state: decode() is EOS-free since Unit 16 Stage A, so `Candidate.score == α·rnn + γ·local` exactly before re-rank).
- Reference current code: `src/engine/engine.cc` (convert), `src/decoder/beam_decoder.cpp` (what decode produced), `include/eternitype/linear_scorer.h` (scoreSequence contract), `include/eternitype/engine.h` (members).

## Algorithm (§4.2, verbatim intent)
In `ConversionEngine::convert`, after decode and before returning candidates:
1. If `options.linear_weight == 0.0f` → return immediately (A-config byte-identical; no sort re-run).
2. For each candidate: if it contains ONLY dictionary ids (ids < dictionarySize()) and non-empty:
   `LinearScores ls; if (linear_->scoreSequence(surface, ids, &ls)) linear_score = ls.total; else linear_score = 0.0f (candidate stays, participates)`. Synthetic-containing or empty candidates keep `linear_score = 0.0f` (un-scorable contract).
   - surface: build `jumanpp::StringPiece{surface}` from the candidate's surface string.
   - ids: the candidate's `morphemes` (dictionary ids only).
3. Recompute each candidate's `score = rnn_weight*rnn_score + linear_weight*linear_score + local_weight*local_score` — left-to-right float order as written (matches tests' expectedScore association).
4. Stable-sort candidates by score DESCENDING (ties keep the decode order — `std::stable_sort` with a `>` comparator or equivalent). Add `#include <algorithm>` if needed.
- Never re-feed surfaces to stock jumanpp (design §12 verbatim prohibition).
- All per-call state stays stack-local; `linear_` is shared but scoreSequence is sequential-safe (Unit-15 contract).

## RED cases to satisfy (tests/engine_test.cpp E-C18..E-C25, already written)
- E-C19: with β=0.5 every all-dictionary candidate must get a nonzero linear_score and `score == expectedScore(c)` (ε 1e-4).
- E-C21: engine `linear_score` must equal a live direct `LinearScorer::scoreSequence` on the same surface+ids (ε 1e-5); un-scorable ⇒ 0.0f.
- E-C22: synthetic-only candidate keeps linear_score 0 and identity holds.
- E-C20: output score-descending. E-C25: deterministic; ties keep decode order; surface multiset unchanged.
- E-C18/E-C23/E-C24: no regression (β=0 path byte-identical; auto-checks; guards).

## Working commands
```
export PATH="$HOME/.local/bin:$PATH"
cmake --build build/eternitype -j 2 >/tmp/opencode/u17green_build.log 2>&1 && echo BUILD-OK   # check the log, never a truncated pipe
./build/eternitype/eternitype_engine_test 2>&1 | tail -5   # expect 27 cases, 0 assertions failed, exit 0 (check $? separately)
ctest --test-dir build/eternitype -R eternitype_engine_test --output-on-failure
```
ETERNITYPE_TEST_MODEL env var selects the model (fixture already wired).

## Gates and STOP rules
- GREEN target: 27/27 engine cases, exit 0. Do NOT modify tests to pass; if a test cannot be satisfied by a faithful §4.2 implementation, STOP and report.
- Do not run full ctest (lead does the regression). Your target must not regress other targets — but if your build breaks compilation, fix only within scope.
- Report to `docs/phase5/Implementation_Notes.Rerank_GREEN.md`: deviations from §4.2 (if any) with rationale, judgment calls, observed final output.
- Prediction note: do NOT forecast the GREEN assertion count from the RED count (fixture gates open per-candidate loops at GREEN — established lesson).
