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

// Unit 9 (Phase 3): beam decoder tests (§10, §13 types, §17.3 fakes).
// IMPLPLAN-9 §6 is the binding case matrix (C1–C14). ALL-FAKE: no model
// loading, no JumanppEnv, no ReadingIndex — every expectation is arithmetic
// from the IMPLPLAN-9 §5 fake universes, evaluated in the §2.3 op order.
#include <catch.hpp>

#include "eternitype/constraint.h"
#include "eternitype/decoder.h"
#include "eternitype/rnn_scorer.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "exhaustive_decoder.hpp"

namespace {

using eternitype::BatchRequest;
using eternitype::BeamDecoder;
using eternitype::Candidate;
using eternitype::Constraint;
using eternitype::ConstraintState;
using eternitype::ConversionOptions;
using eternitype::DecoderScorer;
using eternitype::FormLegality;
using eternitype::FormRecordView;
using eternitype::FormTableView;
using eternitype::FormVerdict;
using eternitype::HostAttachmentView;
using eternitype::HostClassView;
using eternitype::HostRowView;
using eternitype::LicenceView;
using eternitype::MorphemeCell;
using eternitype::MorphemeCellLookup;
using eternitype::MorphemeId;
using eternitype::RnnState;
using eternitype::RnnStepResult;
using eternitype::SurfaceLookup;
using eternitype::Transition;
using eternitype::kAnyConjType;
using eternitype::kDiscouragedPenalty;
using eternitype::kIllegitPenalty;
using eternitype::kNoHostRow;
using eternitype::kSuppressedPenalty;

struct FakeScorer final : DecoderScorer {
  std::map<std::pair<int32_t, MorphemeId>, float> pairScore;
  std::map<MorphemeId, float> stepScore;
  std::map<int32_t, float> finishScore;
  float localScore = 0.0f;

  RnnState initialState() const override { return RnnState{}; }

  RnnStepResult step(const RnnState& from, MorphemeId morpheme) const override {
    RnnStepResult result;
    const auto pair = pairScore.find({from.lastId, morpheme});
    if (pair != pairScore.end()) {
      result.score = pair->second;
    } else {
      const auto single = stepScore.find(morpheme);
      if (single != stepScore.end()) {
        result.score = single->second;
      }
    }
    result.state.hidden = from.hidden;
    result.state.lastId = static_cast<int32_t>(morpheme);
    result.local_score = localScore;
    return result;
  }

  float finish(const RnnState& from) const override {
    const auto it = finishScore.find(from.lastId);
    return it == finishScore.end() ? 0.0f : it->second;
  }
};

// Unit 12 (§9 batching): the FakeScorer family member with an explicit
// stepBatch override. It serves the same pair tables through either entry
// point and records which path the decoder took.
struct BatchFakeScorer final : DecoderScorer {
  std::map<std::pair<int32_t, MorphemeId>, float> pairScore;
  std::map<MorphemeId, float> stepScore;
  std::map<int32_t, float> finishScore;
  float localScore = 0.0f;
  mutable size_t batchCalls = 0;
  mutable size_t stepCalls = 0;

  RnnState initialState() const override { return RnnState{}; }

  RnnStepResult scored(const RnnState& from, MorphemeId morpheme) const {
    RnnStepResult result;
    const auto pair = pairScore.find({from.lastId, morpheme});
    if (pair != pairScore.end()) {
      result.score = pair->second;
    } else {
      const auto single = stepScore.find(morpheme);
      if (single != stepScore.end()) {
        result.score = single->second;
      }
    }
    result.state.hidden = from.hidden;
    result.state.lastId = static_cast<int32_t>(morpheme);
    result.local_score = localScore;
    return result;
  }

  RnnStepResult step(const RnnState& from, MorphemeId morpheme) const override {
    ++stepCalls;
    return scored(from, morpheme);
  }

  std::vector<RnnStepResult> stepBatch(
      const std::vector<const RnnState*>& states,
      const std::vector<BatchRequest>& requests) const override {
    ++batchCalls;
    std::vector<RnnStepResult> out;
    out.reserve(requests.size());
    for (const BatchRequest& request : requests) {
      const RnnState* from = states[request.stateIdx];
      out.push_back(from == nullptr ? RnnStepResult{}
                                    : scored(*from, request.morpheme));
    }
    return out;
  }

  float finish(const RnnState& from) const override {
    const auto it = finishScore.find(from.lastId);
    return it == finishScore.end() ? 0.0f : it->second;
  }
};

struct FakeSurfaces final : SurfaceLookup {
  std::map<MorphemeId, std::string> byId;

  std::string_view surface(MorphemeId id) const override {
    const auto it = byId.find(id);
    if (it == byId.end()) {
      return std::string_view{};
    }
    return std::string_view{it->second};
  }
};

struct FakeConstraint final : Constraint {
  size_t length = 0;
  std::map<uint64_t, std::vector<Transition>> transitions;
  uint64_t acceptValue = 0;
  mutable size_t expandCalls = 0;

  ConstraintState initial() const override { return ConstraintState{0}; }

  std::vector<Transition> expand(const ConstraintState& state) const override {
    ++expandCalls;
    const auto it = transitions.find(state.value);
    if (it == transitions.end()) {
      return {};
    }
    return it->second;
  }

  bool accepting(const ConstraintState& state) const override {
    return state.value == acceptValue;
  }

  size_t inputLength() const override { return length; }
};

// Unit 21 (IMPLPLAN-21 §6.2): the cell lookup over the synthetic universe.
struct FakeCells final : MorphemeCellLookup {
  std::map<MorphemeId, MorphemeCell> byId;

