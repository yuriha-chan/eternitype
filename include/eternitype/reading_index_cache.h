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
#include <vector>

#include "core/env.h"
#include "util/status.hpp"

namespace eternitype {

class MorphemeDictionary;
class ReadingIndex;

// §6.2 cache identity: the source model's identifier, the dictionary's
// hash, and the normalization spec version. SYNTHESIZED because the model
// file carries no checksums (REPORT-A): file size + mtime + JPP version +
// all model part comments/sizes. Equality is field-wise and always
// same-binary, so numeric enum values never matter.
struct ReadingIndexIdentityPart {
  uint32_t kind = 0;       // ModelPartKind as a plain number (diagnostic)
  std::string comment;    // e.g. Dictionary part: "20210915-2a1662a"
  uint64_t dataSize = 0;  // sum of the part's blob sizes
  uint32_t blobCount = 0;
};

struct ReadingIndexIdentity {
  uint32_t normalizationVersion = 0;  // kNormalizationVersion (normalize.h)
  uint64_t modelFileSize = 0;         // stat() of the model file
  int64_t modelMtimeSec = 0;         // stat() of the model file
  std::string jumanppVersion;        // JPP_VERSION_STRING via fillVersion
  std::vector<ReadingIndexIdentityPart> parts;  // ALL parts, model order
  // Stage C: kBadReadingFilterVersion — set by computeReadingIndexIdentity,
  // compared in operator==, written into the framed identity (framing
  // formatVersion 2). A mismatch rejects the cache and rebuilds.
  uint32_t filterVersion = 0;
};

bool operator==(const ReadingIndexIdentity& lhs,
                const ReadingIndexIdentity& rhs);
bool operator!=(const ReadingIndexIdentity& lhs,
                const ReadingIndexIdentity& rhs);

// `env` must have loadModel()'d successfully; `modelPath` is stat'ed for
// size+mtime. Null `out` -> InvalidParameter; stat failure -> non-Ok.
jumanpp::Status computeReadingIndexIdentity(const jumanpp::core::JumanppEnv& env,
                                   const std::string& modelPath,
                                   ReadingIndexIdentity* out);

// Writes magic "JPPIME" + formatVersion + identity + payload
// (IMPLPLAN-4 §4.2). IO errors -> non-Ok.
jumanpp::Status saveReadingIndex(const std::string& path,
                        const ReadingIndexIdentity& identity,
                        const ReadingIndex& index);

// Non-Ok on: missing/unreadable file, bad magic/formatVersion, corrupt or
// truncated payload, or IDENTITY MISMATCH. Null `out` -> InvalidParameter.
jumanpp::Status loadReadingIndex(const std::string& path,
                        const ReadingIndexIdentity& expected,
                        ReadingIndex* out);

// §6.2 policy: try the cache; on ANY load failure (missing, corrupt,
// identity mismatch) rebuild from `dic`. `saveOnBuild` (default true)
// overwrites the cache with the rebuilt index; a save failure does NOT
// fail this call. An empty `cachePath` never touches disk.
jumanpp::Status loadOrBuildReadingIndex(const std::string& cachePath,
                               const ReadingIndexIdentity& identity,
                               const MorphemeDictionary& dic,
                               ReadingIndex* out,
                               bool saveOnBuild = true);

}  // namespace eternitype
