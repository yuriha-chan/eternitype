# Implementation Plan — Unit 3: ReadingIndex trie (design §6.2, §6.3)

Predecessors: Unit 1 normalizer (`include/jumanpp_ime/normalize.h`), Unit 2
`MorphemeDictionary` (`include/jumanpp_ime/morphemes.h`, FROZEN API).
This unit: build a reading→morpheme-ids index over the enumerated dictionary and
search it. Serialization + cache identity is Unit 4 (design §6.2 last ¶);
in-memory build at startup is design-approved ("初回起動時に構築する実装でもよい").

## §1 Objective

`ReadingIndex::build(MorphemeDictionary)` → trie keyed by NORMALIZED reading →
`commonPrefixSearch(input, offset)` and `exactSearch(reading)` per §6.2, with
§6.3 build-time quality metrics recorded and exposed.

## §2 Settled decisions (binding)

1. **Trie key = `std::u32string` (codepoint-wise)**, over `char32_t`. Positions
   are codepoints per §7. The input string passed to search functions is
   **already normalized by the CALLER** (§7 one-normalizer rule; index never
   re-normalizes input). Dictionary readings ARE normalized inside `build()`
   by the same Unit-1 `normalize()`.
2. **Own trie, not jpp's DoubleArray**: design mandates an index independent of
   the surface index; jpp's trie is byte-keyed with lattice-oriented duplicate
   handling; Unit 4 must serialize in OUR format anyway. Reference
   representation (implementation may differ internally, tests are behavioral):
   dynamic build with per-node children, then flatten into
   `std::vector<TrieNode>` with sorted contiguous children (binary search per
   edge char) and a contiguous `std::vector<uint32_t>` morpheme-id pool;
   terminal node → (poolOffset, poolCount). VERIFIED scale: 1,151,411 distinct
   readings → ≈4M trie nodes → final ≈120–150 MB, transient build ≈2× final.
   Acceptable per measured headroom (stock env peak RSS 67 MB, >1.6 GB free).
3. **`ReadingMatch` carries the reading string + id list**: §17.4 requires
   concatenated-readings auto-verification and §16 constraints will need
   readings past input end; per-query small allocations are negligible next to
   RNN work (defer any callback/visitor overload to Phase-3 profiling).
4. **Empty readings are never inserted** (§8: generating empty-reading
   morphemes is forbidden) but counted in metrics.
5. **§6.3 metrics semantics** (all fields kept, per design):
   - `totalEntries` = records seen = `dic.size()`.
   - `missingReading` = records whose reading could not be obtained at all —
     structurally 0 with our enumeration; kept for §6.3 completeness.
   - `emptyReading` = records whose OBTAINED reading (after normalization) is
     the empty string.
   - `unnormalizableReading` = 0 (Unit-1 normalizer is a total function);
     kept for §6.3 completeness / future strictness.
   - `rnnMappingFailed` = 0 **sentinel in this unit** (rnn_id is Phase 2).
   - `duplicateReadingSurface` = Σ of group sizes over (normalizedReading,
     surface) groups with ≥2 members — VERIFIED ground truth: 今日×きょう
     has 2 records (subpos 10 and 5) → metric ≥ 2 on the shipped model.
   - `distinctReadings` = number of distinct trie terminal keys (informative).
6. **Defensive offsets**: `offset == input.size()` → empty result;
   `offset > input.size()` → empty result (documented in header; no exception
   — the codebase is exceptions-off like jpp).
7. **Result ordering unspecified** — callers must not depend on it; tests use
   order-independent scans (same rule as IMPLPLAN-2 §2.7).
8. **`MorphemeId` alias** `= uint32_t` defined in this unit's header
   (§6.1 `Morpheme::id`); design §8 uses `MorphemeId` later.
9. Error channel = `jumanpp::Status` (root namespace, "util/status.hpp");
   `build` returns `InvalidParameter` for null out-pointer. No printf, no
   exceptions.
10. Fixture strategy (test-side): search/metric cases share ONE lazily-built
    const fixture (env + `MorphemeDictionary` + `ReadingIndex`, built once);
    Catch2 v2 runs sequentially so this is safe, and `build` costs seconds × 1
    instead of × 12. Error/edge cases (null out, empty dic) construct
    locally without the model.

## §3 API contract (skeleton Lead-owned; FINAL for this unit)