  MorphemeCell cell(MorphemeId id) const override {
    const auto it = byId.find(id);
    if (it == byId.end()) {
      return MorphemeCell{};
    }
    return it->second;
  }
};

// Unit 21 (IMPLPLAN-21 §6.1/§6.2): the synthetic FormTableView reused by the
// decoder accounting cases.
constexpr LicenceView kFormLicences[] = {
    {"x", FormVerdict::kLegit},
    {"z", FormVerdict::kSuppressed},
};

constexpr HostClassView kFormHostClasses[] = {
    {2, 1, 3, false},
    {2, kAnyConjType, 14, true},
};

constexpr HostRowView kFormHostRows[] = {
    {FormVerdict::kIllegit, &kFormHostClasses[0], 1},
    {FormVerdict::kIllegit, &kFormHostClasses[1], 1},
};

constexpr HostAttachmentView kFormAttachments[] = {
    {103, 0},
    {110, 1},
};

constexpr FormRecordView kFormRecords[] = {
    {101, FormVerdict::kSuppressed, nullptr, 0},
    {102, FormVerdict::kIllegit, &kFormLicences[0], 1},
    {103, FormVerdict::kLegit, nullptr, 0},
    {104, FormVerdict::kLegit, nullptr, 0},
    {105, FormVerdict::kIllegit, &kFormLicences[1], 1},
    {106, FormVerdict::kDiscouraged, nullptr, 0},
    {107, FormVerdict::kLegit, nullptr, 0},
    {108, FormVerdict::kLegit, nullptr, 0},
    {109, FormVerdict::kLegit, nullptr, 0},
    {110, FormVerdict::kLegit, nullptr, 0},
};

FormTableView formTableView() {
  return FormTableView{
      kFormRecords, sizeof(kFormRecords) / sizeof(kFormRecords[0]),
      kFormHostRows, sizeof(kFormHostRows) / sizeof(kFormHostRows[0]),
      kFormAttachments,
      sizeof(kFormAttachments) / sizeof(kFormAttachments[0])};
}

FormLegality formLegality() { return FormLegality(formTableView()); }

ConversionOptions formOptions(float localWeight = 1.0f) {
  ConversionOptions options;
  options.rnn_weight = 0.0f;
  options.linear_weight = 0.0f;
  options.local_weight = localWeight;
  options.beam_width = 8;
  options.nbest = 1;
  return options;
}

FakeCells formCells() {
  FakeCells cells;
  cells.byId[101] = MorphemeCell{2, 1, 3};
  cells.byId[102] = MorphemeCell{14, 1, 1};
  cells.byId[103] = MorphemeCell{2, 1, 3};
  cells.byId[104] = MorphemeCell{2, 1, 4};
  cells.byId[105] = MorphemeCell{2, 1, 3};
  cells.byId[106] = MorphemeCell{2, 1, 3};
  cells.byId[107] = MorphemeCell{2, 1, 3};
  cells.byId[108] = MorphemeCell{2, 1, 4};
  cells.byId[109] = MorphemeCell{9, 0, 0};
  cells.byId[110] = MorphemeCell{2, 1, 14};
  return cells;
}

Transition edge(MorphemeId morpheme, uint64_t next, float penalty = 0.0f) {
  return Transition{morpheme, ConstraintState{next}, penalty};
}

ConversionOptions oracleOptions(size_t nbest) {
  ConversionOptions options;
  options.rnn_weight = 1.0f;
  options.nbest = nbest;
  return options;
}

}  // namespace

// Unit 20 (IMPLPLAN-20 §1): the decoder cases pin the fixed op order with
// literal arithmetic under the historical alpha = 1.0 weighting, so they set
// weights explicitly instead of relying on the production defaults (now the
// measured C-stock mixture).
ConversionOptions unitAlphaOptions() {
  ConversionOptions options;
  options.rnn_weight = 1.0f;
  options.linear_weight = 0.0f;
  return options;
}

TEST_CASE("Unit9 case 1: empty input yields exactly one empty candidate",
          "[decoder]") {
  const float finish0 = 0.75f;

  FakeScorer scorer;
  scorer.finishScore[0] = finish0;

  FakeSurfaces surfaces;

  FakeConstraint constraint;
  constraint.length = 0;
  constraint.acceptValue = 0;

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result =
      decoder.decode(constraint, unitAlphaOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].surface.empty());
  CHECK(result[0].morphemes.empty());
  CHECK(result[0].score == 0.0f);
  CHECK(result[0].rnn_score == 0.0f);
  CHECK(result[0].linear_score == 0.0f);
  CHECK(result[0].local_score == 0.0f);
}

TEST_CASE("Unit9 case 2: single chain scores and reconstructs backpointers",
          "[decoder]") {
  const MorphemeId m1 = 1;
  const MorphemeId m2 = 2;
  const MorphemeId m3 = 3;

  FakeScorer scorer;
  scorer.stepScore[m1] = 1.5f;
  scorer.stepScore[m2] = -0.25f;
  scorer.stepScore[m3] = 2.0f;
  scorer.finishScore[static_cast<int32_t>(m3)] = -0.5f;

  FakeSurfaces surfaces;
  surfaces.byId[m1] = "き";
  surfaces.byId[m2] = "ょう";
  surfaces.byId[m3] = "は";

  FakeConstraint constraint;
  constraint.length = 3;
  constraint.acceptValue = 3;
  constraint.transitions[0] = {edge(m1, 1)};
  constraint.transitions[1] = {edge(m2, 2)};
  constraint.transitions[2] = {edge(m3, 3)};

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result =
      decoder.decode(constraint, unitAlphaOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].morphemes == std::vector<MorphemeId>{m1, m2, m3});
  CHECK(result[0].surface == "きょうは");
  CHECK(result[0].score ==
        (((0.0f + 1.0f * 1.5f) + 1.0f * (-0.25f)) + 1.0f * 2.0f));
  CHECK(result[0].rnn_score == (1.5f + (-0.25f)) + 2.0f);
  CHECK(result[0].linear_score == 0.0f);
  CHECK(result[0].local_score == 0.0f);
}

TEST_CASE("Unit9 case 3: branch competition ranks by total score",
          "[decoder]") {
  const MorphemeId mA = 7;
  const MorphemeId mB = 8;

  FakeScorer scorer;
  scorer.stepScore[mA] = 0.5f;
  scorer.stepScore[mB] = 1.5f;
  scorer.finishScore[static_cast<int32_t>(mA)] = -0.7f;
  scorer.finishScore[static_cast<int32_t>(mB)] = -0.8f;

  FakeSurfaces surfaces;
  surfaces.byId[mA] = "あ";
  surfaces.byId[mB] = "い";

  FakeConstraint constraint;
  constraint.length = 1;
  constraint.acceptValue = 1;
  constraint.transitions[0] = {edge(mA, 1), edge(mB, 1)};

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result =
      decoder.decode(constraint, unitAlphaOptions());

  REQUIRE(result.size() == 2);
  CHECK(result[0].morphemes == std::vector<MorphemeId>{mB});
  CHECK(result[0].surface == "い");
  CHECK(result[0].score == (0.0f + 1.0f * 1.5f));
  CHECK(result[1].morphemes == std::vector<MorphemeId>{mA});
  CHECK(result[1].surface == "あ");
  CHECK(result[1].score == (0.0f + 1.0f * 0.5f));
}

