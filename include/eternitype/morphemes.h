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
#include <vector>

#include "util/status.hpp"
#include "util/string_piece.h"

namespace jumanpp {
namespace core {
class JumanppEnv;
namespace dic {
class DictionaryHolder;
struct DictionaryField;
}  // namespace dic
}  // namespace core
}  // namespace jumanpp

namespace eternitype {

// Design §6.1: 形態素情報構造体.
// String fields (surface/reading/baseform) are stored as 32-bit offsets into
// the model's SHARED string storage instead of std::string copies, per the
// design note: 「実際の実装では文字列の重複保持を避け、可能な限り Juman++
// の辞書ストレージを参照する」. Resolve them through MorphemeDictionary.
struct Morpheme {
  uint32_t id;    // sequential, assigned at enumeration time
  int32_t surfacePtr;    // shared-storage offset
  int32_t readingPtr;    // shared-storage offset
  int32_t baseformPtr;   // shared-storage offset
  // Raw storage positions of the pos/subpos/conjtype/conjform strings
  // (== entryData features-row values; jumandic feature indexes
  // pos=1, subpos=2, conjform=3, conjtype=4). Phase-2 inputs: RNN vocab
  // keys are built from them exactly like RnnIdResolver::reprOf, and the
  // §17.2 compat gate matches stock lattice nodes by feature-row equality.
  int32_t posPtr;        // raw storage position of the pos string
  int32_t subposPtr;     // raw storage position of the subpos string
  int32_t conjTypePtr;   // raw storage position of the conjtype string
  int32_t conjFormPtr;   // raw storage position of the conjform string
  // Raw EntryPtr value of the dictionary record (positive; special
  // ptrs are skipped at enumeration). Phase-5 input: the linear
  // kernels address entries via core::EntryPtr{raw}, and the §17.2-style
  // linear gate matches stock lattice nodes by this exact value.
  int32_t entryPtrRaw;
  uint32_t pos;          // jumandic POS id (名詞=6, 動詞=2, ...)
  uint32_t subpos;       // jumandic sub-POS id (普通名詞=1, ...)
  uint32_t conjType;     // jumandic conjugation-type id (0 = none)
  uint32_t conjForm;     // jumandic conjugation-form id (0 = none)
  uint32_t rnnId;        // §6.1 rnn_id; 0 = unresolved (populated in Phase 2)
  bool isUnknown;        // false for dictionary morphemes (§11 = runtime)
  // Stage C F4b: the record's features kv-list carries the 自動獲得 key
  // (captured at load; consumed ONLY by BadReadingFilter::isBad — the
  // R1k/R2/R3 kanji rules stay marker-independent).
  bool autogenMarker = false;
};

// Stage C: the features kv-list key that marks an auto-acquired record.
// MorphemeDictionary::load writes it into Morpheme::autogenMarker; the
// BadReadingFilter reads only the captured flag.
constexpr char kAutogenMarkerKey[] = "自動獲得";

// Enumerates all dictionary morphemes of a loaded jumandic model
// (REPORT-B traversal workaround; no upstream enumeration API exists).
class MorphemeDictionary {
 public:
  // `env` must have successfully loadModel()'d the jumandic model.
  // initFeatures() is NOT required for enumeration.
  static jumanpp::Status load(jumanpp::core::JumanppEnv* env, MorphemeDictionary* result);

  size_t size() const noexcept { return morphemes_.size(); }
  const Morpheme& at(size_t idx) const;  // asserts idx < size()

  // Zero-copy views into the mmap'd model storage. Valid while the
  // JumanppEnv (its model file) stays alive.
  jumanpp::StringPiece surface(size_t idx) const;
  jumanpp::StringPiece reading(size_t idx) const;
  jumanpp::StringPiece baseform(size_t idx) const;

  // Narrow mutator: the Phase-2 RNN adapter (RnnScorer::buildVocabMap) writes
  // the mapped RNN vocab id (§6.1 rnn_id) per record. No other mutation is
  // supported.
  void setRnnId(size_t idx, uint32_t rnnId);

  // Stage C F4b: whether the record's features kv-list carries the
  // 自動獲得 key (captured at load; consumed ONLY by BadReadingFilter —
  // the R1k/R2/R3 kanji rules stay marker-independent).
  bool autogenMarkerOf(size_t idx) const { return morphemes_.at(idx).autogenMarker; }

 private:
  std::vector<Morpheme> morphemes_;
  const jumanpp::core::dic::DictionaryHolder* holder_ = nullptr;
  const jumanpp::core::dic::DictionaryField* surfaceField_ = nullptr;
  const jumanpp::core::dic::DictionaryField* readingField_ = nullptr;
  const jumanpp::core::dic::DictionaryField* baseformField_ = nullptr;
};

}  // namespace eternitype
