// probe_formprior: per-conjugation-form dictionary enumeration + context-free
// linear t0. Read-only measurement for INVESTIGATE-formprior.md.
//
// For each target baseform, groups all dictionary records by
// (pos id, subpos id), then reports per-record rnnId, conjForm and the
// single-morpheme first linear step from LinearScorer::scoreSequence.
//
// Build: standalone probe recipe (jpp .a group from build/eternitype).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/dic/dictionary.h"
#include "core/dic/field_reader.h"
#include "core/env.h"
#include "jumandic/shared/jumandic_env.h"

#include "eternitype/linear_scorer.h"
#include "eternitype/morphemes.h"
#include "eternitype/rnn_scorer.h"

namespace core = jumanpp::core;
namespace dic = jumanpp::core::dic;
namespace jime = eternitype;
using jumanpp::StringPiece;

static std::string sp2s(StringPiece sp) {
  return std::string(sp.begin(), sp.end());
}

static size_t utf8Codepoints(StringPiece sp) {
  size_t n = 0;
  for (unsigned char c : sp) {
    if ((c & 0xC0) != 0x80) ++n;
  }
  return n;
}

static std::string fieldString(const dic::DictionaryHolder& d,
                               const char* name, int32_t ptr) {
  const auto* f = d.fieldByName(StringPiece(name, std::strlen(name)));
  if (f == nullptr) return "?";
  StringPiece sp;
  if (!f->strings.readAt(ptr, &sp)) return "?";
  return sp2s(sp);
}

struct RecordRow {
  uint32_t idx = 0;
  std::string surface;
  std::string reading;
  std::string ctype;
  std::string cform;
  uint32_t conjType = 0;
  uint32_t conjForm = 0;
  uint32_t rnnId = 0;
  size_t readingCps = 0;
  bool scored = false;
  float t0 = 0.0f;
};

struct FormAgg {
  size_t n = 0;
  double sum = 0.0;
  float minv = 0.0f;
  float maxv = 0.0f;
};

