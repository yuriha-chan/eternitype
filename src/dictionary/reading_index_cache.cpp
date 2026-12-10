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

// Unit 4: ReadingIndex cache — identity synthesis, file framing, and the
// §6.2 load-or-rebuild policy. Byte layouts follow IMPLPLAN-4 §4.2/§4.3.
#include "eternitype/reading_index_cache.h"

#include <sys/stat.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/impl/model_format.h"
#include "le_bytes.h"
#include "eternitype/bad_reading.h"
#include "eternitype/normalize.h"
#include "eternitype/reading_index.h"

using jumanpp::Status;
using jumanpp::StringPiece;
namespace core = jumanpp::core;

namespace eternitype {
namespace {

using detail::putU32;
using detail::putU64;
using detail::putI64;
using detail::BlobReader;

}  // namespace

bool operator==(const ReadingIndexIdentity& lhs,
                const ReadingIndexIdentity& rhs) {
  if (lhs.normalizationVersion != rhs.normalizationVersion ||
      lhs.filterVersion != rhs.filterVersion ||
      lhs.modelFileSize != rhs.modelFileSize ||
      lhs.modelMtimeSec != rhs.modelMtimeSec ||
      lhs.jumanppVersion != rhs.jumanppVersion ||
      lhs.parts.size() != rhs.parts.size()) {
    return false;
  }
  for (size_t i = 0; i < lhs.parts.size(); ++i) {
    const ReadingIndexIdentityPart& a = lhs.parts[i];
    const ReadingIndexIdentityPart& b = rhs.parts[i];
    if (a.kind != b.kind || a.comment != b.comment ||
        a.dataSize != b.dataSize || a.blobCount != b.blobCount) {
      return false;
    }
  }
  return true;
}

bool operator!=(const ReadingIndexIdentity& lhs,
                const ReadingIndexIdentity& rhs) {
  return !(lhs == rhs);
}

Status computeReadingIndexIdentity(const core::JumanppEnv& env,
                                    const std::string& modelPath,
                                    ReadingIndexIdentity* out) {
  if (out == nullptr) {
    return Status::InvalidParameter()
           << "computeReadingIndexIdentity: null out pointer";
  }

  struct stat st {};
  if (::stat(modelPath.c_str(), &st) != 0) {
    return Status::InvalidState()
           << "computeReadingIndexIdentity: stat failed for " << modelPath;
  }

  core::VersionInfo version;
  env.fillVersion(&version);
  const core::model::ModelInfo info = env.modelInfoCopy();

  ReadingIndexIdentity identity;
  identity.normalizationVersion = kNormalizationVersion;
  identity.filterVersion = kBadReadingFilterVersion;
  identity.modelFileSize = static_cast<uint64_t>(st.st_size);
  identity.modelMtimeSec = static_cast<int64_t>(st.st_mtime);
  identity.jumanppVersion = version.binary;
  identity.parts.reserve(info.parts.size());
  for (const core::model::ModelPart& part : info.parts) {
    ReadingIndexIdentityPart entry;
    entry.kind = static_cast<uint32_t>(part.kind);
    entry.comment = part.comment;
    uint64_t dataSize = 0;
    for (const StringPiece& blob : part.data) {
      dataSize += static_cast<uint64_t>(blob.size());
    }
    entry.dataSize = dataSize;
    entry.blobCount = static_cast<uint32_t>(part.data.size());
    identity.parts.push_back(std::move(entry));
  }

  *out = std::move(identity);
  return Status::Ok();
}

Status saveReadingIndex(const std::string& path,
                        const ReadingIndexIdentity& identity,
                        const ReadingIndex& index) {
  std::string payload;
  JPP_RETURN_IF_ERROR(index.serializeTo(&payload));

  std::string blob;
  blob.reserve(6 + 4 + 4 + 4 + 8 + 8 + 4 + identity.jumanppVersion.size() + 8 +
               identity.parts.size() * 20 + 8 + payload.size());
  blob.append("JPPIME", 6);
  putU32(&blob, 2);  // formatVersion
  putU32(&blob, identity.normalizationVersion);
  putU32(&blob, identity.filterVersion);
  putU64(&blob, identity.modelFileSize);
  putI64(&blob, identity.modelMtimeSec);
  putU32(&blob, static_cast<uint32_t>(identity.jumanppVersion.size()));
  blob.append(identity.jumanppVersion);
  putU64(&blob, static_cast<uint64_t>(identity.parts.size()));
  for (const ReadingIndexIdentityPart& part : identity.parts) {
    putU32(&blob, part.kind);
    putU32(&blob, static_cast<uint32_t>(part.comment.size()));
    blob.append(part.comment);
    putU64(&blob, part.dataSize);
    putU32(&blob, part.blobCount);
  }
  putU64(&blob, static_cast<uint64_t>(payload.size()));
  blob.append(payload);

  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  if (!file) {
    return Status::InvalidState()
           << "saveReadingIndex: cannot open " << path;
  }
  file.write(blob.data(), static_cast<std::streamsize>(blob.size()));
  if (!file) {
    return Status::InvalidState()
           << "saveReadingIndex: write failed for " << path;
  }
  file.close();
  if (!file) {
    return Status::InvalidState()
           << "saveReadingIndex: close failed for " << path;
  }
  return Status::Ok();
}

Status loadReadingIndex(const std::string& path,
                        const ReadingIndexIdentity& expected,
                        ReadingIndex* out) {
  if (out == nullptr) {
    return Status::InvalidParameter()
           << "loadReadingIndex: null out pointer";
  }

  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return Status::InvalidState()
           << "loadReadingIndex: cannot open " << path;
  }
  std::string bytes((std::istreambuf_iterator<char>(file)),
                    std::istreambuf_iterator<char>());
  if (file.bad()) {
    return Status::InvalidState()
           << "loadReadingIndex: read failed for " << path;
  }

