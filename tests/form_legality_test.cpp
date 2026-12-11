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

// Unit 21 (Phase 6): FormLegality synthetic-table tests (IMPLPLAN-21 §6.1).
#include "catch.hpp"

#include "eternitype/form_legality.h"

#include <cstddef>
#include <cstdint>

namespace {

using eternitype::FormLegality;
using eternitype::FormRecordView;
using eternitype::FormTableView;
using eternitype::FormVerdict;
using eternitype::HostAttachmentView;
using eternitype::HostClassView;
using eternitype::HostRowView;
using eternitype::LicenceView;
using eternitype::MorphemeCell;
using eternitype::classPenalty;
using eternitype::generatedFormTable;
using eternitype::kAnyConjType;
using eternitype::kDiscouragedPenalty;
using eternitype::kIllegitPenalty;
using eternitype::kNoHostRow;
using eternitype::kSuppressedPenalty;

// Synthetic rows from IMPLPLAN-21 §6.1. Host row 3 is the wildcard/form-3
// fixture needed by FL-5.
constexpr LicenceView kSyntheticLicences[] = {
    {"x", FormVerdict::kLegit},
    {"z", FormVerdict::kSuppressed},
};

constexpr HostClassView kSyntheticHostClasses[] = {
    {2, 1, 3, false},
    {2, kAnyConjType, 14, true},
    {2, kAnyConjType, 14, false},
    {2, kAnyConjType, 3, false},
};

constexpr HostRowView kSyntheticHostRows[] = {
    {FormVerdict::kIllegit, &kSyntheticHostClasses[0], 1},
    {FormVerdict::kIllegit, &kSyntheticHostClasses[1], 1},
    {FormVerdict::kIllegit, &kSyntheticHostClasses[2], 1},
    {FormVerdict::kIllegit, &kSyntheticHostClasses[3], 1},
};

constexpr HostAttachmentView kSyntheticAttachments[] = {
    {103, 0},
    {110, 1},
};

constexpr FormRecordView kSyntheticRecords[] = {
    {101, FormVerdict::kSuppressed, nullptr, 0},
    {102, FormVerdict::kIllegit, &kSyntheticLicences[0], 1},
    {103, FormVerdict::kLegit, nullptr, 0},
    {104, FormVerdict::kLegit, nullptr, 0},
    {105, FormVerdict::kIllegit, &kSyntheticLicences[1], 1},
    {106, FormVerdict::kDiscouraged, nullptr, 0},
    {107, FormVerdict::kLegit, nullptr, 0},
    {108, FormVerdict::kLegit, nullptr, 0},
    {109, FormVerdict::kLegit, nullptr, 0},
    {110, FormVerdict::kLegit, nullptr, 0},
};

constexpr std::uint32_t kIruRecordIds[] = {
    58,    59,    60,    61,     95,     14595,  17309, 17310, 25242,
    26771, 29578, 47654, 49029,  49277,  49762,  56171, 58032, 58865,
};

FormTableView syntheticTable() {
  return FormTableView{
      kSyntheticRecords,
      sizeof(kSyntheticRecords) / sizeof(kSyntheticRecords[0]),
      kSyntheticHostRows,
      sizeof(kSyntheticHostRows) / sizeof(kSyntheticHostRows[0]),
      kSyntheticAttachments,
      sizeof(kSyntheticAttachments) / sizeof(kSyntheticAttachments[0])};
}

FormLegality syntheticFormLegality() { return FormLegality(syntheticTable()); }

}  // namespace

TEST_CASE("Unit21 FL-1: unknown record id returns the default legit row",
          "[form_legality]") {
  const FormLegality form = syntheticFormLegality();

  const FormRecordView record = form.record(999);
  CHECK(record.verdict == FormVerdict::kLegit);
  CHECK(record.licenceCount == 0);
  CHECK(record.hostRow == kNoHostRow);
}

TEST_CASE("Unit21 FL-2: verdict mapping and class penalty magnitudes",
          "[form_legality]") {
  const FormLegality form = syntheticFormLegality();

  CHECK(form.record(101).verdict == FormVerdict::kSuppressed);
  CHECK(form.record(106).verdict == FormVerdict::kDiscouraged);
  CHECK(form.record(105).verdict == FormVerdict::kIllegit);
  CHECK(form.record(102).verdict == FormVerdict::kIllegit);

  CHECK(classPenalty(FormVerdict::kSuppressed) == kSuppressedPenalty);
  CHECK(classPenalty(FormVerdict::kDiscouraged) == kDiscouragedPenalty);
  CHECK(classPenalty(FormVerdict::kIllegit) == kIllegitPenalty);
  CHECK(classPenalty(FormVerdict::kLegit) == 0.0f);
}

