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

// Unit 4 tests: ReadingIndex cache — serialization + identity (design
// §6.2 last ¶). Case matrix and ground truth are BINDING:
// docs/phase1/IMPLPLAN-4-reading-index-cache.md §5/§6.
// RED delegate fills in TEST_CASE bodies; this shell fixes includes only.
#include <filesystem>
#include <string>
#include <vector>

#include "catch.hpp"

#include "core/env.h"

#include "eternitype/bad_reading.h"
#include "eternitype/morphemes.h"
#include "eternitype/normalize.h"
#include "eternitype/reading_index.h"
#include "eternitype/reading_index_cache.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string_view>

namespace {

namespace jime = eternitype;

const std::string kModelPath = ETERNITYPE_TEST_MODEL;

std::string tempPath(const std::string& label, int n) {
  const std::string path = std::string("/tmp/opencode/jppime_cache_test_") +
                           label + "_" + std::to_string(n) + ".bin";
  std::filesystem::create_directories(
      std::filesystem::path(path).parent_path());
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
  return path;
}

struct LoadedEnv {
  jumanpp::core::JumanppEnv env;
  bool ok = false;

  LoadedEnv() { ok = env.loadModel(kModelPath).isOk(); }
};

LoadedEnv& modelResources() {
  static LoadedEnv loaded;
  return loaded;
}

jumanpp::core::JumanppEnv& modelEnv() { return modelResources().env; }

bool modelEnvOk() { return modelResources().ok; }

struct SharedFixture {
  jumanpp::core::JumanppEnv& env;
  jime::MorphemeDictionary dict;
  jime::ReadingIndex idx;
  jime::ReadingIndexIdentity identity;
  bool ok = false;

  SharedFixture() : env(modelResources().env) {
    if (!modelResources().ok) {
      return;
    }
    if (!jime::MorphemeDictionary::load(&env, &dict).isOk()) {
      return;
    }
    if (!jime::computeReadingIndexIdentity(env, kModelPath, &identity).isOk()) {
      return;
    }
    if (!jime::ReadingIndex::build(dict, &idx).isOk()) {
      return;
    }
    ok = true;
  }
};

const SharedFixture& shared() {
  static const SharedFixture fixture;
  return fixture;
}

void checkMetricsEqual(const jime::ReadingQualityMetrics& actual,
                       const jime::ReadingQualityMetrics& expected) {
  CHECK(actual.totalEntries == expected.totalEntries);
  CHECK(actual.missingReading == expected.missingReading);
  CHECK(actual.emptyReading == expected.emptyReading);
  CHECK(actual.unnormalizableReading == expected.unnormalizableReading);
  CHECK(actual.rnnMappingFailed == expected.rnnMappingFailed);
  CHECK(actual.duplicateReadingSurface == expected.duplicateReadingSurface);
  CHECK(actual.distinctReadings == expected.distinctReadings);
  CHECK(actual.badReadingFiltered == expected.badReadingFiltered);
}

std::vector<jime::MorphemeId> sortedIds(std::vector<jime::MorphemeId> ids) {
  std::sort(ids.begin(), ids.end());
  return ids;
}

std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return {};
  }
  return std::string(std::istreambuf_iterator<char>(in),
                     std::istreambuf_iterator<char>());
}

void writeFile(const std::string& path, const std::string& bytes) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

uint32_t readLeU32(const std::string& bytes, size_t offset) {
  return static_cast<uint32_t>(static_cast<unsigned char>(bytes[offset])) |
         (static_cast<uint32_t>(static_cast<unsigned char>(bytes[offset + 1]))
          << 8) |
         (static_cast<uint32_t>(static_cast<unsigned char>(bytes[offset + 2]))
          << 16) |
         (static_cast<uint32_t>(static_cast<unsigned char>(bytes[offset + 3]))
          << 24);
}

void writeLeU32(std::string* bytes, size_t offset, uint32_t value) {
  for (size_t i = 0; i < 4; ++i) {
    (*bytes)[offset + i] =
        static_cast<char>((value >> (8 * i)) & 0xFFu);
  }
}

}  // namespace

