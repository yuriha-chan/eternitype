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

#include "eternitype/morphemes.h"

#include <cassert>
#include <utility>
#include <vector>

#include "core/dic/dic_entries.h"
#include "core/dic/dictionary.h"
#include "core/dic/field_reader.h"
#include "core/env.h"
#include "jumandic/shared/jumandic_id_resolver.h"

using jumanpp::Status;
using jumanpp::StringPiece;
namespace core = jumanpp::core;
namespace jumandic = jumanpp::jumandic;

namespace eternitype {

Status MorphemeDictionary::load(core::JumanppEnv* env,
                                MorphemeDictionary* result) {
  if (env == nullptr || result == nullptr) {
    return Status::InvalidParameter() << "MorphemeDictionary::load: null argument";
  }
  const core::CoreHolder* core = env->coreHolder();
  if (core == nullptr) {
    return Status::InvalidState()
           << "MorphemeDictionary::load: model was not loaded";
  }
  const core::dic::DictionaryHolder& dic = core->dic();

  const core::dic::DictionaryField* surfaceField =
      dic.fieldByName(StringPiece("surface"));
  const core::dic::DictionaryField* readingField =
      dic.fieldByName(StringPiece("reading"));
  const core::dic::DictionaryField* baseformField =
      dic.fieldByName(StringPiece("baseform"));
  const core::dic::DictionaryField* posField =
      dic.fieldByName(StringPiece("pos"));
  const core::dic::DictionaryField* subposField =
      dic.fieldByName(StringPiece("subpos"));
  const core::dic::DictionaryField* conjTypeField =
      dic.fieldByName(StringPiece("conjtype"));
  const core::dic::DictionaryField* conjFormField =
      dic.fieldByName(StringPiece("conjform"));
  const core::dic::DictionaryField* featuresField =
      dic.fieldByName(StringPiece("features"));

  if (surfaceField == nullptr || readingField == nullptr ||
      baseformField == nullptr || posField == nullptr ||
      subposField == nullptr || conjTypeField == nullptr ||
      conjFormField == nullptr) {
    return Status::InvalidState()
           << "MorphemeDictionary::load: required dictionary field was absent";
  }

  jumandic::JumandicIdResolver resolver;
  Status resolverStatus = resolver.initialize(dic);
  if (!resolverStatus.isOk()) {
    return resolverStatus;
  }

  const int featuresDataIdx =
      (featuresField != nullptr && featuresField->idxInEntry < 0)
          ? ~featuresField->idxInEntry
          : -1;

  std::vector<Morpheme> morphemes;
  core::dic::impl::StringStorageTraversal trav{surfaceField->strings};
  StringPiece s;
  while (trav.next(&s)) {
    if (s.empty()) {
      continue;
    }
    auto indexTraversal = dic.entries().traversal();
    if (indexTraversal.step(s) != core::dic::TraverseStatus::Ok) {
      continue;
    }
    auto entries = indexTraversal.entries();
    while (entries.readOnePtr()) {
      if (entries.currentPtr().isSpecial()) {
        continue;
      }
      core::dic::DicEntryBuffer buf;
      if (!entries.fillEntryData(&buf)) {
        return Status::InvalidState()
               << "MorphemeDictionary::load: failed to read entry data";
      }
      auto feats = buf.features();
      Morpheme m{};
      // IMPLPLAN-15 §1: raw EntryPtr for the Phase-5 linear kernels.
      // currentPtr() is the record just read by readOnePtr(); special
      // (BOS/EOS/Invalid) ptrs were skipped above, so raw is positive.
      m.entryPtrRaw = entries.currentPtr().rawValue();
      m.surfacePtr = feats[surfaceField->idxInEntry];
      m.readingPtr = feats[readingField->idxInEntry];
      m.baseformPtr = feats[baseformField->idxInEntry];
      m.posPtr = feats[posField->idxInEntry];
      m.subposPtr = feats[subposField->idxInEntry];
      m.conjTypePtr = feats[conjTypeField->idxInEntry];
      m.conjFormPtr = feats[conjFormField->idxInEntry];
      auto raw = jumandic::JumandicPosId{feats[posField->idxInEntry],
                                         feats[subposField->idxInEntry],
                                         feats[conjTypeField->idxInEntry],
                                         feats[conjFormField->idxInEntry]};
      auto ext = resolver.dicToJuman(raw);
      m.pos = static_cast<uint32_t>(ext.pos);
      m.subpos = static_cast<uint32_t>(ext.subpos);
      m.conjType = static_cast<uint32_t>(ext.conjType);
      m.conjForm = static_cast<uint32_t>(ext.conjForm);
      m.id = static_cast<uint32_t>(morphemes.size());
      m.rnnId = 0;
      m.isUnknown = false;
      if (featuresDataIdx >= 0 && buf.nextData()) {
        // Aliased entries materialize their data row on nextData().
        const auto data = buf.data();
        if (static_cast<size_t>(featuresDataIdx) < data.size()) {
          const jumanpp::i32 featuresPtr = data[featuresDataIdx];
          if (featuresPtr >= 0) {
            auto features = featuresField->postions.kvListAt(featuresPtr);
            while (features.moveNext()) {
              StringPiece key;
              if (!featuresField->strings.readAt(features.key(), &key)) {
                continue;
              }
              StringPiece value;
              if (!features.hasValue() ||
                  !featuresField->strings.readAt(features.value(), &value)) {
                continue;
              }
              if (key == kAutogenMarkerKey) {
                m.autogenMarker = true;
                break;
              }
            }
          }
        }
      }
      morphemes.push_back(m);
    }
  }

  result->morphemes_ = std::move(morphemes);
  result->holder_ = &dic;
  result->surfaceField_ = surfaceField;
  result->readingField_ = readingField;
  result->baseformField_ = baseformField;
  return Status::Ok();
}

const Morpheme& MorphemeDictionary::at(size_t idx) const {
  assert(idx < morphemes_.size());
  return morphemes_[idx];
}

StringPiece MorphemeDictionary::surface(size_t idx) const {
  StringPiece sp;
  surfaceField_->strings.readAt(at(idx).surfacePtr, &sp);
  return sp;
}

StringPiece MorphemeDictionary::reading(size_t idx) const {
  StringPiece sp;
  readingField_->strings.readAt(at(idx).readingPtr, &sp);
  return sp;
}

StringPiece MorphemeDictionary::baseform(size_t idx) const {
  StringPiece sp;
  baseformField_->strings.readAt(at(idx).baseformPtr, &sp);
  return sp;
}

void MorphemeDictionary::setRnnId(size_t idx, uint32_t rnnId) {
  if (idx < morphemes_.size()) {
    morphemes_[idx].rnnId = rnnId;
  }
}

}  // namespace eternitype
