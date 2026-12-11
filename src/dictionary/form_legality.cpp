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

// Unit 21 (Phase 6): FormLegality lookup (IMPLPLAN-21 §4.1).
#include "eternitype/form_legality.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace eternitype {

float classPenalty(FormVerdict verdict) {
  switch (verdict) {
    case FormVerdict::kLegit:
      return 0.0f;
    case FormVerdict::kDiscouraged:
      return kDiscouragedPenalty;
    case FormVerdict::kSuppressed:
      return kSuppressedPenalty;
    case FormVerdict::kIllegit:
      return kIllegitPenalty;
  }
  return kIllegitPenalty;
}

FormLegality::FormLegality() : table_(generatedFormTable()) {}

FormLegality::FormLegality(const FormTableView& table) : table_(table) {}

FormRecordView FormLegality::record(std::uint32_t recordId) const {
  FormRecordView result;
  std::size_t lo = 0;
  std::size_t hi = table_.recordCount;
  while (lo < hi) {
    const std::size_t mid = lo + (hi - lo) / 2;
    if (table_.records[mid].id < recordId) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  if (lo >= table_.recordCount || table_.records[lo].id != recordId) {
    return result;
  }
  result = table_.records[lo];

  std::size_t attachmentLo = 0;
  std::size_t attachmentHi = table_.hostAttachmentCount;
  while (attachmentLo < attachmentHi) {
    const std::size_t mid = attachmentLo + (attachmentHi - attachmentLo) / 2;
    if (table_.hostAttachments[mid].recordId < recordId) {
      attachmentLo = mid + 1;
    } else {
      attachmentHi = mid;
    }
  }
  if (attachmentLo < table_.hostAttachmentCount &&
      table_.hostAttachments[attachmentLo].recordId == recordId) {
    result.hostRow = table_.hostAttachments[attachmentLo].hostRow;
  }
  return result;
}

HostRowView FormLegality::hostRow(std::uint32_t hostRowIndex) const {
  if (hostRowIndex >= table_.hostRowCount) {
    return HostRowView{};
  }
  return table_.hostRows[hostRowIndex];
}

bool FormLegality::hostMatches(std::uint32_t hostRowIndex,
                               const MorphemeCell& previous,
                               std::string_view previousSurface) const {
  const HostRowView row = hostRow(hostRowIndex);
  if (row.classes == nullptr || row.classCount == 0) {
    return false;
  }
  if (previousSurface == "て") {
    for (std::uint32_t i = 0; i < row.classCount; ++i) {
      if (row.classes[i].acceptsSplitTe) {
        return true;
      }
    }
  }
  for (std::uint32_t i = 0; i < row.classCount; ++i) {
    const HostClassView& hostClass = row.classes[i];
    if (hostClass.pos != previous.pos) {
      continue;
    }
    if (hostClass.conjType != kAnyConjType &&
        hostClass.conjType != previous.conjType) {
      continue;
    }
    if (hostClass.conjForm != previous.conjForm) {
      continue;
    }
    return true;
  }
  return false;
}

}  // namespace eternitype