TEST_CASE("Unit9 case 4: width-1 pruning exposes the beam trap", "[decoder]") {
  const MorphemeId mA = 10;
  const MorphemeId mB = 11;
  const MorphemeId mEnd = 12;

  FakeScorer scorer;
  scorer.stepScore[mA] = 5.0f;
  scorer.stepScore[mB] = 1.0f;
  scorer.pairScore[std::make_pair(static_cast<int32_t>(mA), mEnd)] = 0.2f;
  scorer.pairScore[std::make_pair(static_cast<int32_t>(mB), mEnd)] = 9.0f;
  scorer.finishScore[static_cast<int32_t>(mEnd)] = -0.6f;

  FakeSurfaces surfaces;
  surfaces.byId[mA] = "A";
  surfaces.byId[mB] = "B";
  surfaces.byId[mEnd] = "E";

  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(mA, 1), edge(mB, 1)};
  constraint.transitions[1] = {edge(mEnd, 2)};

  const BeamDecoder decoder(scorer, surfaces);

  ConversionOptions narrow;
  narrow.rnn_weight = 1.0f;
  narrow.beam_width = 1;
  narrow.nbest = 1;
  const std::vector<Candidate> narrowResult =
      decoder.decode(constraint, narrow);

  REQUIRE(narrowResult.size() == 1);
  CHECK(narrowResult[0].morphemes == std::vector<MorphemeId>{mA, mEnd});
  CHECK(narrowResult[0].surface == "AE");
  CHECK(narrowResult[0].score == ((0.0f + 1.0f * 5.0f) + 1.0f * 0.2f));

  ConversionOptions wide;
  wide.rnn_weight = 1.0f;
  wide.beam_width = 8;
  const std::vector<Candidate> wideResult = decoder.decode(constraint, wide);

  REQUIRE(wideResult.size() == 2);
  CHECK(wideResult[0].morphemes == std::vector<MorphemeId>{mB, mEnd});
  CHECK(wideResult[0].surface == "BE");
  CHECK(wideResult[0].score == ((0.0f + 1.0f * 1.0f) + 1.0f * 9.0f));
  CHECK(wideResult[1].morphemes == std::vector<MorphemeId>{mA, mEnd});
  CHECK(wideResult[1].surface == "AE");
  CHECK(wideResult[1].score == ((0.0f + 1.0f * 5.0f) + 1.0f * 0.2f));
}

TEST_CASE("Unit9 case 5: identical surfaces keep the best sequence",
          "[decoder]") {
  const MorphemeId mA = 20;
  const MorphemeId mB = 21;
  const MorphemeId mEnd = 22;

  FakeScorer scorer;
  scorer.stepScore[mA] = 2.0f;
  scorer.stepScore[mB] = 1.0f;
  scorer.stepScore[mEnd] = 0.1f;

  FakeSurfaces surfaces;
  surfaces.byId[mA] = "か";
  surfaces.byId[mB] = "か";
  surfaces.byId[mEnd] = "く";

  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(mA, 1), edge(mB, 1)};
  constraint.transitions[1] = {edge(mEnd, 2)};

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result =
      decoder.decode(constraint, unitAlphaOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].surface == "かく");
  CHECK(result[0].morphemes == std::vector<MorphemeId>{mA, mEnd});
  CHECK(result[0].score == ((0.0f + 1.0f * 2.0f) + 1.0f * 0.1f) +
                                1.0f * 0.0f);
}

TEST_CASE("Unit9 case 6: widening on a starved nbest recovers a unique surface",
          "[decoder]") {
  const MorphemeId mX1 = 30;
  const MorphemeId mX2 = 31;
  const MorphemeId mY = 32;

  FakeScorer scorer;
  scorer.stepScore[mX1] = 3.0f;
  scorer.stepScore[mX2] = 2.9f;
  scorer.stepScore[mY] = 1.0f;

  FakeSurfaces surfaces;
  surfaces.byId[mX1] = "S";
  surfaces.byId[mX2] = "S";
  surfaces.byId[mY] = "T";

  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(mX1, 2), edge(mX2, 2), edge(mY, 2)};

  const BeamDecoder decoder(scorer, surfaces);

  ConversionOptions options;
  options.rnn_weight = 1.0f;
  options.beam_width = 2;
  options.nbest = 2;
  const std::vector<Candidate> result = decoder.decode(constraint, options);

  REQUIRE(result.size() == 2);
  CHECK(result[0].surface == "S");
  CHECK(result[0].morphemes == std::vector<MorphemeId>{mX1});
  CHECK(result[0].score == (0.0f + 1.0f * 3.0f) + 1.0f * 0.0f);
  CHECK(result[1].surface == "T");
  CHECK(result[1].morphemes == std::vector<MorphemeId>{mY});
  CHECK(result[1].score == (0.0f + 1.0f * 1.0f) + 1.0f * 0.0f);
}

TEST_CASE("Unit9 case 7: equal totals fall back to the morpheme-chain tie-break",
          "[decoder]") {
  const MorphemeId mA = 7;
  const MorphemeId mB = 8;

  FakeScorer scorer;
  scorer.stepScore[mA] = 1.0f;
  scorer.stepScore[mB] = 1.0f;
  scorer.finishScore[static_cast<int32_t>(mA)] = 0.3f;
  scorer.finishScore[static_cast<int32_t>(mB)] = -0.3f;

  FakeSurfaces surfaces;
  surfaces.byId[mA] = "A";
  surfaces.byId[mB] = "B";

  FakeConstraint constraint;
  constraint.length = 1;
  constraint.acceptValue = 1;
  constraint.transitions[0] = {edge(mA, 1), edge(mB, 1)};

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result =
      decoder.decode(constraint, unitAlphaOptions());

  REQUIRE(result.size() == 2);
  CHECK(result[0].morphemes == std::vector<MorphemeId>{mA});
  CHECK(result[0].score == (0.0f + 1.0f * 1.0f));
  CHECK(result[1].morphemes == std::vector<MorphemeId>{mB});
  CHECK(result[1].score == (0.0f + 1.0f * 1.0f));
}

