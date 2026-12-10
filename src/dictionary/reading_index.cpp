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

// Unit 3: ReadingIndex::build + searches (design §6.2, §6.3).
// Builds a codepoint-keyed trie over normalized dictionary readings and
// flattens it into the header's contiguous node/pool storage.
#include "eternitype/reading_index.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "le_bytes.h"
#include "eternitype/bad_reading.h"
#include "eternitype/morphemes.h"
#include "eternitype/normalize.h"

using jumanpp::Status;
using jumanpp::StringPiece;

namespace eternitype {
namespace {

using detail::putU8;
using detail::putU32;
using detail::putU64;
using detail::BlobReader;

constexpr uint32_t kNone = 0xFFFFFFFFu;

struct BuildNode {
  char32_t edge = 0;
  uint32_t firstChild = kNone;
  uint32_t nextSibling = kNone;
  uint32_t idHead = kNone;
  uint32_t idTail = kNone;
};

uint64_t edgeKey(uint32_t node, char32_t edge) {
  return (static_cast<uint64_t>(node) << 32) |
         static_cast<uint64_t>(static_cast<uint32_t>(edge));
}

uint64_t mix(uint64_t h, uint64_t value) {
  h ^= value;
  h *= 1099511628211ULL;
  return h;
}

uint64_t combinedHash(std::u32string_view reading, StringPiece surface) {
  uint64_t h = 1469598103934665603ULL;
  for (char32_t cp : reading) {
    h = mix(h, static_cast<uint64_t>(cp));
  }
  h = mix(h, 0xFFFFFFFFULL);
  for (size_t i = 0; i < surface.size(); ++i) {
    h = mix(h, static_cast<unsigned char>(surface[i]));
  }
  return h;
}

}  // namespace

Status ReadingIndex::build(const MorphemeDictionary& dic,
                            ReadingIndex* result) {
  if (result == nullptr) {
    return Status::InvalidParameter()
           << "ReadingIndex::build: null result pointer";
  }

  ReadingQualityMetrics metrics;
  const size_t count = dic.size();
  metrics.totalEntries = static_cast<uint32_t>(count);

  BadReadingFilter badReadings;
  JPP_RETURN_IF_ERROR(BadReadingFilter::build(dic, &badReadings));

  std::vector<BuildNode> buildNodes;
  buildNodes.emplace_back();

  std::vector<uint32_t> idValues;
  std::vector<uint32_t> idNext;
  idValues.reserve(count);
  idNext.reserve(count);

  std::unordered_map<uint64_t, uint32_t> childIndex;
  childIndex.reserve(count * 3);
  std::unordered_map<uint64_t, uint32_t> duplicateCounts;
  duplicateCounts.reserve(count);

  for (size_t i = 0; i < count; ++i) {
    const StringPiece sp = dic.reading(i);
    const std::u32string norm =
        normalize(std::string_view{sp.data(), sp.size()});
    if (norm.empty()) {
      ++metrics.emptyReading;
      continue;
    }
    if (badReadings.isBad(dic.surface(i), sp, dic.autogenMarkerOf(i))) {
      ++metrics.badReadingFiltered;
      continue;
    }

    uint32_t node = 0;
    for (char32_t cp : norm) {
      const uint64_t key = edgeKey(node, cp);
      auto found = childIndex.find(key);
      uint32_t next;
      if (found == childIndex.end()) {
        next = static_cast<uint32_t>(buildNodes.size());
        BuildNode created;
        created.edge = cp;
        created.nextSibling = buildNodes[node].firstChild;
        buildNodes.push_back(created);
        buildNodes[node].firstChild = next;
        childIndex.emplace(key, next);
      } else {
        next = found->second;
      }
      node = next;
    }

    const uint32_t slot = static_cast<uint32_t>(idValues.size());
    idValues.push_back(static_cast<uint32_t>(i));
    idNext.push_back(kNone);
    if (buildNodes[node].idHead == kNone) {
      buildNodes[node].idHead = slot;
      buildNodes[node].idTail = slot;
    } else {
      idNext[buildNodes[node].idTail] = slot;
      buildNodes[node].idTail = slot;
    }

    ++duplicateCounts[combinedHash(norm, dic.surface(i))];
  }

  for (const auto& entry : duplicateCounts) {
    if (entry.second >= 2) {
      metrics.duplicateReadingSurface += entry.second;
    }
  }
  duplicateCounts.clear();
  childIndex.clear();

  std::vector<TrieNode> nodes;
  std::vector<MorphemeId> pool;
  if (buildNodes[0].firstChild != kNone) {
    std::vector<uint32_t> finalIndex(buildNodes.size(), kNone);
    std::vector<uint32_t> queue;
    queue.reserve(buildNodes.size());
    nodes.reserve(buildNodes.size());

    nodes.emplace_back();
    finalIndex[0] = 0;
    queue.push_back(0);

    std::vector<uint32_t> children;
    for (size_t head = 0; head < queue.size(); ++head) {
      const uint32_t buildIndex = queue[head];
      const uint32_t finalNode = finalIndex[buildIndex];

      children.clear();
      for (uint32_t child = buildNodes[buildIndex].firstChild; child != kNone;
           child = buildNodes[child].nextSibling) {
        children.push_back(child);
      }
      std::sort(children.begin(), children.end(),
                [&buildNodes](uint32_t a, uint32_t b) {
                  return buildNodes[a].edge < buildNodes[b].edge;
                });

      const uint32_t firstChild = static_cast<uint32_t>(nodes.size());
      for (uint32_t child : children) {
        TrieNode trieNode;
        trieNode.edge = buildNodes[child].edge;
        if (buildNodes[child].idHead != kNone) {
          trieNode.terminal = true;
          trieNode.poolOffset = static_cast<uint32_t>(pool.size());
          for (uint32_t slot = buildNodes[child].idHead; slot != kNone;
               slot = idNext[slot]) {
            pool.push_back(idValues[slot]);
            ++trieNode.poolCount;
          }
          ++metrics.distinctReadings;
        }
        finalIndex[child] = static_cast<uint32_t>(nodes.size());
        nodes.push_back(trieNode);
        queue.push_back(child);
      }
      nodes[finalNode].firstChild = children.empty() ? 0 : firstChild;
      nodes[finalNode].childCount = static_cast<uint32_t>(children.size());
    }
  }

  result->nodes_ = std::move(nodes);
  result->pool_ = std::move(pool);
  result->metrics_ = metrics;
  return Status::Ok();
}

uint32_t ReadingIndex::findChild(uint32_t node, char32_t cp) const noexcept {
  const TrieNode& current = nodes_[node];
  uint32_t lo = current.firstChild;
  uint32_t hi = current.firstChild + current.childCount;
  while (lo < hi) {
    const uint32_t mid = lo + (hi - lo) / 2;
    if (nodes_[mid].edge < cp) {
      lo = mid + 1;
    } else if (nodes_[mid].edge > cp) {
      hi = mid;
    } else {
      return mid;
    }
  }
  return kNone;
}

std::vector<ReadingMatch> ReadingIndex::commonPrefixSearch(
    std::u32string_view input, size_t offset) const {
  std::vector<ReadingMatch> matches;
  if (offset > input.size() || nodes_.empty()) {
    return matches;
  }

  uint32_t node = 0;
  size_t depth = 0;
  while (offset + depth < input.size()) {
    const char32_t cp = input[offset + depth];
    const uint32_t found = findChild(node, cp);
    if (found == kNone) {
      break;
    }
    node = found;
    ++depth;
    if (nodes_[node].terminal) {
      ReadingMatch match;
      match.reading = input.substr(offset, depth);
      const TrieNode& terminal = nodes_[node];
      match.morphemes.assign(pool_.begin() + terminal.poolOffset,
                             pool_.begin() + terminal.poolOffset +
                                 terminal.poolCount);
      matches.push_back(std::move(match));
    }
  }
  return matches;
}

std::vector<MorphemeId> ReadingIndex::exactSearch(
    std::u32string_view reading) const {
  if (nodes_.empty()) {
    return {};
  }
  uint32_t node = 0;
  for (char32_t cp : reading) {
    const uint32_t found = findChild(node, cp);
    if (found == kNone) {
      return {};
    }
    node = found;
  }
  const TrieNode& terminal = nodes_[node];
  if (!terminal.terminal) {
    return {};
  }
  return std::vector<MorphemeId>(
      pool_.begin() + terminal.poolOffset,
      pool_.begin() + terminal.poolOffset + terminal.poolCount);
}

Status ReadingIndex::serializeTo(std::string* out) const {
  if (out == nullptr) {
    return Status::InvalidParameter()
           << "ReadingIndex::serializeTo: null out pointer";
  }
  out->clear();
  out->reserve(4 + 8 + nodes_.size() * 21 + 8 + pool_.size() * 4 + 36);

  putU32(out, 2);  // payloadVersion
  putU64(out, static_cast<uint64_t>(nodes_.size()));
  for (const TrieNode& node : nodes_) {
    putU32(out, static_cast<uint32_t>(node.edge));
    putU32(out, node.firstChild);
    putU32(out, node.childCount);
    putU32(out, node.poolOffset);
    putU32(out, node.poolCount);
    putU8(out, node.terminal ? 1 : 0);
  }
  putU64(out, static_cast<uint64_t>(pool_.size()));
  for (MorphemeId id : pool_) {
    putU32(out, id);
  }
  putU32(out, metrics_.totalEntries);
  putU32(out, metrics_.missingReading);
  putU32(out, metrics_.emptyReading);
  putU32(out, metrics_.unnormalizableReading);
  putU32(out, metrics_.rnnMappingFailed);
  putU32(out, metrics_.duplicateReadingSurface);
  putU32(out, metrics_.distinctReadings);
  putU64(out, metrics_.badReadingFiltered);
  return Status::Ok();
}

Status ReadingIndex::deserializeFrom(std::string_view blob) {
  BlobReader reader{blob};

  const uint32_t payloadVersion = reader.u32();
  if (!reader.ok) {
    return Status::InvalidState()
           << "ReadingIndex::deserializeFrom: blob too short";
  }
  if (payloadVersion != 2) {
    return Status::InvalidState()
           << "ReadingIndex::deserializeFrom: unknown payload version "
           << payloadVersion;
  }

  const uint64_t nodeCount = reader.u64();
  if (!reader.ok) {
    return Status::InvalidState()
           << "ReadingIndex::deserializeFrom: truncated node count";
  }
  if (nodeCount > static_cast<uint64_t>(reader.remaining()) / 21) {
    return Status::InvalidState()
           << "ReadingIndex::deserializeFrom: node count exceeds blob";
  }
  std::vector<TrieNode> nodes;
  nodes.reserve(static_cast<size_t>(nodeCount));
  for (uint64_t i = 0; i < nodeCount; ++i) {
    TrieNode node;
    node.edge = static_cast<char32_t>(reader.u32());
    node.firstChild = reader.u32();
    node.childCount = reader.u32();
    node.poolOffset = reader.u32();
    node.poolCount = reader.u32();
    node.terminal = reader.u8() != 0;
    if (!reader.ok) {
      return Status::InvalidState()
             << "ReadingIndex::deserializeFrom: truncated node";
    }
    nodes.push_back(node);
  }

  const uint64_t poolCount = reader.u64();
  if (!reader.ok) {
    return Status::InvalidState()
           << "ReadingIndex::deserializeFrom: truncated pool count";
  }
  if (poolCount > static_cast<uint64_t>(reader.remaining()) / 4) {
    return Status::InvalidState()
           << "ReadingIndex::deserializeFrom: pool count exceeds blob";
  }
  std::vector<MorphemeId> pool;
  pool.reserve(static_cast<size_t>(poolCount));
  for (uint64_t i = 0; i < poolCount; ++i) {
    pool.push_back(reader.u32());
    if (!reader.ok) {
      return Status::InvalidState()
             << "ReadingIndex::deserializeFrom: truncated pool entry";
    }
  }

  ReadingQualityMetrics metrics;
  metrics.totalEntries = reader.u32();
  metrics.missingReading = reader.u32();
  metrics.emptyReading = reader.u32();
  metrics.unnormalizableReading = reader.u32();
  metrics.rnnMappingFailed = reader.u32();
  metrics.duplicateReadingSurface = reader.u32();
  metrics.distinctReadings = reader.u32();
  metrics.badReadingFiltered = reader.u64();
  if (!reader.ok) {
    return Status::InvalidState()
           << "ReadingIndex::deserializeFrom: truncated metrics";
  }

  if (nodes.empty() && !pool.empty()) {
    return Status::InvalidState()
           << "ReadingIndex::deserializeFrom: empty trie with non-empty pool";
  }

  nodes_ = std::move(nodes);
  pool_ = std::move(pool);
  metrics_ = metrics;
  return Status::Ok();
}

}  // namespace eternitype
