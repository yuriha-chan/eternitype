// Stage C (IMPLPLAN-16 §C): mechanical bad-reading record exclusion.
//
// A record whose raw reading is a fragment/decoration-omission of its raw
// surface (or an auto-acquired Latin surface) must never enter the reading
// trie. The predicate = union R1k|R2|R3|F4a|F4b, transcribed verbatim from
// probes/probe_f4refine.cpp (user-confirmed m1465; ground truth in
// IMPLPLAN-16 §C.5). Excluded records stay in MorphemeDictionary; they are
// skipped at ReadingIndex::build and counted in
// ReadingQualityMetrics::badReadingFiltered.
//
// Marker rule (F4b): autogenMarker is consumed ONLY there; the R1k/R2/R3
// kanji rules are surface/reading-only (marker-independent).
#ifndef ETERNITYPE_BAD_READING_H_
#define ETERNITYPE_BAD_READING_H_

#include <set>
#include <string>
#include <utility>

#include "util/status.hpp"

namespace jumanpp {
class StringPiece;
}  // namespace jumanpp

namespace eternitype {

class MorphemeDictionary;

// Cache-identity component: bump whenever the exclusion predicate changes
// (ReadingIndexIdentity::filterVersion; stale caches are rejected and
// rebuilt).
constexpr uint32_t kBadReadingFilterVersion = 1;

// Mechanical bad-reading record exclusion (Stage C, IMPLPLAN-16 §C):
// isBad() = union R1k|R2|R3|F4a|F4b, transcribed verbatim from
// probes/probe_f4refine.cpp (user-confirmed m1465). build() harvests the
// single-kanji reading table (R3's global side). Excluded records are
// skipped by ReadingIndex::build and counted in
// ReadingQualityMetrics::badReadingFiltered; they stay in
// MorphemeDictionary.
class BadReadingFilter {
 public:
  // Harvests the single-kanji (surface-codepoint, reading) table (R3's
  // global side). Null `out` -> InvalidParameter; never fails otherwise.
  static jumanpp::Status build(const MorphemeDictionary& dic,
                               BadReadingFilter* out);

  // `autogenMarker` = the record's features kv-list carries 自動獲得
  // (MorphemeDictionary::autogenMarkerOf). Surface/reading are RAW
  // dictionary views (no normalization).
  bool isBad(jumanpp::StringPiece surface, jumanpp::StringPiece reading,
             bool autogenMarker) const;

 private:
  // (single-kanji surface codepoint, raw reading string) -> record count.
  std::set<std::pair<char32_t, std::string>> singleKanjiReading_;
};

}  // namespace eternitype

#endif  // ETERNITYPE_BAD_READING_H_
