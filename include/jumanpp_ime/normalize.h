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

namespace jumanpp {
namespace ime {

// Normalization spec version. Part of ReadingIndex cache identity (design §6.2).
// Bump when the pipeline above changes observable behavior.
constexpr uint32_t kNormalizationVersion = 1;

// Normalize a UTF-8 string per design §7. Returns normalized codepoints;
// input positions in all downstream components (§8 constraints, §10 decoder)
// are indices into this array.
// Total function: never fails; unknown bytes pass through as-is.
std::u32string normalize(std::string_view utf8);

// UTF-8 re-encoding helper (for trie keys / debug output).
std::string toUtf8(std::u32string_view cps);

}  // namespace ime
}  // namespace jumanpp