TEST_CASE("Unit21 FL-3: licence exposure", "[form_legality]") {
  const FormLegality form = syntheticFormLegality();

  const FormRecordView xRow = form.record(102);
  CHECK(xRow.licenceCount == 1);
  REQUIRE(xRow.licences != nullptr);
  CHECK(xRow.licences[0].surface == "x");
  CHECK(xRow.licences[0].verdict == FormVerdict::kLegit);

  const FormRecordView zRow = form.record(105);
  CHECK(zRow.licenceCount == 1);
  REQUIRE(zRow.licences != nullptr);
  CHECK(zRow.licences[0].surface == "z");
  CHECK(zRow.licences[0].verdict == FormVerdict::kSuppressed);

  CHECK(form.record(101).licenceCount == 0);
}

TEST_CASE("Unit21 FL-4: host exact-cell match", "[form_legality]") {
  const FormLegality form = syntheticFormLegality();

  CHECK(form.hostMatches(0, MorphemeCell{2, 1, 3}));
  CHECK_FALSE(form.hostMatches(0, MorphemeCell{2, 1, 4}));
  CHECK_FALSE(form.hostMatches(0, MorphemeCell{3, 1, 3}));
}

TEST_CASE("Unit21 FL-5: host wildcard conjType", "[form_legality]") {
  const FormLegality form = syntheticFormLegality();

  CHECK(form.hostMatches(3, MorphemeCell{2, 1, 3}));
  CHECK(form.hostMatches(3, MorphemeCell{2, 10, 3}));
  CHECK(form.hostMatches(3, MorphemeCell{2, 16, 3}));
  CHECK_FALSE(form.hostMatches(3, MorphemeCell{2, 1, 4}));
  CHECK_FALSE(form.hostMatches(3, MorphemeCell{3, 1, 3}));
}

TEST_CASE("Unit21 FL-6: out-of-range host row is defensive", "[form_legality]") {
  const FormLegality form = syntheticFormLegality();

  CHECK_FALSE(form.hostMatches(99, MorphemeCell{2, 1, 3}));
  const HostRowView row = form.hostRow(99);
  CHECK(row.classes == nullptr);
  CHECK(row.classCount == 0);
}

TEST_CASE("Unit21 FL-7: generated table spot checks", "[form_legality]") {
  const FormLegality form;

  const FormRecordView naiStem = form.record(8995);
  CHECK(naiStem.verdict == FormVerdict::kIllegit);
  CHECK(naiStem.licenceCount == 5);

  const FormRecordView nau = form.record(16296);
  bool foundTeSuppressed = false;
  for (std::uint32_t i = 0; i < nau.licenceCount; ++i) {
    if (nau.licences[i].surface == "て" &&
        nau.licences[i].verdict == FormVerdict::kSuppressed) {
      foundTeSuppressed = true;
    }
  }
  CHECK(foundTeSuppressed);

  const std::uint32_t iruHostRow = form.record(58).hostRow;
  CHECK(iruHostRow != kNoHostRow);
  for (std::uint32_t id : kIruRecordIds) {
    CHECK(form.record(id).hostRow == iruHostRow);
  }
}

TEST_CASE("Unit21 FL-8: generated record and attachment counts",
          "[form_legality]") {
  const FormTableView table = generatedFormTable();

  CHECK(table.recordCount == 2488);
  CHECK(table.hostAttachmentCount == 632);
  CHECK(table.hostRowCount == 29);

  for (std::size_t i = 1; i < table.recordCount; ++i) {
    CHECK(table.records[i - 1].id < table.records[i].id);
  }
  for (std::size_t i = 1; i < table.hostAttachmentCount; ++i) {
    CHECK(table.hostAttachments[i - 1].recordId <
          table.hostAttachments[i].recordId);
  }
}

TEST_CASE("Unit21 FL-9: split て-form host fallback", "[form_legality]") {
  const FormLegality form = syntheticFormLegality();

  CHECK(form.hostMatches(1, MorphemeCell{9, 0, 0}, "て"));
  CHECK(form.hostMatches(1, MorphemeCell{2, 1, 14}));
  CHECK(form.hostMatches(1, MorphemeCell{2, 1, 14}, "たべ"));
  CHECK_FALSE(form.hostMatches(1, MorphemeCell{9, 0, 0}, "で"));
  CHECK_FALSE(form.hostMatches(2, MorphemeCell{9, 0, 0}, "て"));
}