TEST_CASE("Unit9 case 8: rnn_weight scales every RNN contribution",
          "[decoder]") {
  const MorphemeId m1 = 1;
  const MorphemeId m2 = 2;
  const MorphemeId m3 = 3;

  FakeScorer scorer;
  scorer.stepScore[m1] = 1.5f;
  scorer.stepScore[m2] = -0.25f;
  scorer.stepScore[m3] = 2.0f;
  scorer.finishScore[static_cast<int32_t>(m3)] = -0.5f;

  FakeSurfaces surfaces;
  surfaces.byId[m1] = "き";
  surfaces.byId[m2] = "ょう";
  surfaces.byId[m3] = "は";

  FakeConstraint constraint;
  constraint.length = 3;
  constraint.acceptValue = 3;
  constraint.transitions[0] = {edge(m1, 1)};
  constraint.transitions[1] = {edge(m2, 2)};
  constraint.transitions[2] = {edge(m3, 3)};

  const BeamDecoder decoder(scorer, surfaces);

  ConversionOptions options;
  options.rnn_weight = 1.0f;
  options.rnn_weight = 3.0f;
  const std::vector<Candidate> result = decoder.decode(constraint, options);

  REQUIRE(result.size() == 1);
  CHECK(result[0].score == ((3.0f * 1.5f + 3.0f * (-0.25f)) + 3.0f * 2.0f));
  CHECK(result[0].rnn_score == (1.5f + (-0.25f)) + 2.0f);
}

TEST_CASE("Unit9 case 9: transition penalty is subtracted in op order",
          "[decoder]") {
  const MorphemeId m1 = 1;
  const MorphemeId m2 = 2;
  const MorphemeId m3 = 3;

  FakeScorer scorer;
  scorer.stepScore[m1] = 1.5f;
  scorer.stepScore[m2] = -0.25f;
  scorer.stepScore[m3] = 2.0f;
  scorer.finishScore[static_cast<int32_t>(m3)] = -0.5f;

  FakeSurfaces surfaces;
  surfaces.byId[m1] = "き";
  surfaces.byId[m2] = "ょう";
  surfaces.byId[m3] = "は";

  FakeConstraint constraint;
  constraint.length = 3;
  constraint.acceptValue = 3;
  constraint.transitions[0] = {edge(m1, 1)};
  constraint.transitions[1] = {edge(m2, 2, 2.5f)};
  constraint.transitions[2] = {edge(m3, 3)};

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result =
      decoder.decode(constraint, unitAlphaOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].score == ((((0.0f + 1.0f * 1.5f) + 1.0f * (-0.25f)) -
                              2.5f) +
                             1.0f * 2.0f));
  CHECK(result[0].rnn_score == (1.5f + (-0.25f)) + 2.0f);
}

TEST_CASE("Unit9 case 10: long chain reconstructs surface and morphemes",
          "[decoder]") {
  const MorphemeId ids[] = {21, 22, 23, 24, 25, 26};
  const char* const surfacesJa[] = {"あ", "い", "う", "え", "お", "か"};

  FakeScorer scorer;
  for (const MorphemeId id : ids) {
    scorer.stepScore[id] = 0.1f;
  }
  scorer.finishScore[static_cast<int32_t>(ids[5])] = -0.3f;

  FakeSurfaces surfaces;
  for (size_t i = 0; i < 6; ++i) {
    surfaces.byId[ids[i]] = surfacesJa[i];
  }

  FakeConstraint constraint;
  constraint.length = 6;
  constraint.acceptValue = 6;
  for (size_t i = 0; i < 6; ++i) {
    constraint.transitions[static_cast<uint64_t>(i)] = {
        edge(ids[i], static_cast<uint64_t>(i) + 1)};
  }

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result =
      decoder.decode(constraint, unitAlphaOptions());

  const float expectedRnn =
      ((((0.1f + 0.1f) + 0.1f) + 0.1f) + 0.1f) + 0.1f;
  const float expectedScore = expectedRnn;

  REQUIRE(result.size() == 1);
  CHECK(result[0].surface == "あいうえおか");
  CHECK(result[0].morphemes ==
        std::vector<MorphemeId>{ids[0], ids[1], ids[2], ids[3], ids[4],
                                ids[5]});
  CHECK(result[0].rnn_score == expectedRnn);
  CHECK(result[0].score == expectedScore);
}

TEST_CASE("Unit9 case 11: no reachable completion yields no candidates",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;

  FakeConstraint constraint;
  constraint.length = 3;
  constraint.acceptValue = 3;

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result =
      decoder.decode(constraint, unitAlphaOptions());

  CHECK(result.empty());
}

TEST_CASE("Unit9 case 12: wide beam equals the exhaustive reference",
          "[decoder]") {
  const MorphemeId a1 = 101;
  const MorphemeId a2 = 102;
  const MorphemeId a3 = 103;
  const MorphemeId b1 = 111;
  const MorphemeId b2 = 112;
  const MorphemeId c1 = 121;
  const MorphemeId c2 = 122;
  const MorphemeId d1 = 131;
  const MorphemeId d2 = 132;

  FakeScorer scorer;
  scorer.stepScore[a1] = 1.0f;
  scorer.stepScore[a2] = 0.8f;
  scorer.stepScore[a3] = 0.5f;
  scorer.stepScore[b1] = 1.2f;
  scorer.stepScore[b2] = 0.4f;
  scorer.stepScore[c1] = 0.9f;
  scorer.stepScore[c2] = 0.3f;
  scorer.stepScore[d1] = 0.7f;
  scorer.stepScore[d2] = 1.1f;

  FakeSurfaces surfaces;
  surfaces.byId[a1] = "a1";
  surfaces.byId[a2] = "a2";
  surfaces.byId[a3] = "a3";
  surfaces.byId[b1] = "b1";
  surfaces.byId[b2] = "b2";
  surfaces.byId[c1] = "c1";
  surfaces.byId[c2] = "c2";
  surfaces.byId[d1] = "終";
  surfaces.byId[d2] = "終";

  FakeConstraint constraint;
  constraint.length = 4;
  constraint.acceptValue = 4;
  constraint.transitions[0] = {edge(a1, 1), edge(a2, 1), edge(a3, 1)};
  constraint.transitions[1] = {edge(b1, 2), edge(b2, 2)};
  constraint.transitions[2] = {edge(c1, 3), edge(c2, 3)};
  constraint.transitions[3] = {edge(d1, 4), edge(d2, 4)};

  const BeamDecoder decoder(scorer, surfaces);

  ConversionOptions options;
  options.rnn_weight = 1.0f;
  options.beam_width = 512;
  options.nbest = 10;
  const std::vector<Candidate> beamResult = decoder.decode(constraint, options);
  const std::vector<Candidate> expected =
      eternitype::test::exhaustiveDecode(constraint, scorer, surfaces,
                                           options);

  INFO("beam size: " << beamResult.size() << " oracle size: "
                     << expected.size());
  REQUIRE(beamResult.size() == expected.size());
  for (size_t i = 0; i < expected.size(); ++i) {
    INFO("rank: " << i);
    CHECK(beamResult[i].surface == expected[i].surface);
    CHECK(beamResult[i].morphemes == expected[i].morphemes);
    CHECK(beamResult[i].score == expected[i].score);
    CHECK(beamResult[i].rnn_score == expected[i].rnn_score);
  }
}

