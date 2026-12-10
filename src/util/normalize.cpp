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

#include "jumanpp_ime/normalize.h"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "utf8proc.h"

namespace jumanpp {
namespace ime {
namespace {

constexpr char32_t kHalfwidthToFullwidth[] = {
    0x3002, 0x300C, 0x300D, 0x3001, 0x30FB, 0x30F2, 0x30A1, 0x30A3, 0x30A5,
    0x30A7, 0x30A9, 0x30E3, 0x30E5, 0x30E7, 0x30C3, 0x30FC, 0x30A2, 0x30A4,
    0x30A6, 0x30A8, 0x30AA, 0x30AB, 0x30AD, 0x30AF, 0x30B1, 0x30B3, 0x30B5,
    0x30B7, 0x30B9, 0x30BB, 0x30BD, 0x30BF, 0x30C1, 0x30C4, 0x30C6, 0x30C8,
    0x30CA, 0x30CB, 0x30CC, 0x30CD, 0x30CE, 0x30CF, 0x30D2, 0x30D5, 0x30D8,
    0x30DB, 0x30DE, 0x30DF, 0x30E0, 0x30E1, 0x30E2, 0x30E4, 0x30E6, 0x30E8,
    0x30E9, 0x30EA, 0x30EB, 0x30EC, 0x30ED, 0x30EF, 0x30F3, 0x3099, 0x309A,
};
static_assert(sizeof(kHalfwidthToFullwidth) / sizeof(kHalfwidthToFullwidth[0]) ==
                  63,
              "half-width table must cover 0xFF61..0xFF9F");

// Total UTF-8 decode: every invalid byte becomes the codepoint with that value
// so that toUtf8() round-trips the original bytes.
std::u32string decodeUtf8(std::string_view utf8) {
  std::u32string out;
  out.reserve(utf8.size());
  std::size_t i = 0;
  const std::size_t size = utf8.size();
  while (i < size) {
    const unsigned char lead = static_cast<unsigned char>(utf8[i]);
    if (lead < 0x80) {
      out.push_back(lead);
      ++i;
      continue;
    }

    std::size_t length = 0;
    char32_t cp = 0;
    char32_t min = 0;
    if ((lead & 0xE0) == 0xC0) {
      length = 2;
      cp = lead & 0x1F;
      min = 0x80;
    } else if ((lead & 0xF0) == 0xE0) {
      length = 3;
      cp = lead & 0x0F;
      min = 0x800;
    } else if ((lead & 0xF8) == 0xF0) {
      length = 4;
      cp = lead & 0x07;
      min = 0x10000;
    } else {
      out.push_back(lead);
      ++i;
      continue;
    }

    bool valid = i + length <= size;
    if (valid) {
      for (std::size_t k = 1; k < length; ++k) {
        const unsigned char cont = static_cast<unsigned char>(utf8[i + k]);
        if ((cont & 0xC0) != 0x80) {
          valid = false;
          break;
        }
        cp = (cp << 6) | (cont & 0x3F);
      }
    }

    if (valid && cp >= min && cp <= 0x10FFFF &&
        !(cp >= 0xD800 && cp <= 0xDFFF)) {
      out.push_back(cp);
      i += length;
    } else {
      out.push_back(lead);
      ++i;
    }
  }
  return out;
}

void applyHalfwidthMap(std::u32string& cps) {
  for (char32_t& cp : cps) {
    if (cp >= 0xFF61 && cp <= 0xFF9F) {
      cp = kHalfwidthToFullwidth[cp - 0xFF61];
    }
  }
}

void applyNfc(std::u32string& cps) {
  if (cps.empty()) {
    return;
  }
  std::vector<utf8proc_int32_t> buffer(cps.begin(), cps.end());
  const utf8proc_ssize_t length =
      static_cast<utf8proc_ssize_t>(buffer.size());
  const utf8proc_ssize_t result = utf8proc_normalize_utf32(
      buffer.data(), length,
      static_cast<utf8proc_option_t>(UTF8PROC_STABLE | UTF8PROC_COMPOSE));
  if (result >= 0) {
    cps.assign(buffer.begin(), buffer.begin() + result);
  }
}

void applyKanaFold(std::u32string& cps) {
  for (char32_t& cp : cps) {
    if (cp >= 0x30A1 && cp <= 0x30F6) {
      cp -= 0x60;
    }
  }
}

}  // namespace

std::u32string normalize(std::string_view utf8) {
  std::u32string cps = decodeUtf8(utf8);
  applyHalfwidthMap(cps);
  applyNfc(cps);
  applyKanaFold(cps);
  return cps;
}

std::string toUtf8(std::u32string_view cps) {
  std::string out;
  out.reserve(cps.size() * 3);
  for (char32_t cp : cps) {
    const std::uint32_t value = static_cast<std::uint32_t>(cp);
    if (value < 0x80) {
      out.push_back(static_cast<char>(value));
    } else if (value < 0x800) {
      out.push_back(static_cast<char>(0xC0 | (value >> 6)));
      out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
    } else if (value < 0x10000) {
      out.push_back(static_cast<char>(0xE0 | (value >> 12)));
      out.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
    } else {
      out.push_back(static_cast<char>(0xF0 | (value >> 18)));
      out.push_back(static_cast<char>(0x80 | ((value >> 12) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
    }
  }
  return out;
}

}  // namespace ime
}  // namespace jumanpp