TEST_CASE("C1 identity content matches model facts") {
  jime::ReadingIndexIdentity identity;
  REQUIRE(modelEnvOk());
  REQUIRE(jime::computeReadingIndexIdentity(modelEnv(), kModelPath, &identity)
              .isOk());
  CHECK(identity.normalizationVersion == jime::kNormalizationVersion);
  CHECK(identity.jumanppVersion == "2.0.0-rc4");
  CHECK(identity.modelFileSize == std::filesystem::file_size(kModelPath));
  CHECK(identity.modelMtimeSec > 0);
  REQUIRE(identity.parts.size() == 3);
  CHECK(identity.parts[0].kind == 0u);
  CHECK(identity.parts[0].comment == "20210915-2a1662a");
  CHECK(identity.parts[0].dataSize > 0);
  CHECK(identity.parts[0].blobCount > 0);
  CHECK(identity.parts[1].comment ==
        "K:20210809-0011280 L:20210116-10aab9fb F:20171214-9d125cb");
  CHECK(identity.parts[1].dataSize > 0);
  CHECK(identity.parts[2].comment.empty());
  CHECK(identity.parts[2].kind == 2u);
  CHECK(jime::kBadReadingFilterVersion == 1u);
  CHECK(identity.filterVersion == jime::kBadReadingFilterVersion);
}

TEST_CASE("C2 identity computation is deterministic") {
  REQUIRE(modelEnvOk());
  jime::ReadingIndexIdentity first;
  jime::ReadingIndexIdentity second;
  REQUIRE(jime::computeReadingIndexIdentity(modelEnv(), kModelPath, &first)
              .isOk());
  REQUIRE(jime::computeReadingIndexIdentity(modelEnv(), kModelPath, &second)
              .isOk());
  CHECK(first == second);
  CHECK_FALSE(first != second);
}

TEST_CASE("C3 raw index blob roundtrips") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  std::string blob;
  REQUIRE(fx.idx.serializeTo(&blob).isOk());
  REQUIRE_FALSE(blob.empty());
  jime::ReadingIndex restored;
  REQUIRE(restored.deserializeFrom(blob).isOk());
  CHECK(restored.numReadings() == fx.idx.numReadings());
  checkMetricsEqual(restored.metrics(), fx.idx.metrics());
  CHECK(sortedIds(restored.exactSearch(U"はし")) ==
        sortedIds(fx.idx.exactSearch(U"はし")));
}

TEST_CASE("C4 cache file roundtrips through save and load") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::string path = tempPath("C4", 1);
  REQUIRE(jime::saveReadingIndex(path, fx.identity, fx.idx).isOk());
  jime::ReadingIndex restored;
  REQUIRE(jime::loadReadingIndex(path, fx.identity, &restored).isOk());
  CHECK(restored.numReadings() == 1068847u);
  checkMetricsEqual(restored.metrics(), fx.idx.metrics());
  CHECK(sortedIds(restored.exactSearch(U"はし")) ==
        sortedIds(fx.idx.exactSearch(U"はし")));
  CHECK(restored.commonPrefixSearch(U"はしっこ", 0).size() == 3u);
}

TEST_CASE("C5 empty index roundtrips") {
  REQUIRE(modelEnvOk());
  jime::ReadingIndexIdentity identity;
  REQUIRE(jime::computeReadingIndexIdentity(modelEnv(), kModelPath, &identity)
              .isOk());
  const std::string path = tempPath("C5", 1);
  jime::ReadingIndex emptyIndex;
  REQUIRE(jime::saveReadingIndex(path, identity, emptyIndex).isOk());
  jime::ReadingIndex restored;
  REQUIRE(jime::loadReadingIndex(path, identity, &restored).isOk());
  CHECK(restored.empty());
  CHECK(restored.numReadings() == 0u);
}

TEST_CASE("C6 identity mismatch is rejected") {
  REQUIRE(modelEnvOk());
  jime::ReadingIndexIdentity identity;
  REQUIRE(jime::computeReadingIndexIdentity(modelEnv(), kModelPath, &identity)
              .isOk());
  const std::string path = tempPath("C6", 1);
  jime::ReadingIndex emptyIndex;
  REQUIRE(jime::saveReadingIndex(path, identity, emptyIndex).isOk());

  jime::ReadingIndexIdentity sizeTampered = identity;
  sizeTampered.modelFileSize += 1;
  jime::ReadingIndex out;
  CHECK_FALSE(jime::loadReadingIndex(path, sizeTampered, &out).isOk());

  jime::ReadingIndexIdentity versionTampered = identity;
  versionTampered.normalizationVersion = 999;
  CHECK_FALSE(jime::loadReadingIndex(path, versionTampered, &out).isOk());
}

