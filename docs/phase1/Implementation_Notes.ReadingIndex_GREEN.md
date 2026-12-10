# Implementation Notes — Unit 3 GREEN (ReadingIndex trie)

Task: TDD GREEN for `ReadingIndex` (IMPLPLAN-3-reading-index.md, SPEC-GREEN).
Only file edited (apart from this note): `src/dictionary/reading_index.cpp`.
The header, tests, CMake files, and all other sources were left untouched.

## What was implemented

`ReadingIndex::build`:

1. Null `result` guard → `Status::InvalidParameter()` before any mutation.
2. Single pass over `[0, dic.size())`:
   - `metrics.totalEntries = dic.size()`.
   - `norm = normalize(string_view{dic.reading(i).data(), .size()})`.
   - Empty `norm` → `metrics.emptyReading++` and no insertion (empty keys
     never enter the trie).
   - Insert id `i` under `norm`, appending to a per-terminal linked list so
     ids stay in ascending enumeration order.
   - Fold `(norm, surface)` into a combined 64-bit hash counter.
3. `duplicateReadingSurface` = sum of counter values for keys with count ≥ 2
   (hash-group tolerance documented in §4.3 and accepted by the spec).
4. `missingReading`, `unnormalizableReading`, `rnnMappingFailed` stay 0
   (structural / total-normalizer / Phase-2 sentinel).
5. Flatten: BFS over the temporary tree guarantees each node's children form a
   contiguous `nodes_` range; siblings are sorted by `char32_t` edge. Terminal
   nodes get `(poolOffset, poolCount)` into the contiguous `pool_`, and
   `metrics.distinctReadings` counts them.
6. Commit: build into locals, then `std::move` the vectors into `*result` and
   assign the metrics. No static/global state, so `build` is re-callable on
   separate instances (C1's second build).

Empty `dic` (or no non-empty readings) leaves `nodes_`/`pool_` empty and all
metrics zero.

`commonPrefixSearch(input, offset)`:

- `offset > input.size()` or empty index → `{}` (also covers `== size` and the
  empty-input case because depth 0 is never emitted).
- Codepoint walk from the root; at each terminal node at depth ≥ 1 emit
  `ReadingMatch{input.substr(offset, depth), pool slice}`; stop on the first
  missing edge. Input is not re-normalized.

`exactSearch(reading)`: full codepoint walk; returns a copy of the terminal
pool slice, `{}` if the path breaks or the final node is not terminal (so the
empty key never matches).

## Deviations from IMPLPLAN-3 §4

- **Insertion lookup**: instead of scanning a node's linked child list, the
  build keeps a transient `unordered_map<uint64_t, uint32_t>` keyed by
  `(parentIndex << 32) | codepoint`. This was necessary for runtime: the root
  has thousands of distinct first codepoints (IMPLPLAN-3 §5), and a linear
  sibling scan made the fixture build take ~4 minutes; the map reduces the
  same build to ~4 seconds. The map is cleared before flattening.
- **Id lists**: per-terminal ids are chained through a transient
  `idNext` array rather than `std::vector` per node, avoiding ~1.15M small
  allocations.
- **Flatten order**: BFS (parent-before-child) so each parent's children are
  emitted as one contiguous block; siblings sorted by edge for binary search.
- **Duplicate metric**: `unordered_map<uint64_t, uint32_t>` on a combined
  FNV-style hash of the reading codepoints and surface bytes (separator
  between the two). Hash collisions can only merge groups, which the spec
  explicitly tolerates for this metric; the sum still cannot exceed
  `totalEntries`.

## Observed final output

Commands (Release, `PATH` includes `$HOME/.local/bin`):

```
./build/ime/ime_reading_index_test
All tests passed (119 assertions in 12 test cases)   # 12/12

ctest --test-dir build/ime
100% tests passed, 0 tests failed out of 3             # normalize + morphemes + reading_index
```

Wall time of the full reading-index test binary: ~5.2–5.6 s (model load +
dictionary load + one index build). Temporary in-place instrumentation of
`build` measured **~4.06 s** for the real model (and 0 ms for the empty
dictionary); the instrumentation was removed before the final build/run.

Expected RNN header line (`Loaded RNN model header: ...`) still prints; it is
fixture noise, not a failure.

## Judgment calls

- **Stale RED banner refreshed.** The stub file header described the RED stub
  ("build succeeds with an EMPTY index; searches return {}"), which would be
  false in GREEN. It was replaced with a factual description of the
  implementation. No other pre-existing comment existed.
- **Leaf `firstChild`**: leaves store `firstChild = 0`, `childCount = 0`;
  the binary search is empty either way, so no sentinel is needed in the
  serialized node.
- **Reserve sizing**: transient maps reserve based on `dic.size()` (×3 for
  child edges); no attempt was made to shrink transient containers before
  flatten, trading peak memory (well under the measured headroom) for speed.
- **Atomic commit**: `ReadingIndex` declares a user destructor and deletes
  copy, so no implicit move constructor exists; commit assigns
  `nodes_ = std::move(nodes)`, `pool_ = std::move(pool)`, then copies the POD
  metrics struct. `result` is not touched on the null-guard failure path.
