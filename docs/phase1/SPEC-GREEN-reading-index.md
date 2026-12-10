# SPEC — Unit 3 GREEN: ReadingIndex implementation

Binding for the GREEN delegate. The RED tests are FINAL (Lead-audited);
your job is the minimum implementation that makes them pass.

## Task

Implement `src/dictionary/reading_index.cpp` (currently honest stubs) so that
`./build/ime/ime_reading_index_test` passes all 12 cases and `ctest` is 100%.

## Editing scope (STRICT)

- **You may edit ONLY `src/dictionary/reading_index.cpp`.**
- `include/jumanpp_ime/reading_index.h` is FINAL (TrieNode POD lives there;
  do not move or modify it). Tests, CMakeLists.txt, and all other files are
  Lead-owned and off-limits.
- If a test expectation looks wrong, STOP and report; do not edit tests.

## Authoritative references

- `docs/phase1/IMPLPLAN-3-reading-index.md` — §2 settled decisions, §4
  build+search algorithm (reference pseudocode), §5 ground truth
  (VERIFIED — do not re-probe). §4 is a reference; you may deviate on
  internal representation details (e.g., exact transient structures) as long
  as §2's contract, the header API, and the metrics semantics are exact.
- `docs/phase1/Implementation_Notes.ReadingIndex_RED.md` — what the tests
  assert and the fixture design.

## Contracts you must honor

1. `build(const MorphemeDictionary& dic, ReadingIndex* result)`:
   - `result == nullptr` → `Status::InvalidParameter()` (test C12).
   - Empty/default-constructed dic → Ok + empty valid index, all metrics 0
     (test C1).
   - For each record `i` in `[0, dic.size())`: metrics.totalEntries++;
     `norm = normalize(std::string_view{sp.data(), sp.size()})` where
     `sp = dic.reading(i)` (Unit-1 `normalize` from
     `jumanpp_ime/normalize.h`); if `norm.empty()` → metrics.emptyReading++,
     skip insertion (never insert empty keys).
     Insert `i` into the trie under key `norm`, ids in ascending enumeration
     order per key.
   - Duplicate metric: `duplicateReadingSurface` = Σ of group sizes over
     (normalizedReading, surface) groups with ≥2 members. VERIFIED value on
     this model: ≥ 2 (今日×きょう alone gives 2; full truth: 59,439 groups,
     160,773 entries). Counting via a combined hash into a counter map is
     acceptable for this METRIC (hash-collision tolerance is documented in
     IMPLPLAN-3 §4.3); a sort-based approach is also fine if memory-safe.
     Beware: 1.78M records; do not blow memory with per-record string copies.
   - Remaining metrics: `missingReading = 0` (structural),
     `unnormalizableReading = 0` (Unit-1 normalizer is a total function),
     `rnnMappingFailed = 0` (Phase-2 SENTINEL — always 0 in this unit),
     `distinctReadings` = number of distinct trie terminal keys.
   - Flatten the trie into the header's storage (`nodes_` sorted contiguous
     children per node, binary-searchable by edge; `pool_` contiguous id
     pool; terminal nodes carry (poolOffset, poolCount)). `nodes_[0]` = root
     when non-empty; empty `nodes_` = empty index.
   - Commit atomically: build into locals, then move into `*result`.
2. `commonPrefixSearch(std::u32string_view input, size_t offset)`:
   - `offset > input.size()` → `{}` (covers == size and > size).
   - Walk the trie from the root along `input[offset..]`; at EVERY terminal
     node at depth ≥ 1 emit `ReadingMatch{reading =
   input.substr(offset, depth), morphemes = pool slice}`; stop when a step
     has no matching child. Depth 0 (empty reading) never matches.
   - `input` is already normalized by the caller (§7 one-normalizer rule);
     do NOT re-normalize.
   - Result order unspecified.
3. `exactSearch(std::u32string_view reading)`: full-key walk; return the
   pool slice as `std::vector<MorphemeId>` (copy); absent → `{}`.
4. Error channel = `jumanpp::Status` ("util/status.hpp", root namespace).
   No exceptions, no printf to stdout/stderr. The build is Release —
   `assert` is compiled out; do not rely on it.
5. Copying: `ReadingIndex` is non-copyable (header deletes copy); moving is
   via build()-commit only.

## Environment facts

- `dic.reading(i)` / `dic.surface(i)` return `jumanpp::StringPiece` (UTF-8
  bytes, views into dictionary storage — cheap, no copies).
- `normalize` signature: `std::u32string normalize(std::string_view)`; reads
  need `jumanpp_ime/normalize.h`.
- Scale: 1,778,692 records → ≈1.15M distinct readings → ≈4M trie nodes;
   transient build memory ≈2× final ≈120–150 MB is ACCEPTABLE (measured
   headroom >1.6 GB). Final index expected ≈60–75 MB.
- Fixture in the tests builds the index ONCE (lazy static); your build()
   must be re-callable on separate instances too (C1 builds a second, empty
   one) — i.e., no reliance on static/global state.

## Build & verify (observe output yourself)

```bash
export PATH="$HOME/.local/bin:$PATH"
cd /workspace/jumanpp-ime
cmake --build build/ime
./build/ime/ime_reading_index_test        # expect: 12 passed, 0 failed
ctest --test-dir build/ime                 # expect 3/3: normalize(14) + morphemes(12) + reading_index(12)
```

Watch: the fixture's `loadModel` prints an RNN header line — expected noise.

If a check fails, fix `src/dictionary/reading_index.cpp` and re-run. If it
persists after honest effort, STOP and report (TDD GREEN give-up rule) —
especially if a §5 ground-truth value looks wrong (e.g., はし not yielding
7 records' worth of ids, or totalEntries != 1,778,692): that means an
upstream assumption is wrong, NOT a test to edit.

## Report

- Write `docs/phase1/Implementation_Notes.ReadingIndex_GREEN.md`: what you
  implemented (structures, algorithm deviations from §4 if any), observed
  final output (case + assertion counts), runtime of the fixture build,
  judgment calls.
- In-chat summary: final counts + notable decisions.