```cpp
// include/jumanpp_ime/reading_index.h
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "util/status.hpp"

namespace jumanpp {
namespace ime {

using MorphemeId = uint32_t;  // §6.1 Morpheme::id

// One match = one dictionary reading that is a prefix of input at offset.
struct ReadingMatch {
  std::u32string reading;          // == input.substr(offset, reading.size())
  std::vector<MorphemeId> morphemes;  // every id with exactly this reading
};

// §6.3 build-time quality metrics.
struct ReadingQualityMetrics {
  uint32_t totalEntries = 0;
  uint32_t missingReading = 0;
  uint32_t emptyReading = 0;
  uint32_t unnormalizableReading = 0;
  uint32_t rnnMappingFailed = 0;   // Phase-2 sentinel, see IMPLPLAN-3 §2.5
  uint32_t duplicateReadingSurface = 0;
  uint32_t distinctReadings = 0;
};

class ReadingIndex {
 public:
  // `dic` may be empty (default-constructed): yields an empty valid index.
  static Status build(const MorphemeDictionary& dic, ReadingIndex* result);

  // `input` MUST already be normalized (§7). `offset` is a codepoint
  // position into `input`. Returns every dictionary reading that is a
  // prefix of input.substr(offset). Result order unspecified.
  std::vector<ReadingMatch> commonPrefixSearch(
      std::u32string_view input, size_t offset) const;

  // Exact lookup of one normalized reading; empty vector if absent.
  std::vector<MorphemeId> exactSearch(std::u32string_view reading) const;

  const ReadingQualityMetrics& metrics() const noexcept;
  size_t numReadings() const noexcept;  // == metrics().distinctReadings
  bool empty() const noexcept;          // numReadings() == 0

  ReadingIndex() = default;
  ~ReadingIndex() = default;
  ReadingIndex(const ReadingIndex&) = delete;
  ReadingIndex& operator=(const ReadingIndex&) = delete;

 private:
  // Flat trie storage; POD node so the vectors can live in this header
  // (Unit 4 will serialize them directly). nodes_[0] is the root when
  // non-empty; an empty nodes_ == empty index.
  struct TrieNode {
    char32_t edge = 0;         // incoming edge label
    uint32_t firstChild = 0;  // children are nodes_[firstChild..+childCount)
    uint32_t childCount = 0;  // sorted by edge, binary-searchable
    uint32_t poolOffset = 0;  // valid iff terminal
    uint32_t poolCount = 0;   // valid iff terminal
    bool terminal = false;
  };
};

}  // namespace ime
}  // namespace jumanpp
```

(`MorphemeDictionary` forward-declared in the header to avoid include cycles:
add `class MorphemeDictionary;` inside `namespace ime`.)

## §4 Build + search algorithm (reference)

`build`:
1. Guards: `result == nullptr` → `Status::InvalidParameter()`.
2. Pass 1 — for `i` in `[0, dic.size())`:
   a. `sp = dic.reading(i)`; metrics.totalEntries++.
   b. `norm = normalize(std::string_view{sp.begin(), sp.size()})` (u32).
   c. if `norm.empty()` → metrics.emptyReading++; skip insertion.
   d. Insert `i` into trie under key `norm` (append to that key's id list;
      ids arrive in enumeration order, keep ascending).
3. Duplicate metric: group by (norm, surface) — sort a vector of
   (norm, surface, id) or use an ordered map; count group sizes ≥2 summed.
   (Sorting 1.78M (u32string,string_view) pairs is memory-heavy — instead
   hash (norm, surface) into an `unordered_map<size_t, uint32>`-style
   counter keyed by a combined hash; count entries with count ≥2 summed.
   Hash collision tolerance: acceptable for a METRIC; document this.)
4. Flatten trie into arrays; set metrics.distinctReadings.
5. Commit via locals, then move into `*result` (atomic like Unit 2).

