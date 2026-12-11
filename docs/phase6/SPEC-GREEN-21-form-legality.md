# SPEC-GREEN-21 — implement form-legality penalty (Unit 21, Phase 6)

You are a Senior Programmer executing ONLY the GREEN phase of one TDD cycle.
The binding plan is @docs/phase6/IMPLPLAN-21-form-legality.md — read §2, §3,
§4 (all of 4.1–4.9), §6.4, §9 and the §10 RED record. The RED suite is
committed and MUST NOT be edited. Your job is the minimum implementation
that makes it pass, exactly as §4 specifies, with no speculative additions.

## Current state (skeleton, builds, RED observed)

- `include/eternitype/form_legality.h` — FINAL API, do not change signatures.
- `src/dictionary/form_legality.cpp` — stubs (classPenalty 0, record/hostRow
  defaults, hostMatches false). Replace with §4.1.
- `src/dictionary/form_table_data.cpp` — empty-table stub. Replace by
  generating it (§3.5/§3.6) with the new `scripts/gen_form_table.py`.
- `include/eternitype/decoder.h` + `src/decoder/beam_decoder.cpp` — optional
  pointers stored, unused. Implement §4.4/§4.5 accounting.
- `include/eternitype/adapters.h` + `src/decoder/adapters.cpp` —
  `DictionaryCells::cell` stub. Implement §4.6.
- `src/engine/engine.cc` — NOT wired yet. Implement §4.7.
- CMake already lists both new sources in every beam_decoder-linking target
  and defines `eternitype_form_legality_test`; change it only if §4.8 requires.

## Scope (STRICT)

You may edit only: `src/dictionary/form_legality.cpp`,
`src/dictionary/form_table_data.cpp` (generated), `src/decoder/beam_decoder.cpp`,
`src/decoder/adapters.cpp`, `src/engine/engine.cc`, `include/eternitype/adapters.h`
and `include/eternitype/decoder.h` (doc comments / private members only — the
public signatures are frozen), `CMakeLists.txt` (only if §4.8 requires),
and you create `scripts/gen_form_table.py`.

Do NOT edit `tests/*` or `docs/phase6/IMPLPLAN-21-form-legality.md`.
If a test cannot pass without changing a test, STOP and report.

## Non-negotiable implementation points (from §4/§9; these are the traps)

1. Charge negatives: `local_score` accumulates `-classPenalty(verdict)`; the
   header constants stay positive (CR-2 magnitudes 2/4/10).
2. Accounting order (CR-2/CR-3/CR-5/CR-6): a record row without licences is
   charged once at entry; a licence-bearing row is charged once when its
   successor resolves (licence match by the successor's SURFACE BYTES,
   including synthetic ids, CR-7) or at completion (licences NOT consulted at
   completion); a host row supplies only the host-mismatch magnitude, never a
   standalone class charge; no double charge; the first morpheme has no host
   check (CR-4); synthetic previous morpheme = `MorphemeCell{0,0,0}` mismatch
   (CR-6); the completion charge updates `local_score`/`score` only.
3. The local term must feed the existing op order
   `((hyp.total + α·rnn) + β·linear) + γ·local − tr.penalty` — do not reorder,
   do not scale `local_score` itself (DC-13 pins raw −4 with γ=2 and score −8).
4. With both optional pointers null the decoder's arithmetic must be
   byte-identical to today (all existing decoder/unknown/engine cases).
5. `hostMatches`: exact `pos`, `conjType == kAnyConjType || equal`,
   exact `conjForm`; plus the CR-8 split-`て` fallback (`previousSurface` is
   exactly UTF-8 `て` and the class has `acceptsSplitTe`).
6. `record()` / `hostRow()` binary searches, defensive out-of-range behaviour,
   `hostRow` overlaid from the attachment map (never stored in the row).
7. Generator (§3.6): validate every count/schema assertion, abort on unknown
   host-class strings or duplicate licence surfaces, deterministic byte-exact
   output, `--check` mode, no model loading, no timestamps.
8. Engine wiring (CR-1/§4.7): construct `FormLegality` + `DictionaryCells`
   with engine lifetime and pass them to the decoder; no behavior change at
   β=0 other than form penalties (they are part of the local term, so they DO
   change `local_score` and `score` — that is intended).

## Verification (mandatory, in this order)

```
cd /workspace/eternitype
export PATH="$HOME/.local/bin:$PATH"
python3 scripts/gen_form_table.py; echo "GEN_EXIT=$?"
python3 scripts/gen_form_table.py --check; echo "CHECK_EXIT=$?"
cmake --build build/eternitype -j 2 > /tmp/opencode/green21_build.log 2>&1; echo "BUILD_EXIT=$?"
./build/eternitype/eternitype_form_legality_test; echo "FL_EXIT=$?"
./build/eternitype/eternitype_decoder_test; echo "DC_EXIT=$?"
./build/eternitype/eternitype_engine_test; echo "EG_EXIT=$?"
ctest --test-dir build/eternitype --output-on-failure > /tmp/opencode/green21_ctest.log 2>&1; echo "CTEST_EXIT=$?"
./build/eternitype/eternitype --model third_party/jumanpp/model/jumandic.jppmdl "いるかがおよぐきれいなうみ" | head -5
```

Environment rules: gate every observation on BUILD_EXIT=0 (stale binaries
lie); never read a build through `| head`/`| tail` — redirect the full log;
Catch2 v2 exit code = failed-assertion count.

## Expected GREEN

- `gen_form_table.py` prints the §3.6 counts (2488 records / 29 host rows /
  632 attachments / 144 licences) and `--check` exits 0.
- form_legality 9/9, decoder 37/37, engine 28/28, full `ctest` 15/15.
- The live engine case requires the clean unsplit `きれいな` candidate with
  surface `イルカが泳ぐきれいな海` to appear once the split chain is
  host-penalised (width 512 / nbest 256).

## STOP conditions (report, never work around)

1. The live case fails at the G1 `FAIL(...)` guard or at
   `bad->local_score < cleanGold->local_score` after a faithful §4
   implementation. This is a SEARCH finding (CR-12): report the returned
   surfaces, the split chain's and any unsplit chain's local/rnn/linear
   scores, and stop.
2. Any ambiguity in §4 that would force a choice the plan does not make.
3. Any existing test regresses.
4. The generated table cannot be produced with the §3.6 validation passing.

## Deliverables

- The code/generator changes above.
- `docs/phase6/Implementation_Notes.FormLegality_GREEN.md`: what you changed
  per file, the exact generated-table counts, every judgment call with
  rationale, the observed totals/exit codes of the runs above, and any STOP
  item. English only. No git commits (`git status` / `git diff --stat` only).