TEST_CASE("C7 loadOrBuild serves a cache hit") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::string path = tempPath("C7", 1);
  REQUIRE(jime::saveReadingIndex(path, fx.identity, fx.idx).isOk());
  jime::ReadingIndex out;
  REQUIRE(jime::loadOrBuildReadingIndex(path, fx.identity,
                                        jime::MorphemeDictionary{}, &out, false)
              .isOk());
  CHECK(out.numReadings() == 1068847u);
  checkMetricsEqual(out.metrics(), fx.idx.metrics());
}

TEST_CASE("C8 loadOrBuild builds on a cache miss without saving") {
  REQUIRE(modelEnvOk());
  jime::ReadingIndexIdentity identity;
  REQUIRE(jime::computeReadingIndexIdentity(modelEnv(), kModelPath, &identity)
              .isOk());
  const std::string path = tempPath("C8", 1);
  jime::ReadingIndex out;
  REQUIRE(jime::loadOrBuildReadingIndex(path, identity,
                                        jime::MorphemeDictionary{}, &out, false)
              .isOk());
  CHECK(out.numReadings() == 0u);
  CHECK_FALSE(std::filesystem::exists(path));
}

TEST_CASE("C9 loadOrBuild builds and saves on a cache miss") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::string path = tempPath("C9", 1);
  jime::ReadingIndex out;
  REQUIRE(jime::loadOrBuildReadingIndex(path, fx.identity, fx.dict, &out, true)
              .isOk());
  CHECK(out.numReadings() == 1068847u);
  checkMetricsEqual(out.metrics(), fx.idx.metrics());
  CHECK(std::filesystem::exists(path));
  jime::ReadingIndex reloaded;
  REQUIRE(jime::loadReadingIndex(path, fx.identity, &reloaded).isOk());
  CHECK(reloaded.numReadings() == 1068847u);
}

TEST_CASE("C10 corrupt cache is rebuilt and overwritten") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::string path = tempPath("C10", 1);
  writeFile(path, std::string(64, 'x'));
  jime::ReadingIndex out;
  REQUIRE(jime::loadOrBuildReadingIndex(path, fx.identity, fx.dict, &out, true)
              .isOk());
  checkMetricsEqual(out.metrics(), fx.idx.metrics());
  jime::ReadingIndex reloaded;
  REQUIRE(jime::loadReadingIndex(path, fx.identity, &reloaded).isOk());
}

TEST_CASE("C11 mismatched cache is rebuilt and reframed") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::string path = tempPath("C11", 1);
  jime::ReadingIndexIdentity identityA = fx.identity;
  jime::ReadingIndexIdentity identityB = fx.identity;
  identityB.modelFileSize += 1;
  REQUIRE(jime::saveReadingIndex(path, identityA, fx.idx).isOk());
  jime::ReadingIndex out;
  REQUIRE(jime::loadOrBuildReadingIndex(path, identityB, fx.dict, &out, true)
              .isOk());
  checkMetricsEqual(out.metrics(), fx.idx.metrics());
  jime::ReadingIndex underB;
  REQUIRE(jime::loadReadingIndex(path, identityB, &underB).isOk());
  jime::ReadingIndex underA;
  CHECK_FALSE(jime::loadReadingIndex(path, identityA, &underA).isOk());
}