TEST_CASE("Unit9 case 13: pruned results stay valid against the exhaustive map",
          "[decoder]") {
  const MorphemeId a1 = 101;
  const MorphemeId a2 = 102;
  const MorphemeId a3 = 103;
  const MorphemeId b1 = 111;
  const MorphemeId b2 = 112;
  const MorphemeId c1 = 121;
  const MorphemeId c2 = 122;
  const MorphemeId d1 = 131;
  const MorphemeId d2 = 132;

  FakeScorer scorer;
  scorer.stepScore[a1] = 1.0f;
  scorer.stepScore[a2] = 0.8f;
  scorer.stepScore[a3] = 0.5f;
  scorer.stepScore[b1] = 1.2f;
  scorer.stepScore[b2] = 0.4f;
  scorer.stepScore[c1] = 0.9f;
  scorer.stepScore[c2] = 0.3f;
  scorer.stepScore[d1] = 0.7f;
  scorer.stepScore[d2] = 1.1f;

  FakeSurfaces surfaces;
  surfaces.byId[a1] = "a1";
  surfaces.byId[a2] = "a2";
  surfaces.byId[a3] = "a3";
  surfaces.byId[b1] = "b1";
  surfaces.byId[b2] = "b2";
  surfaces.byId[c1] = "c1";
  surfaces.byId[c2] = "c2";
  surfaces.byId[d1] = "終";
  surfaces.byId[d2] = "終";

  FakeConstraint constraint;
  constraint.length = 4;
  constraint.acceptValue = 4;
  constraint.transitions[0] = {edge(a1, 1), edge(a2, 1), edge(a3, 1)};
  constraint.transitions[1] = {edge(b1, 2), edge(b2, 2)};
  constraint.transitions[2] = {edge(c1, 3), edge(c2, 3)};
  constraint.transitions[3] = {edge(d1, 4), edge(d2, 4)};

  const BeamDecoder decoder(scorer, surfaces);

  ConversionOptions options;
  options.rnn_weight = 1.0f;
  options.beam_width = 2;
  options.nbest = 10;
  const std::vector<Candidate> result = decoder.decode(constraint, options);

  REQUIRE(result.size() > 0);
  CHECK(result.size() <= 10);
  for (size_t i = 0; i < result.size(); ++i) {
    for (size_t j = i + 1; j < result.size(); ++j) {
      INFO("surfaces at " << i << " and " << j);
      CHECK(result[i].surface != result[j].surface);
    }
  }

  const std::vector<Candidate> ranked =
      eternitype::test::exhaustiveDecode(constraint, scorer, surfaces,
                                           oracleOptions(1000));
  for (const Candidate& candidate : result) {
    const Candidate* found = nullptr;
    for (const Candidate& reference : ranked) {
      if (reference.morphemes == candidate.morphemes) {
        found = &reference;
        break;
      }
    }
    INFO("candidate surface: " << candidate.surface);
    REQUIRE(found != nullptr);
    CHECK(found->score == candidate.score);
    CHECK(found->surface == candidate.surface);
    CHECK(found->rnn_score == candidate.rnn_score);
  }
}

TEST_CASE("Unit9 case 14: repeated decoding is deterministic and "
          "non-destructive",
          "[decoder]") {
  const MorphemeId m1 = 1;
  const MorphemeId m2 = 2;
  const MorphemeId m3 = 3;

  FakeScorer scorer;
  scorer.stepScore[m1] = 1.5f;
  scorer.stepScore[m2] = -0.25f;
  scorer.stepScore[m3] = 2.0f;
  scorer.finishScore[static_cast<int32_t>(m3)] = -0.5f;

  FakeSurfaces surfaces;
  surfaces.byId[m1] = "き";
  surfaces.byId[m2] = "ょう";
  surfaces.byId[m3] = "は";

  FakeConstraint constraint;
  constraint.length = 3;
  constraint.acceptValue = 3;
  constraint.transitions[0] = {edge(m1, 1)};
  constraint.transitions[1] = {edge(m2, 2)};
  constraint.transitions[2] = {edge(m3, 3)};

  const BeamDecoder decoder(scorer, surfaces);
  const ConversionOptions options;

  const std::vector<Candidate> first = decoder.decode(constraint, options);
  const std::vector<Candidate> second = decoder.decode(constraint, options);

  REQUIRE(first.size() == 1);
  REQUIRE(second.size() == 1);
  CHECK(first[0].surface == second[0].surface);
  CHECK(first[0].morphemes == second[0].morphemes);
  CHECK(first[0].score == second[0].score);
  CHECK(first[0].rnn_score == second[0].rnn_score);
  CHECK(first[0].linear_score == second[0].linear_score);
  CHECK(first[0].local_score == second[0].local_score);
}

