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