  BlobReader reader{std::string_view(bytes)};

  char magic[6];
  if (!reader.readBytes(magic, 6)) {
    return Status::InvalidState()
           << "loadReadingIndex: file too short for magic";
  }
  if (std::memcmp(magic, "JPPIME", 6) != 0) {
    return Status::InvalidState()
           << "loadReadingIndex: bad magic in " << path;
  }

  const uint32_t formatVersion = reader.u32();
  if (!reader.ok) {
    return Status::InvalidState()
           << "loadReadingIndex: truncated format version";
  }
  if (formatVersion != 2) {
    return Status::InvalidState()
           << "loadReadingIndex: unknown format version " << formatVersion;
  }

  ReadingIndexIdentity parsed;
  parsed.normalizationVersion = reader.u32();
  parsed.filterVersion = reader.u32();
  parsed.modelFileSize = reader.u64();
  parsed.modelMtimeSec = reader.i64();
  const uint32_t versionLen = reader.u32();
  if (!reader.ok) {
    return Status::InvalidState()
           << "loadReadingIndex: truncated identity header";
  }
  parsed.jumanppVersion.resize(versionLen);
  if (!reader.readBytes(parsed.jumanppVersion.data(), versionLen)) {
    return Status::InvalidState()
           << "loadReadingIndex: truncated version string";
  }

  const uint64_t partCount = reader.u64();
  if (!reader.ok) {
    return Status::InvalidState()
           << "loadReadingIndex: truncated part count";
  }
  if (partCount > static_cast<uint64_t>(reader.remaining()) / 20) {
    return Status::InvalidState()
           << "loadReadingIndex: part count exceeds file";
  }
  parsed.parts.reserve(static_cast<size_t>(partCount));
  for (uint64_t i = 0; i < partCount; ++i) {
    ReadingIndexIdentityPart part;
    part.kind = reader.u32();
    const uint32_t commentLen = reader.u32();
    if (!reader.ok) {
      return Status::InvalidState()
             << "loadReadingIndex: truncated part header";
    }
    part.comment.resize(commentLen);
    if (!reader.readBytes(part.comment.data(), commentLen)) {
      return Status::InvalidState()
             << "loadReadingIndex: truncated part comment";
    }
    part.dataSize = reader.u64();
    part.blobCount = reader.u32();
    if (!reader.ok) {
      return Status::InvalidState()
             << "loadReadingIndex: truncated part fields";
    }
    parsed.parts.push_back(std::move(part));
  }

  if (parsed != expected) {
    return Status::InvalidState()
           << "loadReadingIndex: identity mismatch for " << path;
  }

  const uint64_t payloadLen = reader.u64();
  if (!reader.ok) {
    return Status::InvalidState()
           << "loadReadingIndex: truncated payload length";
  }
  if (payloadLen > reader.remaining()) {
    return Status::InvalidState()
           << "loadReadingIndex: truncated payload";
  }
  const std::string_view payload(bytes.data() + reader.pos,
                                 static_cast<size_t>(payloadLen));
  return out->deserializeFrom(payload);
}

Status loadOrBuildReadingIndex(const std::string& cachePath,
                               const ReadingIndexIdentity& identity,
                               const MorphemeDictionary& dic,
                               ReadingIndex* out,
                               bool saveOnBuild) {
  if (out == nullptr) {
    return Status::InvalidParameter()
           << "loadOrBuildReadingIndex: null out pointer";
  }

  if (cachePath.empty()) {
    return ReadingIndex::build(dic, out);
  }

  if (loadReadingIndex(cachePath, identity, out).isOk()) {
    return Status::Ok();
  }

  JPP_RETURN_IF_ERROR(ReadingIndex::build(dic, out));
  if (saveOnBuild) {
    // Best-effort: the in-memory index is valid even if the cache save fails.
    (void)saveReadingIndex(cachePath, identity, *out);
  }
  return Status::Ok();
}

}  // namespace eternitype