`commonPrefixSearch(input, offset)`:
- Guard `offset > input.size()` → `{}`.
- Walk trie char-by-char from the root following `input[offset..]`; at each
  node (INCLUDING the root's children) that is terminal, emit
  `{reading=input.substr(offset, depth), ids}`; stop when a step has no child.
  Depth 0 (empty reading) never matches — empty keys were never inserted.

`exactSearch(reading)`: walk full key; return pool slice or `{}`.

## §5 Ground truth (VERIFIED: Unit 2 + lead probe3/probe3b 2026-12-10; do not re-probe)

- `dic.size()` == 1,778,692 (equals metrics.totalEntries).
- **Probe3 facts** (lead-owned /tmp/opencode/probe3{,b}.cpp over the exact
  enumeration the tests use):
  - distinct normalized readings = **1,151,411** (the C2 floor > 10000 is safe).
  - empty readings = **0** on this model (emptyReading == 0 is a VERIFIED fact,
    not just a bound).
  - reading はし → **7** records (5 nouns はし/橋/ハシ/箸/端 + verbs はし/走)
    → exactSearch(はし) size ≥ 3, in fact == 7.
  - reading いった → **11** records; among them ≥1 with surface 行った.
  - (reading きょう, surface 今日) → exactly **2** records (subpos 10, 5);
    duplicate (reading,surface) groups ≥2: 59,439 groups, 160,773 entries in
    them → duplicateReadingSurface ≥ 2 is very safe.
  - readings start with **7,816 distinct non-hiragana codepoints**: latin
    letters (346 readings; a 1-char reading `z` EXISTS), small kana (157),
    even Ω (2), → (1), ♠ (2). NEVER use ASCII or exotic-symbol strings as
    no-match probes.
  - **U+0660 (Arabic-Indic zero) never starts any reading** → C4's
    prefix-miss probe is U"۶۶۶" (three U+0660).
  - ねこぱらぱら is not a reading (exact-miss probe, VERIFIED).
  - はしっこ has 3 prefix readings (incl. は and はし) — C7's ≥1 match is safe.
- Surface 今日: records (きょう, subpos 10), (きょう, subpos 5), (こんにち,
  subpos 10).
- Surface 行った → reading いった, baseform 行く (pos 2, conjType 3,
  conjForm 10).
- きょう is 3 codepoints: き + ょ + う (small ょ is a separate codepoint —
  §7 keeps 拗音 distinctions).
- NOT entries: きう (never assert it).

## §6 Test matrix (12 cases, Catch2 v2; file tests/reading_index_test.cpp)

Fixture: shared lazily-constructed const struct (env + dic + index, model path
macro `JUMANPP_IME_TEST_MODEL`); error/edge cases build locals.

- C1 empty dictionary: `ReadingIndex::build(MorphemeDictionary{}, &idx)` →
  Ok; idx.empty(); numReadings()==0; metrics fields all 0;
  commonPrefixSearch(U"あ",0).empty().
- C2 real build: Ok; !empty(); numReadings() > 10000;
  metrics().totalEntries == 1,778,692 == dic.size().
- C3 homophones: exactSearch(U"はし") size ≥ 3; every id < dic.size() and
  normalize(reading of dic.at(id)) == U"はし" for each id.
- C4 miss: exactSearch(U"ねこぱらぱら") empty;
  commonPrefixSearch(U"۶۶۶", 0) empty — U+0660 never starts any reading
  (VERIFIED, probe3b; ASCII/symbol probes are FORBIDDEN, see §5).
- C5 prefix search full-string: commonPrefixSearch(U"はし", 0) contains a
  match with reading U"はし" whose morphemes.size() ≥ 3; for EVERY match m:
  input.compare(0, m.reading.size(), m.reading) == 0 (structural invariant).
- C6 offset mid-string: input = U"きょうはし"; commonPrefixSearch(input, 3)
  contains match reading U"はし" with ≥3 ids; every match m satisfies
  input.compare(3, m.reading.size(), m.reading) == 0.
- C7 partial-reading tail: input U"はしっこ", offset 0: at least one match;
  no match longer than input (offset + reading.size() ≤ input.size());
  matches with reading U"はし" have ≥3 ids.
- C8 boundary offsets: offset == size → empty; offset > size → empty;
  empty input with offset 0 → empty.
- C9 conjugated reading: exactSearch(U"いった") non-empty; ≥1 returned id
  has dic surface U"行った" (compare via toUtf8(dic.surface(id))).
- C10 metrics: duplicateReadingSurface ≥ 2; rnnMappingFailed == 0 (sentinel);
  every field ≤ totalEntries.
- C11 consistency over probes {はし, きょう, いった}: exactSearch non-empty
  for each; all returned ids satisfy normalize(dic.reading(id)) == probe.
  (きょう verified via 今日; いった via 行った.)
- C12 null guard: `ReadingIndex::build(dic, nullptr)` → non-Ok Status.

Bounds/edge notes: no test may depend on match order (scan assertions);
C3/C9/C11 oracle the dictionary itself (no re-probing stock jumanpp).

## §7 RED protocol

Skeleton state: `reading_index.h` as §3 (with `class MorphemeDictionary;`
forward decl), `src/dictionary/reading_index.cpp` with stubs (build → Ok +
zeroed empty index; searches → `{}`), CMake target `ime_reading_index_test`
(links `jpp_core jpp_jumandic utf8proc_static`; sources: test_main,
reading_index_test, src/dictionary/reading_index.cpp, src/dictionary/morphemes.cpp,
src/util/normalize.cpp; compile def JUMANPP_IME_TEST_MODEL).

Expected honest RED: C2, C3, C5, C6 (the はし match), C7 (≥1 match), C9, C10
(duplicates ≥ 2), C11 fail against the empty stub index. C1, C4, C8, C12 pass
trivially (stub already returns empty/Ok — acceptable, mirrors Unit-2 case 1).
Target ≈ 8 failing / 4 trivially passing. If any ground-truth expectation
looks wrong, STOP and report instead of editing expectations (§7 of TDD).