TEST_CASE("C12 errors and edges") {
  const auto& fx = shared();
  REQUIRE(fx.ok);

  CHECK_FALSE(
      jime::computeReadingIndexIdentity(fx.env, kModelPath, nullptr).isOk());

  const std::string missingPath = tempPath("C12b", 1);
  jime::ReadingIndex out;
  CHECK_FALSE(
      jime::loadReadingIndex(missingPath, fx.identity, &out).isOk());
  CHECK_FALSE(
      jime::loadReadingIndex(missingPath, fx.identity, nullptr).isOk());

  CHECK_FALSE(jime::saveReadingIndex("/nonexistent-dir-xyz/f.bin", fx.identity,
                                     fx.idx)
                  .isOk());

  const std::string truncPath = tempPath("C12e", 1);
  REQUIRE(jime::saveReadingIndex(truncPath, fx.identity, fx.idx).isOk());
  std::string bytes = readFile(truncPath);
  if (bytes.size() >= 100) {
    bytes.resize(bytes.size() - 100);
  } else {
    bytes.clear();
  }
  writeFile(truncPath, bytes);
  jime::ReadingIndex truncated;
  CHECK_FALSE(
      jime::loadReadingIndex(truncPath, fx.identity, &truncated).isOk());

  jime::ReadingIndex rebuilt;
  CHECK(jime::loadOrBuildReadingIndex("/nonexistent-dir-xyz/f.bin", fx.identity,
                                      fx.dict, &rebuilt, true)
            .isOk());
  CHECK(rebuilt.numReadings() == 1068847u);
}

TEST_CASE("C13 filterVersion mismatch is rejected and rebuilt") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::string path = tempPath("C13", 1);
  const jime::ReadingIndexIdentity current = fx.identity;
  jime::ReadingIndexIdentity stale = fx.identity;
  stale.filterVersion = current.filterVersion + 1u;
  REQUIRE(jime::saveReadingIndex(path, current, fx.idx).isOk());

  jime::ReadingIndex out;
  CHECK_FALSE(jime::loadReadingIndex(path, stale, &out).isOk());

  jime::ReadingIndex rebuilt;
  REQUIRE(jime::loadOrBuildReadingIndex(path, stale, fx.dict, &rebuilt, true)
              .isOk());
  checkMetricsEqual(rebuilt.metrics(), fx.idx.metrics());
  jime::ReadingIndex reloaded;
  REQUIRE(jime::loadReadingIndex(path, stale, &reloaded).isOk());
  CHECK(reloaded.numReadings() == fx.idx.numReadings());
}

TEST_CASE("C14 metrics roundtrip preserves badReadingFiltered") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::string path = tempPath("C14", 1);
  REQUIRE(jime::saveReadingIndex(path, fx.identity, fx.idx).isOk());
  jime::ReadingIndex restored;
  REQUIRE(jime::loadReadingIndex(path, fx.identity, &restored).isOk());
  CHECK(restored.metrics().badReadingFiltered == 84735u);
  CHECK(restored.metrics().badReadingFiltered ==
        fx.idx.metrics().badReadingFiltered);
}

TEST_CASE("C15 stale framing layout is rejected and rebuilt") {
  const auto& fx = shared();
  REQUIRE(fx.ok);
  const std::string path = tempPath("C15", 1);

  // Framing layout: "JPPIME" (0..5), formatVersion u32 @6,
  // normalizationVersion u32 @10, filterVersion u32 @14, modelFileSize u64
  // @18. The filterVersion slot is the u32 right after normalizationVersion.
  constexpr size_t kFormatVersionOffset = 6;
  constexpr size_t kFilterVersionOffset = 14;

  REQUIRE(jime::saveReadingIndex(path, fx.identity, fx.idx).isOk());
  std::string bytes = readFile(path);
  REQUIRE(bytes.size() >= kFilterVersionOffset + 4);
  writeLeU32(&bytes, kFilterVersionOffset, fx.identity.filterVersion + 1u);
  writeFile(path, bytes);

  jime::ReadingIndex out;
  CHECK_FALSE(jime::loadReadingIndex(path, fx.identity, &out).isOk());

  REQUIRE(jime::saveReadingIndex(path, fx.identity, fx.idx).isOk());
  bytes = readFile(path);
  REQUIRE(bytes.size() >= kFormatVersionOffset + 4);
  writeLeU32(&bytes, kFormatVersionOffset, 1u);
  writeFile(path, bytes);
  CHECK_FALSE(jime::loadReadingIndex(path, fx.identity, &out).isOk());

  jime::ReadingIndex rebuilt;
  REQUIRE(jime::loadOrBuildReadingIndex(path, fx.identity, fx.dict, &rebuilt,
                                        true)
              .isOk());
  checkMetricsEqual(rebuilt.metrics(), fx.idx.metrics());
  jime::ReadingIndex reloaded;
  REQUIRE(jime::loadReadingIndex(path, fx.identity, &reloaded).isOk());
  CHECK(reloaded.numReadings() == fx.idx.numReadings());
}