TEST_CASE("Unit11 case D-C15: local score accumulates and gamma scales the "
          "total", "[decoder]") {
  const MorphemeId m1 = 1;
  const MorphemeId m2 = 2;
  const MorphemeId m3 = 3;

  FakeScorer scorer;
  scorer.localScore = 1.0f;
  scorer.stepScore[m1] = 1.5f;
  scorer.stepScore[m2] = -0.25f;
  scorer.stepScore[m3] = 2.0f;
  scorer.finishScore[static_cast<int32_t>(m3)] = -0.5f;

  FakeSurfaces surfaces;
  surfaces.byId[m1] = "き";
  surfaces.byId[m2] = "ょう";
  surfaces.byId[m3] = "は";

  FakeConstraint constraint;
  constraint.length = 3;
  constraint.acceptValue = 3;
  constraint.transitions[0] = {edge(m1, 1)};
  constraint.transitions[1] = {edge(m2, 2)};
  constraint.transitions[2] = {edge(m3, 3)};

  const BeamDecoder decoder(scorer, surfaces);

  ConversionOptions options;
  options.rnn_weight = 1.0f;
  options.local_weight = 2.0f;
  const std::vector<Candidate> result = decoder.decode(constraint, options);

  REQUIRE(result.size() == 1);
  CHECK(result[0].morphemes == std::vector<MorphemeId>{m1, m2, m3});
  CHECK(result[0].rnn_score == (1.5f + (-0.25f)) + 2.0f);
  CHECK(result[0].linear_score == 0.0f);
  CHECK(result[0].local_score ==
        static_cast<float>(result[0].morphemes.size()) * 1.0f);
  CHECK(result[0].score ==
        ((((((0.0f + 1.0f * 1.5f) + 2.0f * 1.0f) + 1.0f * (-0.25f)) +
            2.0f * 1.0f) +
           1.0f * 2.0f) +
          2.0f * 1.0f));
}

TEST_CASE("Unit11 case D-C16: gamma zero removes local from the total",
          "[decoder]") {
  const MorphemeId m1 = 1;
  const MorphemeId m2 = 2;
  const MorphemeId m3 = 3;

  FakeScorer scorer;
  scorer.localScore = 1.0f;
  scorer.stepScore[m1] = 1.5f;
  scorer.stepScore[m2] = -0.25f;
  scorer.stepScore[m3] = 2.0f;
  scorer.finishScore[static_cast<int32_t>(m3)] = -0.5f;

  FakeSurfaces surfaces;
  surfaces.byId[m1] = "き";
  surfaces.byId[m2] = "ょう";
  surfaces.byId[m3] = "は";

  FakeConstraint constraint;
  constraint.length = 3;
  constraint.acceptValue = 3;
  constraint.transitions[0] = {edge(m1, 1)};
  constraint.transitions[1] = {edge(m2, 2)};
  constraint.transitions[2] = {edge(m3, 3)};

  const BeamDecoder decoder(scorer, surfaces);

  ConversionOptions options;
  options.rnn_weight = 1.0f;
  options.local_weight = 0.0f;
  const std::vector<Candidate> result = decoder.decode(constraint, options);

  REQUIRE(result.size() == 1);
  CHECK(result[0].morphemes == std::vector<MorphemeId>{m1, m2, m3});
  CHECK(result[0].rnn_score == (1.5f + (-0.25f)) + 2.0f);
  CHECK(result[0].linear_score == 0.0f);
  CHECK(result[0].local_score ==
        static_cast<float>(result[0].morphemes.size()) * 1.0f);
  CHECK(result[0].score ==
        (((0.0f + 1.0f * 1.5f) + 1.0f * (-0.25f)) + 1.0f * 2.0f));
}

TEST_CASE("Unit12 case D-C17: the decoder scores through one batch call",
          "[decoder]") {
  const MorphemeId m1 = 1;
  const MorphemeId m2 = 2;
  const MorphemeId m3 = 3;

  BatchFakeScorer scorer;
  scorer.stepScore[m1] = 1.5f;
  scorer.stepScore[m2] = -0.25f;
  scorer.stepScore[m3] = 2.0f;
  scorer.finishScore[static_cast<int32_t>(m3)] = -0.5f;

  FakeSurfaces surfaces;
  surfaces.byId[m1] = "き";
  surfaces.byId[m2] = "ょう";
  surfaces.byId[m3] = "は";

  FakeConstraint constraint;
  constraint.length = 3;
  constraint.acceptValue = 3;
  constraint.transitions[0] = {edge(m1, 1)};
  constraint.transitions[1] = {edge(m2, 2)};
  constraint.transitions[2] = {edge(m3, 3)};

  ConversionOptions options;
  options.rnn_weight = 1.0f;
  options.nbest = 1;

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result = decoder.decode(constraint, options);

  REQUIRE(scorer.batchCalls > 0);
  REQUIRE(scorer.stepCalls == 0);

  REQUIRE(result.size() == 1);
  CHECK(result[0].morphemes == std::vector<MorphemeId>{m1, m2, m3});
  CHECK(result[0].surface == "きょうは");
  CHECK(result[0].score ==
        (((0.0f + 1.0f * 1.5f) + 1.0f * (-0.25f)) + 1.0f * 2.0f));
  CHECK(result[0].rnn_score == (1.5f + (-0.25f)) + 2.0f);
  CHECK(result[0].linear_score == 0.0f);
  CHECK(result[0].local_score == 0.0f);
}

TEST_CASE("Unit12 case D-C18: a scorer without stepBatch uses the default "
          "loop",
          "[decoder]") {
  const MorphemeId m1 = 1;
  const MorphemeId m2 = 2;
  const MorphemeId m3 = 3;

  FakeScorer scorer;
  scorer.stepScore[m1] = 1.5f;
  scorer.stepScore[m2] = -0.25f;
  scorer.stepScore[m3] = 2.0f;
  scorer.finishScore[static_cast<int32_t>(m3)] = -0.5f;

  FakeSurfaces surfaces;
  surfaces.byId[m1] = "き";
  surfaces.byId[m2] = "ょう";
  surfaces.byId[m3] = "は";

  FakeConstraint constraint;
  constraint.length = 3;
  constraint.acceptValue = 3;
  constraint.transitions[0] = {edge(m1, 1)};
  constraint.transitions[1] = {edge(m2, 2)};
  constraint.transitions[2] = {edge(m3, 3)};

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result =
      decoder.decode(constraint, unitAlphaOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].morphemes == std::vector<MorphemeId>{m1, m2, m3});
  CHECK(result[0].surface == "きょうは");
  CHECK(result[0].score ==
        (((0.0f + 1.0f * 1.5f) + 1.0f * (-0.25f)) + 1.0f * 2.0f));
  CHECK(result[0].rnn_score == (1.5f + (-0.25f)) + 2.0f);
}

