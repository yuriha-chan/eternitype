# SPEC-GREEN — Unit 2: Morpheme dictionary enumeration (IMPLPLAN-2 GREEN)

Objective: make `./build/ime/ime_morphemes_test` pass all 12 TEST_CASEs by
implementing `src/dictionary/morphemes.cpp` ONLY. RED is observed: 11/12 fail
against the current stub (case 1 passes trivially because the stub's `load`
returns Ok on a valid env).

## Binding rules

- Edit ONLY `src/dictionary/morphemes.cpp`. The header
  `include/jumanpp_ime/morphemes.h` is FINAL (do not edit). Tests are
  read-only. CMake is Lead-owned — the `jpp_jumandic` link is already wired
  by the Lead; do not touch CMakeLists.
- Minimum implementation. No speculative features, no renames, no public
  methods beyond the header contract.
- If a test fails because you believe the EXPECTATION is wrong (rather than
  your implementation), STOP and report — do not edit tests, header, or
  CMake.

## Authoritative documents (read in this order)

1. `docs/phase1/IMPLPLAN-2-morphemes.md` — §2 settled decisions (esp. §2.5
   alias skipping, §2.7 order-independence, §2.9 EXTERNAL-id conversion),
   §3 API contract, §4 enumeration algorithm (resolver step included),
   §5 ground truth table. AMENDED 2026-12-10 — this copy supersedes any
   older draft.
2. `include/jumanpp_ime/morphemes.h` — the exact contract to implement
   (private members `morphemes_`, `holder_`, `surfaceField_`,
   `readingField_`, `baseformField_` already declared; fill them in
   `load`).
3. `tests/morphemes_test.cpp` — what must pass (read-only).
4. `/tmp/opencode/probe.cpp` — VERIFIED reference implementation of the
   exact traversal + resolver conversion (Lead reproduced its output
   firsthand: recs=1,778,692, every ground-truth row matches §5). Express
   the same logic through the `MorphemeDictionary` API: no `printf`, no
   side `Rec` struct, real `Status` error propagation.

## Implementation requirements

- `MorphemeDictionary::load(env, result)`:
  - `env->coreHolder()->dic()` → `const core::dic::DictionaryHolder&`
    (valid right after successful `loadModel`; NO `initFeatures`).
  - `fieldByName` for surface / reading / baseform / pos / subpos /
    conjtype / conjform.
  - `jumanpp::jumandic::JumandicIdResolver resolver;` →
    `resolver.initialize(dic)` ONCE per load; if not Ok, return that Status
    (the whole load fails — do not proceed half-initialized).
  - Traverse `core::dic::impl::StringStorageTraversal{surfaceField->strings}`
    with `next(&s)`; skip empty strings; `dic->entries().traversal()` →
    `step(s)` must return `TraverseStatus::Ok` (otherwise the string is a
    non-surface storage entry — skip it); then `entries()` →
    `while (readOnePtr())`: skip `currentPtr().isSpecial()`;
    `fillEntryData(&buf)` — if it returns false, fail the load with a
    Status; read `buf.features()`.
  - Per record:
    - `surfacePtr/readingPtr/baseformPtr` = `features()[field->idxInEntry]`
      of the three string fields.
    - `pos/subpos/conjType/conjForm` = EXTERNAL ids via
      `resolver.dicToJuman(JumandicPosId{pos, subpos, conjType, conjForm})`
      built from the RAW features. CAUTION: `JumandicPosId` field order is
      pos, subpos, conjType, conjForm (jumandic_id_resolver.h:29-34).
    - `id` = current record count (0-based, enumeration order);
      `rnnId = 0`; `isUnknown = false`.
  - Capture `holder_` + the three string-field pointers in `*result`.
- `at(idx)`: assert `idx < size()` per the header contract; return the
  record.
- `surface/reading/baseform(idx)`: resolve via the stored field's
  `strings.readAt(ptr, &sp)` and return the `StringPiece` view (probe
  lines 51-53 show the pattern; views stay valid while the env lives).
- Includes needed: `core/env.h`, `core/dic/dictionary.h`,
  `core/dic/dic_entries.h`, `core/dic/field_reader.h`,
  `jumandic/shared/jumandic_id_resolver.h`. `Status` and `StringPiece` are
  in the ROOT `jumanpp` namespace. The implementation lives in
  `jumanpp::ime`.
- Alias data rows: one `Morpheme` per `EntryPtr` (§2.5) — `readOnePtr`
  already advances per `EntryPtr`; do not iterate alias rows.

## Build & verify (exact commands)

```
export PATH="$HOME/.local/bin:$PATH"
cmake --build build/ime -j 2
./build/ime/ime_morphemes_test
ctest --test-dir build/ime
```

Expected: all 12 cases pass (exit 0); ctest 100% (normalize 14 cases +
morphemes 12 cases). Runtime note: 12 model loads (~30ms warm each) plus
three 1.78M-record scans — a few seconds total is normal.

## Report

Write `docs/phase1/Implementation_Notes.Morphemes_GREEN.md` (choices,
deviations, observed counts) and summarize in chat with pass/fail counts.
