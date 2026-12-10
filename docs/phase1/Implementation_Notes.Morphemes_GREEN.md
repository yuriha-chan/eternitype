# Implementation Notes — Unit 2 GREEN (morpheme enumeration)

Scope: GREEN step for `src/dictionary/morphemes.cpp` per
`docs/phase1/SPEC-GREEN-morphemes.md` and `IMPLPLAN-2-morphemes.md` §4
(amended 2026-12-10). Only `src/dictionary/morphemes.cpp` was edited; header,
tests and CMakeLists untouched.

## Result

- `ime_morphemes_test`: All tests passed (67 assertions in 12 test cases),
  exit 0.
- `ctest --test-dir build/ime`: 2/2 passed (ime_normalize_test,
  ime_morphemes_test), 100%.
- Runtime ≈ 12 s (12 model loads + three full scans), as expected by the spec.

## Observed counts (implementation output, not the reference probe)

- `size()` = **1,778,692** — matches the IMPLPLAN §5 ground truth exactly.
- Empty surface views over all records: 0.
- Records with reading はし and pos==2 (verbs はし/走): 2; pos==6: 5
  (はし/橋/ハシ/箸/端) — consistent with §5's 7 はし-reading records.
- Records with surface 今日 and reading きょう: 2 (subpos 10 and subpos 5),
  plus こんにち — consistent with the 3-record surface statement.

Counts were obtained with a throwaway probe in /tmp/opencode that links the
built `morphemes.cpp.o` and prints aggregate statistics; no printf or debug
code was added to the repository.

## Implementation choices

1. **Traversal is the probe's logic verbatim** (`StringStorageTraversal` over
   `surfaceField->strings` → `dic.entries().traversal().step(s)` →
   `readOnePtr` → `isSpecial` skip → `fillEntryData` → `features()`), with
   empty-string and trie-miss skips exactly as §4.
2. **Resolver initialized once per `load()`**, before any record is read; its
   non-Ok `Status` is returned unchanged (no fallback to raw values, no
   half-initialized result). `JumandicPosId` is constructed in the required
   order pos, subpos, conjType, conjForm, and only the external ids are copied
   into `Morpheme`; raw pointers never leave `load()`.
3. **Error propagation instead of printf**: failed `fillEntryData` returns
   `Status::InvalidState()` with a message; no `printf`, no exceptions.
4. **Null/unloaded-env guard** (needed by test case 12): `load` returns
   `InvalidParameter` for null `env`/`result` and `InvalidState` if
   `env->coreHolder() == nullptr` (i.e. `loadModel` failed). This is the
   minimum needed to satisfy "must not crash, return non-Ok".
5. **Fields looked up by name** (`surface`, `reading`, `baseform`, `pos`,
   `subpos`, `conjtype`, `conjform`); no hardcoded indexes. A missing field
   fails the load with `InvalidState`.
6. **Atomic result commit**: records accumulate in a local `std::vector`, which
   is moved into `morphemes_` only on success. A mid-load failure therefore
   leaves `*result` empty (cleared state) rather than partially populated.
7. **Accessors** resolve string views on demand via the stored field's
   `strings.readAt(ptr, &sp)`; `at()` keeps the header's
   `assert(idx < size())` precondition (unchanged from the stub).
8. `rnnId = 0` and `isUnknown = false` are set explicitly per record (the
   value-initialized `Morpheme{}` would already give this; explicit assignment
   documents the §2 sentinels).

## Deviations / things Lead should know

- No behavioral deviation from the spec. The only additions beyond the §4
  pseudocode are the null/`coreHolder` guards (item 4) and the local-vector
  commit (item 6); neither changes the enumeration result.
- `readAt`'s bool return is ignored in the accessors: the stored offsets come
  from the same storage, so failure is not reachable for valid records; the
  returned `StringPiece` would simply be empty. Flagging in case Lead prefers
  a hard check there.
- The build is Release (`-O3 -DNDEBUG`), so the `assert` in `at()` is compiled
  out in this configuration; `at()` remains bounds-unsafe exactly as the
  header contract specifies. Tests never index out of range.
