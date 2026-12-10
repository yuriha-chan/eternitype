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

// Internal little-endian byte codec shared by the ReadingIndex blob codec
// (IMPLPLAN-4 §4.1) and the cache file framing (IMPLPLAN-4 §4.2).
// Sibling internal header of the src/dictionary/*.cpp translation units —
// NOT part of the public API (nothing under include/). All integers are
// encoded explicitly little-endian, field-by-field; no struct dumps
// (TrieNode has padding bytes).
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace jumanpp {
namespace ime {
namespace detail {

inline void putU8(std::string* out, uint8_t value) {
  out->push_back(static_cast<char>(value));
}

inline void putU32(std::string* out, uint32_t value) {
  for (int shift = 0; shift < 32; shift += 8) {
    out->push_back(static_cast<char>((value >> shift) & 0xFFu));
  }
}

inline void putU64(std::string* out, uint64_t value) {
  for (int shift = 0; shift < 64; shift += 8) {
    out->push_back(static_cast<char>((value >> shift) & 0xFFu));
  }
}

inline void putI64(std::string* out, int64_t value) {
  putU64(out, static_cast<uint64_t>(value));
}

// Cursor over a read-only byte blob. Every read is bounds-checked; a failed
// read flips `ok` and later reads return 0/false without advancing.
struct BlobReader {
  std::string_view data;
  size_t pos = 0;
  bool ok = true;

  size_t remaining() const { return ok ? data.size() - pos : 0; }

  bool ensure(size_t n) {
    if (!ok) {
      return false;
    }
    if (n > data.size() - pos) {
      ok = false;
      return false;
    }
    return true;
  }

  bool readBytes(char* dst, size_t n) {
    if (!ensure(n)) {
      return false;
    }
    if (n > 0) {
      std::memcpy(dst, data.data() + pos, n);
    }
    pos += n;
    return true;
  }

  uint8_t u8() {
    if (!ensure(1)) {
      return 0;
    }
    return static_cast<uint8_t>(data[pos++]);
  }

  uint32_t u32() {
    if (!ensure(4)) {
      return 0;
    }
    const auto* p = reinterpret_cast<const uint8_t*>(data.data() + pos);
    pos += 4;
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
  }

  uint64_t u64() {
    if (!ensure(8)) {
      return 0;
    }
    const auto* p = reinterpret_cast<const uint8_t*>(data.data() + pos);
    pos += 8;
    uint64_t value = 0;
    for (int i = 0; i < 8; ++i) {
      value |= static_cast<uint64_t>(p[i]) << (8 * i);
    }
    return value;
  }

  int64_t i64() { return static_cast<int64_t>(u64()); }
};

}  // namespace detail
}  // namespace ime
}  // namespace jumanpp
