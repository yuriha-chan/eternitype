// Copyright 2026 Yuriha
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "util/status.hpp"

namespace eternitype {

// §6.1 Morpheme::id type; alias shared by the index/constraint layers.
using MorphemeId = uint32_t;

class MorphemeDictionary;

// One match = one dictionary reading that is a prefix of the input at
// `offset`. Result order is unspecified; callers must not depend on it.
struct ReadingMatch {
  std::u32string reading;  // == input.substr(offset, reading.size())
  std::vector<MorphemeId> morphemes;  // every id with exactly this reading
};

// §6.3 build-time quality metrics (recorded by ReadingIndex::build).
struct ReadingQualityMetrics {
  uint32_t totalEntries = 0;
  uint32_t missingReading = 0;
  uint32_t emptyReading = 0;
  uint32_t unnormalizableReading = 0;  // 0: normalizer is total (IMPLPLAN-3 §2.5)
  uint32_t rnnMappingFailed = 0;        // Phase-2 sentinel, IMPLPLAN-3 §2.5
  uint32_t duplicateReadingSurface = 0;
  uint32_t distinctReadings = 0;
  // Stage C: records skipped by BadReadingFilter (union
  // R1k|R2|R3|F4a|F4b); they stay in the dictionary but never enter the trie.
  uint64_t badReadingFiltered = 0;
};

// §6.2 reading reverse index: normalized_reading -> List<MorphemeId>, trie.
// The `input` passed to the search functions MUST already be normalized
// (design §7 one-normalizer rule; build() itself normalizes dictionary
// readings with the same function). Positions are CODEPOINTS, not bytes.
class ReadingIndex {
 public:
  // `dic` may be empty (default-constructed): yields an empty valid index.
  // Null `result` -> Status::InvalidParameter().
  static jumanpp::Status build(const MorphemeDictionary& dic, ReadingIndex* result);

  // Every dictionary reading that is a prefix of input.substr(offset).
  // offset == input.size() -> {}; offset > input.size() -> {} (defensive).
  std::vector<ReadingMatch> commonPrefixSearch(
      std::u32string_view input, size_t offset) const;

  // Exact lookup of one normalized reading; empty vector if absent.
  std::vector<MorphemeId> exactSearch(std::u32string_view reading) const;

  // Unit 4 (§6.2 serialization): raw index codec. Blob layout is
  // IMPLPLAN-4 §4.1 (docs/phase1/IMPLPLAN-4-reading-index-cache.md).
  // Null `out` -> InvalidParameter. Re-callable. `deserializeFrom`
  // fully replaces the index contents on Ok; unknown version or a
  // corrupt/truncated blob -> non-Ok Status.
  jumanpp::Status serializeTo(std::string* out) const;
  jumanpp::Status deserializeFrom(std::string_view blob);

  const ReadingQualityMetrics& metrics() const noexcept { return metrics_; }
  size_t numReadings() const noexcept { return metrics_.distinctReadings; }
  bool empty() const noexcept { return numReadings() == 0; }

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

  // Binary-search nodes_[node]'s children block (sorted by edge) for `cp`.
  // Returns kNone (0xFFFFFFFFu) when absent. Requires !nodes_.empty();
  // both search functions guard this before first use.
  uint32_t findChild(uint32_t node, char32_t cp) const noexcept;

  std::vector<TrieNode> nodes_;
  std::vector<MorphemeId> pool_;
  ReadingQualityMetrics metrics_;
};

}  // namespace eternitype