int main(int argc, char** argv) {
  const std::string model =
      argc > 1 ? argv[1] : "third_party/jumanpp/model/jumandic.jppmdl";

  static const std::vector<std::string> kTargets = {
      "ない", "いる", "れる", "られる", "ます",
      "た",   "だ",   "そう", "泳ぐ"};

  core::JumanppEnv env;
  if (!env.loadModel(StringPiece{model}).isOk()) {
    std::fprintf(stderr, "env loadModel FAILED: %s\n", model.c_str());
    return 2;
  }
  jime::MorphemeDictionary dictionary;
  if (!jime::MorphemeDictionary::load(&env, &dictionary).isOk()) {
    std::fprintf(stderr, "MorphemeDictionary load FAILED\n");
    return 2;
  }
  jime::RnnScorer rnn;
  if (!jime::RnnScorer::load(&env, &rnn).isOk()) {
    std::fprintf(stderr, "RnnScorer load FAILED\n");
    return 2;
  }
  if (!rnn.buildVocabMap(&dictionary, nullptr).isOk()) {
    std::fprintf(stderr, "buildVocabMap FAILED\n");
    return 2;
  }
  jime::LinearScorer linear;
  if (!jime::LinearScorer::load(&env, &dictionary, &linear).isOk()) {
    std::fprintf(stderr, "LinearScorer load FAILED\n");
    return 2;
  }

  const dic::DictionaryHolder& holder = env.coreHolder()->dic();

  std::map<std::string, std::vector<uint32_t>> byBase;
  for (const auto& t : kTargets) byBase[t];
  const size_t totalRecords = dictionary.size();
  for (size_t i = 0; i < totalRecords; ++i) {
    const std::string bf = sp2s(dictionary.baseform(i));
    auto it = byBase.find(bf);
    if (it != byBase.end()) it->second.push_back(static_cast<uint32_t>(i));
  }

  std::fprintf(stdout, "MODEL %s\n", model.c_str());
  std::fprintf(stdout, "DICTIONARY_RECORDS %zu\n\n", totalRecords);

  for (const auto& target : kTargets) {
    const std::vector<uint32_t>& idxs = byBase[target];
    std::map<std::pair<uint32_t, uint32_t>, std::vector<uint32_t>> groups;
    for (uint32_t idx : idxs) {
      const auto& m = dictionary.at(idx);
      groups[{m.pos, m.subpos}].push_back(idx);
    }
    std::fprintf(stdout, "=== TARGET baseform='%s' records=%zu groups=%zu ===\n",
                 target.c_str(), idxs.size(), groups.size());
    for (const auto& kv : groups) {
      const uint32_t posId = kv.first.first;
      const uint32_t subposId = kv.first.second;
      const std::vector<uint32_t>& members = kv.second;
      const auto& anyM = dictionary.at(members.front());
      const std::string posName = fieldString(holder, "pos", anyM.posPtr);
      const std::string subposName = fieldString(holder, "subpos", anyM.subposPtr);

      std::fprintf(stdout,
                   "--- FAMILY baseform='%s' pos=%u(%s) subpos=%u(%s) "
                   "records=%zu ---\n",
                   target.c_str(), posId, posName.c_str(), subposId,
                   subposName.c_str(), members.size());

      std::set<uint32_t> rnnIds;
      std::set<uint32_t> conjForms;
      std::map<uint32_t, size_t> rnnCount;
      for (uint32_t idx : members) {
        const auto& m = dictionary.at(idx);
        rnnIds.insert(m.rnnId);
        conjForms.insert(m.conjForm);
        ++rnnCount[m.rnnId];
      }
      std::fprintf(stdout, "  distinct_rnnIds=%zu", rnnIds.size());
      for (const auto& rc : rnnCount) {
        std::fprintf(stdout, " rnnId=%u(n=%zu)", rc.first, rc.second);
      }
      std::fprintf(stdout, "\n  distinct_conjFormIds=%zu (%zu over full family)\n",
                   conjForms.size(), conjForms.size());

      bool filtered = false;
      std::vector<uint32_t> scored = members;
      if (members.size() > 300) {
        filtered = true;
        scored.clear();
        for (uint32_t idx : members) {
          if (utf8Codepoints(dictionary.reading(idx)) <= 4) scored.push_back(idx);
        }
      }
      std::fprintf(stdout, "  reading_filter=%s scored_records=%zu\n",
                   filtered ? "reading<=4cp (family>300)" : "none",
                   scored.size());
      if (filtered) {
        std::set<uint32_t> scoredForms;
        for (uint32_t idx : scored) scoredForms.insert(dictionary.at(idx).conjForm);
        std::fprintf(stdout, "  distinct_conjFormIds_in_scored=%zu\n",
                     scoredForms.size());
      }

      std::vector<RecordRow> rows;
      rows.reserve(scored.size());
      size_t scoreFail = 0;
      for (uint32_t idx : scored) {
        const auto& m = dictionary.at(idx);
        RecordRow r;
        r.idx = idx;
        r.surface = sp2s(dictionary.surface(idx));
        r.reading = sp2s(dictionary.reading(idx));
        r.ctype = fieldString(holder, "conjtype", m.conjTypePtr);
        r.cform = fieldString(holder, "conjform", m.conjFormPtr);
        r.conjType = m.conjType;
        r.conjForm = m.conjForm;
        r.rnnId = m.rnnId;
        r.readingCps = utf8Codepoints(dictionary.reading(idx));
        jime::LinearScores ls;
        const StringPiece surf = dictionary.surface(idx);
        if (linear.scoreSequence(surf, std::vector<jime::MorphemeId>{idx}, &ls) &&
            !ls.steps.empty()) {
          r.scored = true;
          r.t0 = ls.steps[0];
        } else {
          ++scoreFail;
        }
        rows.push_back(std::move(r));
      }
      std::sort(rows.begin(), rows.end(), [](const RecordRow& a, const RecordRow& b) {
        if (a.conjForm != b.conjForm) return a.conjForm < b.conjForm;
        if (a.surface != b.surface) return a.surface < b.surface;
        return a.idx < b.idx;
      });
      std::fprintf(stdout, "  score_failures=%zu\n", scoreFail);
      std::fprintf(stdout,
                   "  %-8s %-10s %-12s %-18s %-18s %-14s %s\n", "id",
                   "surface", "reading", "conjType(id/name)", "conjForm(id/name)",
                   "rnnId", "t0");
      for (const auto& r : rows) {
        char ctype[80];
        char cform[80];
        std::snprintf(ctype, sizeof(ctype), "%u/%s", r.conjType, r.ctype.c_str());
        std::snprintf(cform, sizeof(cform), "%u/%s", r.conjForm, r.cform.c_str());
        if (r.scored) {
          std::fprintf(stdout, "  %-8u %-10s %-12s %-18s %-18s %-14u %.6f\n",
                       r.idx, r.surface.c_str(), r.reading.c_str(), ctype, cform,
                       r.rnnId, r.t0);
        } else {
          std::fprintf(stdout, "  %-8u %-10s %-12s %-18s %-18s %-14u SCORE_FAIL\n",
                       r.idx, r.surface.c_str(), r.reading.c_str(), ctype, cform,
                       r.rnnId);
        }
      }

      std::map<uint32_t, FormAgg> aggs;
      for (const auto& r : rows) {
        if (!r.scored) continue;
        FormAgg& a = aggs[r.conjForm];
        if (a.n == 0) {
          a.minv = r.t0;
          a.maxv = r.t0;
        }
        ++a.n;
        a.sum += r.t0;
        a.minv = std::min(a.minv, r.t0);
        a.maxv = std::max(a.maxv, r.t0);
      }
      std::fprintf(stdout, "  FORM_AGGREGATES (scored records):\n");
      for (const auto& ag : aggs) {
        std::string cformName;
        for (const auto& r : rows) {
          if (r.conjForm == ag.first) {
            cformName = r.cform;
            break;
          }
        }
        std::fprintf(stdout,
                     "    conjForm=%u/%s n=%zu mean_t0=%.6f min=%.6f max=%.6f\n",
                     ag.first, cformName.c_str(), ag.second.n,
                     ag.second.sum / static_cast<double>(ag.second.n),
                     ag.second.minv, ag.second.maxv);
      }
      std::fprintf(stdout, "\n");
    }
  }
  return 0;
}