TEST_CASE("Unit12 case D-C19: widening stops when the unique count cannot "
          "grow",
          "[decoder]") {
  const MorphemeId mA = 40;
  const MorphemeId mB = 41;
  const MorphemeId mEnd = 42;

  FakeScorer scorer;
  scorer.stepScore[mA] = 2.0f;
  scorer.stepScore[mB] = 1.5f;
  scorer.stepScore[mEnd] = 0.1f;

  FakeSurfaces surfaces;
  surfaces.byId[mA] = "S";
  surfaces.byId[mB] = "S";
  surfaces.byId[mEnd] = "E";

  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(mA, 1), edge(mB, 1)};
  constraint.transitions[1] = {edge(mEnd, 2)};

  ConversionOptions options;
  options.rnn_weight = 1.0f;
  options.beam_width = 1;
  options.nbest = 2;

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result = decoder.decode(constraint, options);

  // Both morpheme paths materialize the same surface, so no widening can
  // add a unique candidate: an unconditional widen-to-cap policy would run
  // widths 1,2,4,8 (four runs), the stop-rule must return after the first
  // non-growing rerun (two runs).
  REQUIRE(result.size() == 1);
  CHECK(result[0].surface == "SE");
  CHECK(constraint.expandCalls == constraint.inputLength() * 2);
}

TEST_CASE("Unit12 case D-C20: a satisfying widen keeps growing to nbest",
          "[decoder]") {
  const MorphemeId mA = 50;
  const MorphemeId mB = 51;
  const MorphemeId mEnd = 52;

  FakeScorer scorer;
  scorer.stepScore[mA] = 0.5f;
  scorer.stepScore[mB] = 1.5f;
  scorer.stepScore[mEnd] = 0.2f;
  scorer.finishScore[static_cast<int32_t>(mEnd)] = -0.4f;

  FakeSurfaces surfaces;
  surfaces.byId[mA] = "A";
  surfaces.byId[mB] = "B";
  surfaces.byId[mEnd] = "E";

  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(mA, 1), edge(mB, 1)};
  constraint.transitions[1] = {edge(mEnd, 2)};

  ConversionOptions options;
  options.rnn_weight = 1.0f;
  options.beam_width = 1;
  options.nbest = 2;

  const BeamDecoder decoder(scorer, surfaces);
  const std::vector<Candidate> result = decoder.decode(constraint, options);

  // Width 1 yields one unique surface; the first widen reaches nbest, which
  // must still win over the stop-rule (the same count as an unconditional
  // widen-to-cap policy).
  REQUIRE(result.size() == 2);
  CHECK(result[0].surface == "BE");
  CHECK(result[0].morphemes == std::vector<MorphemeId>{mB, mEnd});
  CHECK(result[0].score == ((0.0f + 1.0f * 1.5f) + 1.0f * 0.2f));
  CHECK(result[1].surface == "AE");
  CHECK(result[1].morphemes == std::vector<MorphemeId>{mA, mEnd});
  CHECK(result[1].score == ((0.0f + 1.0f * 0.5f) + 1.0f * 0.2f));
  CHECK(constraint.expandCalls == constraint.inputLength() * 2);
}

// Unit 20 (IMPLPLAN-20 §2): per-position diversity caps. Observables are the
// completed candidate lists only — no decoder internals are inspected.

TEST_CASE("Unit20 case D-C21: exact-surface cap keeps a rival surface alive",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;

  std::vector<Transition> first;
  // Thirty same-surface chains: with a bounded beam of any width up to the
  // widen cap, they alone fill every slot and widen-stop ends the search with
  // a single candidate — the defect this cap addresses.
  for (int i = 0; i < 30; ++i) {
    const MorphemeId m = static_cast<MorphemeId>(200 + i);
    scorer.stepScore[m] = 30.0f - static_cast<float>(i);
    surfaces.byId[m] = "同";
    first.push_back(edge(m, 1));
  }
  const MorphemeId other = 210;
  scorer.stepScore[other] = 0.0f;
  surfaces.byId[other] = "別";
  first.push_back(edge(other, 1));
  const MorphemeId end = 211;
  scorer.stepScore[end] = 0.0f;
  surfaces.byId[end] = "末";
  constraint.transitions[0] = first;
  constraint.transitions[1] = {edge(end, 2)};

  const BeamDecoder decoder(scorer, surfaces);
  ConversionOptions options = unitAlphaOptions();
  options.beam_width = 3;
  options.nbest = 2;
  const std::vector<Candidate> result = decoder.decode(constraint, options);

  // Without the cap every width keeps only 同 chains and the widen-stop
  // returns one candidate; the exact-surface cap (kSurfaceDiversityCap = 2)
  // leaves one slot for 別.
  REQUIRE(result.size() == 2);
  CHECK(result[0].surface == "同末");
  CHECK(result[1].surface == "別末");
}

TEST_CASE("Unit20 case D-C22: segmentation cap admits a rival segmentation",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  FakeConstraint constraint;
  constraint.length = 3;
  constraint.acceptValue = 3;

  // Segmentation A: a0..a8 (one codepoint each) then s then f.
  std::vector<Transition> first;
  for (int i = 0; i < 9; ++i) {
    const MorphemeId m = static_cast<MorphemeId>(300 + i);
    scorer.stepScore[m] = 9.0f - static_cast<float>(i);
    surfaces.byId[m] = "a" + std::to_string(i);
    first.push_back(edge(m, 1));
  }
  // Segmentation B jumps straight to position 2 (two codepoints, surface b).
  const MorphemeId b = 320;
  scorer.stepScore[b] = 0.5f;
  surfaces.byId[b] = "b";
  first.push_back(edge(b, 2));
  constraint.transitions[0] = first;

  const MorphemeId s = 321;
  scorer.stepScore[s] = 0.0f;
  surfaces.byId[s] = "s";
  constraint.transitions[1] = {edge(s, 2)};

  const MorphemeId f = 322;
  scorer.stepScore[f] = 0.0f;
  surfaces.byId[f] = "f";
  constraint.transitions[2] = {edge(f, 3)};

  const BeamDecoder decoder(scorer, surfaces);
  ConversionOptions options = unitAlphaOptions();
  options.beam_width = 9;
  // nbest == beam width so a satisfying run never widens: at this size the
  // only observable difference is whether b's chain survived position 2.
  options.nbest = 9;
  const std::vector<Candidate> result = decoder.decode(constraint, options);

  // At position 2, nine equal-segmentation chains would fill the beam and
  // evict b; the segmentation cap (kSegmentationDiversityCap = 8) keeps b.
  REQUIRE(result.size() == 9);
  CHECK(result[0].surface == "a0sf");
  CHECK(result[8].surface == "bf");
}

