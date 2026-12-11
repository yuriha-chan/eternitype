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

// Unit 21 (Phase 6): closed-set form-legality table (IMPLPLAN-21 §2.1).
// Pure lookup over the committed generated table; no jpp dependency.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace eternitype {

// Verdict class of one conjugation-table record.
enum class FormVerdict : std::uint8_t {
  kLegit = 0,
  kDiscouraged = 1,
  kSuppressed = 2,
  kIllegit = 3,
};

// Positive S_local magnitudes. The decoder subtracts them; local_score is
// negative, exactly like the unknown/stem penalties.
inline constexpr float kDiscouragedPenalty = 2.0f;
inline constexpr float kSuppressedPenalty = 4.0f;
inline constexpr float kIllegitPenalty = 10.0f;

// Sentinels used by the generated table.
inline constexpr std::uint32_t kNoHostRow = 0xFFFFFFFFu;
inline constexpr std::uint32_t kAnyConjType = 0xFFFFFFFFu;

// The (pos, conjType, conjForm) triple of a morpheme, copied from Morpheme.
struct MorphemeCell {
  std::uint32_t pos = 0;
  std::uint32_t conjType = 0;
  std::uint32_t conjForm = 0;
};

// One licence: the following surface that overrides the row verdict.
struct LicenceView {
  std::string_view surface;
  FormVerdict verdict = FormVerdict::kLegit;
};

// One generated table row for a dictionary record. Unknown record ids are not
// stored; FormLegality::record() returns the default kLegit row for them.
struct FormRecordView {
  std::uint32_t id = 0;
  FormVerdict verdict = FormVerdict::kLegit;
  const LicenceView* licences = nullptr;
  std::uint32_t licenceCount = 0;
  std::uint32_t hostRow = kNoHostRow;
};

// One expanded host class. conjType == kAnyConjType is a wildcard.
// acceptsSplitTe is true only for the `テ形 of any verb` host class: when the
// previous surface is exactly `て`, that class also matches even if the
// previous cell is the split て particle.
struct HostClassView {
  std::uint32_t pos = 0;
  std::uint32_t conjType = kAnyConjType;
  std::uint32_t conjForm = 0;
  bool acceptsSplitTe = false;
};

// One lexeme-level host restriction row.
struct HostRowView {
  FormVerdict verdict = FormVerdict::kIllegit;
  const HostClassView* classes = nullptr;
  std::uint32_t classCount = 0;
};

// One generated record-id -> host-row-index attachment. Sorted by recordId.
struct HostAttachmentView {
  std::uint32_t recordId = 0;
  std::uint32_t hostRow = kNoHostRow;
};

// Read-only view of the committed generated table.
struct FormTableView {
  const FormRecordView* records = nullptr;
  std::size_t recordCount = 0;
  const HostRowView* hostRows = nullptr;
  std::size_t hostRowCount = 0;
  const HostAttachmentView* hostAttachments = nullptr;
  std::size_t hostAttachmentCount = 0;
};

// The table emitted by src/dictionary/form_table_data.cpp.
FormTableView generatedFormTable();

// Positive S_local magnitude for one verdict class.
float classPenalty(FormVerdict verdict);

// Pure lookup over a FormTableView. The default constructor binds the
// committed generated table; the explicit constructor is for tests. The table
// and every array it points to must outlive the object. Out-of-range lookups
// are defensive and never read past the arrays.
class FormLegality {
 public:
  FormLegality();
  explicit FormLegality(const FormTableView& table);

  // Row for recordId. Unknown ids return
  // {0, kLegit, nullptr, 0, kNoHostRow}. For a known record, hostRow is
  // overlaid from the generated record-id -> host-row attachment map; it is
  // not stored in the record row itself.
  FormRecordView record(std::uint32_t recordId) const;

  // Host-row view for hostRow. Out-of-range hostRow returns
  // {kIllegit, nullptr, 0}; callers should use hostMatches() for the
  // out-of-range question.
  HostRowView hostRow(std::uint32_t hostRow) const;

  // True when previous matches at least one class of hostRow. kAnyConjType
  // matches any conjType. Out-of-range hostRow returns false.
  // When previousSurface is exactly UTF-8 "て", a class with
  // acceptsSplitTe == true (only `テ形 of any verb`) also matches even if the
  // previous cell is the split て particle. The decoder may split the fused
  // て-form into a て particle, and the host check must not penalise the
  // split. An empty previousSurface disables this fallback.
  bool hostMatches(std::uint32_t hostRow, const MorphemeCell& previous,
                   std::string_view previousSurface = {}) const;

 private:
  FormTableView table_;
};

}  // namespace eternitype