TEST_CASE("Unit20 case D-C23: caps do not disturb a diversity-rich universe",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;

  std::vector<Transition> first;
  const MorphemeId ids[] = {400, 401, 402};
  const char* texts[] = {"甲", "乙", "丙"};
  const float scores[] = {1.0f, 2.0f, 3.0f};
  for (int i = 0; i < 3; ++i) {
    scorer.stepScore[ids[i]] = scores[i];
    surfaces.byId[ids[i]] = texts[i];
    first.push_back(edge(ids[i], 1));
  }
  const MorphemeId end = 410;
  scorer.stepScore[end] = 0.0f;
  surfaces.byId[end] = "尾";
  constraint.transitions[0] = first;
  constraint.transitions[1] = {edge(end, 2)};

  const BeamDecoder decoder(scorer, surfaces);
  ConversionOptions options = unitAlphaOptions();
  options.beam_width = 8;
  const std::vector<Candidate> result = decoder.decode(constraint, options);

  REQUIRE(result.size() == 3);
  CHECK(result[0].surface == "丙尾");
  CHECK(result[1].surface == "乙尾");
  CHECK(result[2].surface == "甲尾");
}

// Unit 21 (IMPLPLAN-21 §6.2): fake-universe form-legality accounting.

TEST_CASE("Unit21 DC-1: entry charge for a non-licence row", "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  FakeConstraint constraint;
  constraint.length = 1;
  constraint.acceptValue = 1;
  constraint.transitions[0] = {edge(101, 1)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == -kSuppressedPenalty);
}

TEST_CASE("Unit21 DC-2: deferred row and licence refund", "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  surfaces.byId[102] = "a";
  surfaces.byId[104] = "x";
  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(102, 1)};
  constraint.transitions[1] = {edge(104, 2)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == 0.0f);
}

TEST_CASE("Unit21 DC-3: deferred row with no licence match", "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  surfaces.byId[102] = "a";
  surfaces.byId[108] = "y";
  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(102, 1)};
  constraint.transitions[1] = {edge(108, 2)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == -kIllegitPenalty);
}

TEST_CASE("Unit21 DC-4: host match charges nothing", "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  surfaces.byId[107] = "a";
  surfaces.byId[103] = "b";
  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(107, 1)};
  constraint.transitions[1] = {edge(103, 2)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == 0.0f);
}

TEST_CASE("Unit21 DC-5: host mismatch charges the host verdict",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  surfaces.byId[104] = "a";
  surfaces.byId[103] = "b";
  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(104, 1)};
  constraint.transitions[1] = {edge(103, 2)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == -kIllegitPenalty);
}

TEST_CASE("Unit21 DC-6: host row is not charged as a class penalty",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  surfaces.byId[104] = "a";
  surfaces.byId[103] = "b";
  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(104, 1)};
  constraint.transitions[1] = {edge(103, 2)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == -kIllegitPenalty);
  CHECK(result[0].local_score != -2.0f * kIllegitPenalty);
}

TEST_CASE("Unit21 DC-7: a non-licence previous row is charged once",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  surfaces.byId[101] = "a";
  surfaces.byId[104] = "b";
  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(101, 1)};
  constraint.transitions[1] = {edge(104, 2)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == -kSuppressedPenalty);
}

TEST_CASE("Unit21 DC-8: a deferred final row is charged at completion",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  surfaces.byId[102] = "a";
  FakeConstraint constraint;
  constraint.length = 1;
  constraint.acceptValue = 1;
  constraint.transitions[0] = {edge(102, 1)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == -kIllegitPenalty);
}

TEST_CASE("Unit21 DC-9: completion ignores a final row's licences",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  surfaces.byId[105] = "a";
  FakeConstraint constraint;
  constraint.length = 1;
  constraint.acceptValue = 1;
  constraint.transitions[0] = {edge(105, 1)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == -kIllegitPenalty);
  CHECK(result[0].local_score != -kSuppressedPenalty);
}

TEST_CASE("Unit21 DC-10: an empty candidate has no form penalty",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  FakeConstraint constraint;
  constraint.length = 0;
  constraint.acceptValue = 0;

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == 0.0f);
}

TEST_CASE("Unit21 DC-11: a synthetic candidate satisfies a surface licence",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  surfaces.byId[102] = "a";
  surfaces.byId[999] = "x";
  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(102, 1)};
  constraint.transitions[1] = {edge(999, 2)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == 0.0f);
}

TEST_CASE("Unit21 DC-12: the first morpheme is not host-checked",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  surfaces.byId[103] = "a";
  FakeConstraint constraint;
  constraint.length = 1;
  constraint.acceptValue = 1;
  constraint.transitions[0] = {edge(103, 1)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == 0.0f);
}

TEST_CASE("Unit21 DC-13: the local weight scales form penalties",
          "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  FakeConstraint constraint;
  constraint.length = 1;
  constraint.acceptValue = 1;
  constraint.transitions[0] = {edge(101, 1)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions(2.0f));

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == -kSuppressedPenalty);
  CHECK(result[0].score == -2.0f * kSuppressedPenalty);
}

TEST_CASE("Unit21 DC-14: split て-form host matches", "[decoder]") {
  FakeScorer scorer;
  FakeSurfaces surfaces;
  surfaces.byId[109] = "て";
  surfaces.byId[110] = "a";
  FakeConstraint constraint;
  constraint.length = 2;
  constraint.acceptValue = 2;
  constraint.transitions[0] = {edge(109, 1)};
  constraint.transitions[1] = {edge(110, 2)};

  const FormLegality form = formLegality();
  FakeCells cells = formCells();
  const BeamDecoder decoder(scorer, surfaces, &form, &cells);
  const std::vector<Candidate> result =
      decoder.decode(constraint, formOptions());

  REQUIRE(result.size() == 1);
  CHECK(result[0].local_score == 0.0f);
}
