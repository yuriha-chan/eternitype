// probe_top100: rank conjugatable lexemes by the RNN credit of their 基本形
// record (conjForm id 2) and emit the top-100 with complete record inventories.
//
// Read-only measurement for INVESTIGATE-top100.md. Build/run recipe is the
// standalone jpp recipe used by probe_formtable.cpp without the engine parts.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/dic/dictionary.h"
#include "core/dic/field_reader.h"
#include "core/env.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumandic_ids.h"

#include "eternitype/morphemes.h"
#include "eternitype/normalize.h"
#include "eternitype/rnn_scorer.h"

namespace core = jumanpp::core;
namespace dic = jumanpp::core::dic;
namespace jime = eternitype;
using jumanpp::StringPiece;

static std::string sp2s(StringPiece sp) {
  return std::string(sp.begin(), sp.end());
}

static std::string fieldString(const dic::DictionaryHolder& d,
                               const char* name, int32_t ptr) {
  const auto* f = d.fieldByName(StringPiece(name, std::strlen(name)));
  if (f == nullptr) return "?";
  StringPiece sp;
  if (!f->strings.readAt(ptr, &sp)) return "?";
  return sp2s(sp);
}

static std::string idName(uint32_t id,
                          const std::map<uint32_t, std::string>& m) {
  auto it = m.find(id);
  if (it == m.end()) return "?";
  return it->second;
}

static std::string formName(uint32_t type, uint32_t form,
                            const std::map<std::pair<uint32_t, uint32_t>,
                                           std::string>& m) {
  auto it = m.find({type, form});
  if (it == m.end()) return "?";
  return it->second;
}

static uint32_t posIdByName(const std::string& name) {
  for (size_t i = 0; i < jumanpp::jumandic::posInfoCount; ++i) {
    const auto& p = jumanpp::jumandic::posInfo[i];
    if (sp2s(p.part2) == "*" && sp2s(p.part1) == name) return p.id1;
  }
  return UINT32_MAX;
}

static std::string posNameById(uint32_t id) {
  for (size_t i = 0; i < jumanpp::jumandic::posInfoCount; ++i) {
    const auto& p = jumanpp::jumandic::posInfo[i];
    if (sp2s(p.part2) == "*" && p.id1 == id) return sp2s(p.part1);
  }
  return "?";
}

static uint32_t subposIdByName(const std::string& pos,
                               const std::string& subpos) {
  for (size_t i = 0; i < jumanpp::jumandic::posInfoCount; ++i) {
    const auto& p = jumanpp::jumandic::posInfo[i];
    if (sp2s(p.part1) == pos && sp2s(p.part2) == subpos) return p.id2;
  }
  return UINT32_MAX;
}

static uint32_t findFirstRecord(const jime::MorphemeDictionary& d,
                                const std::string& surface, uint32_t pos,
                                uint32_t subpos) {
  for (size_t i = 0; i < d.size(); ++i) {
    if (sp2s(d.surface(i)) != surface) continue;
    const auto& m = d.at(i);
    if (m.pos != pos) continue;
    if (subpos != UINT32_MAX && m.subpos != subpos) continue;
    return static_cast<uint32_t>(i);
  }
  return UINT32_MAX;
}

static std::string makeKey(const std::string& baseform, uint32_t pos,
                           uint32_t subpos) {
  std::string key;
  key.reserve(baseform.size() + 12);
  key += baseform;
  key.push_back('\x1f');
  key += std::to_string(pos);
  key.push_back('\x1f');
  key += std::to_string(subpos);
  return key;
}

struct Lexeme {
  std::string baseform;
  uint32_t pos = 0;
  uint32_t subpos = 0;
  uint32_t firstRecord = 0;
  std::vector<uint32_t> records;
  std::vector<uint32_t> kihon;
  bool conjugatable = false;
  bool ranked = false;
  bool skippedNoKihon = false;
  uint32_t kihonId = 0;
  std::vector<uint32_t> carrier;
  std::string carrierLabel;
  bool otherCarrier = false;
  float credit = 0.0f;
  int position = -1;
};

struct SanityItem {
  const char* label;
  std::string baseform;
  int pos;
  int subpos;
};

int main(int argc, char** argv) {
  const std::string model =
      argc > 1 ? argv[1] : "third_party/jumanpp/model/jumandic.jppmdl";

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

  const dic::DictionaryHolder& holder = env.coreHolder()->dic();

  std::map<uint32_t, std::string> conjTypeName;
  std::map<std::pair<uint32_t, uint32_t>, std::string> conjFormName;
  for (size_t i = 0; i < jumanpp::jumandic::conjInfoCount; ++i) {
    const auto& t = jumanpp::jumandic::conjInfo[i];
    conjTypeName[t.id1] = sp2s(t.part1);
    conjFormName[{t.id1, t.id2}] = sp2s(t.part2);
  }

  const uint32_t posDoushi = posIdByName("動詞");
  const uint32_t posKeiyoushi = posIdByName("形容詞");
  const uint32_t posHanteishi = posIdByName("判定詞");
  const uint32_t posSetsubiji = posIdByName("接尾辞");
  const uint32_t posJodoushi = posIdByName("助動詞");
  const uint32_t posShijishi = posIdByName("指示詞");
  const uint32_t posJoshi = posIdByName("助詞");
  const uint32_t subposMeishiShijishi =
      subposIdByName("指示詞", "名詞形態指示詞");
  const uint32_t subposKakuJoshi = subposIdByName("助詞", "格助詞");
  if (posDoushi == UINT32_MAX || posKeiyoushi == UINT32_MAX ||
      posHanteishi == UINT32_MAX || posSetsubiji == UINT32_MAX ||
      posJodoushi == UINT32_MAX || posShijishi == UINT32_MAX ||
      posJoshi == UINT32_MAX || subposMeishiShijishi == UINT32_MAX ||
      subposKakuJoshi == UINT32_MAX) {
    std::fprintf(stderr, "STOP: carrier POS id resolution failed\n");
    return 2;
  }

  const uint32_t soreId =
      findFirstRecord(dictionary, "それ", posShijishi, subposMeishiShijishi);
  const uint32_t gaId =
      findFirstRecord(dictionary, "が", posJoshi, subposKakuJoshi);
  const uint32_t tabeId = 47283;
  if (soreId == UINT32_MAX) {
    std::fprintf(stderr, "STOP: carrier それ was not found\n");
    return 2;
  }
  if (gaId == UINT32_MAX) {
    std::fprintf(stderr, "STOP: carrier が was not found\n");
    return 2;
  }
  if (tabeId >= dictionary.size() ||
      sp2s(dictionary.surface(tabeId)) != "たべ" ||
      dictionary.at(tabeId).pos != posDoushi) {
    std::fprintf(stderr, "STOP: carrier たべ id 47283 verification failed\n");
    return 2;
  }

  std::unordered_map<std::string, uint32_t> keyToLexeme;
  keyToLexeme.reserve(1 << 19);
  std::vector<Lexeme> lexemes;
  lexemes.reserve(1 << 19);

  for (size_t i = 0; i < dictionary.size(); ++i) {
    const auto& m = dictionary.at(i);
    const std::string baseform = sp2s(dictionary.baseform(i));
    const std::string key = makeKey(baseform, m.pos, m.subpos);
    auto it = keyToLexeme.find(key);
    uint32_t lexIdx;
    if (it == keyToLexeme.end()) {
      lexIdx = static_cast<uint32_t>(lexemes.size());
      keyToLexeme.emplace(key, lexIdx);
      Lexeme lex;
      lex.baseform = baseform;
      lex.pos = m.pos;
      lex.subpos = m.subpos;
      lex.firstRecord = static_cast<uint32_t>(i);
      lexemes.push_back(std::move(lex));
    } else {
      lexIdx = it->second;
    }
    Lexeme& lex = lexemes[lexIdx];
    lex.records.push_back(static_cast<uint32_t>(i));
    if (m.conjForm == 2) lex.kihon.push_back(static_cast<uint32_t>(i));
    if (m.conjType != 0) lex.conjugatable = true;
  }

  uint64_t notConjugatable = 0;
  uint64_t skippedNoKihon = 0;
  uint64_t ambiguousKihon = 0;
  std::vector<uint32_t> rankedIndices;
  rankedIndices.reserve(lexemes.size());

  jime::RnnState bos = rnn.initialState();

  std::map<uint32_t, uint64_t> otherPosCounts;
  for (uint32_t idx = 0; idx < lexemes.size(); ++idx) {
    Lexeme& lex = lexemes[idx];
    if (!lex.conjugatable) {
      ++notConjugatable;
      continue;
    }
    if (lex.kihon.empty()) {
      lex.skippedNoKihon = true;
      ++skippedNoKihon;
      continue;
    }
    if (lex.kihon.size() > 1) {
      ++ambiguousKihon;
      const std::string posName = fieldString(
          holder, "pos", dictionary.at(lex.firstRecord).posPtr);
      const std::string subposName = fieldString(
          holder, "subpos", dictionary.at(lex.firstRecord).subposPtr);
      std::fprintf(stdout,
                   "AMBIG lexeme=%s pos=%u subpos=%u posName=%s subposName=%s "
                   "kihon_count=%zu ids=",
                   lex.baseform.c_str(), lex.pos, lex.subpos, posName.c_str(),
                   subposName.c_str(), lex.kihon.size());
      for (size_t k = 0; k < lex.kihon.size(); ++k) {
        std::fprintf(stdout, "%s%u", k == 0 ? "" : ",", lex.kihon[k]);
      }
      std::fprintf(stdout, " using=%u\n", lex.kihon.front());
    }
    lex.kihonId = lex.kihon.front();

    if (lex.pos == posDoushi || lex.pos == posKeiyoushi) {
      lex.carrier = {soreId, gaId};
      lex.carrierLabel = "それ+が";
    } else if (lex.pos == posHanteishi) {
      lex.carrier = {soreId};
      lex.carrierLabel = "それ";
    } else if (lex.pos == posSetsubiji || lex.pos == posJodoushi) {
      lex.carrier = {tabeId};
      lex.carrierLabel = "たべ";
    } else {
      lex.carrier = {soreId, gaId};
      lex.carrierLabel = "それ+が";
      lex.otherCarrier = true;
      ++otherPosCounts[lex.pos];
    }

    jime::RnnState state = bos;
    for (uint32_t cid : lex.carrier) {
      jime::RnnStepInput cin;
      cin.rnnId = dictionary.at(cid).rnnId;
      const auto creading = dictionary.reading(cid);
      cin.numCodepoints = static_cast<uint32_t>(
          jime::normalize(
              std::string_view(creading.data(), creading.size()))
              .size());
      state = rnn.step(state, cin).state;
    }

    const auto& m = dictionary.at(lex.kihonId);
    jime::RnnStepInput in;
    in.rnnId = m.rnnId;
    const auto kreading = dictionary.reading(lex.kihonId);
    in.numCodepoints = static_cast<uint32_t>(
        jime::normalize(std::string_view(kreading.data(), kreading.size()))
            .size());
    lex.credit = rnn.step(state, in).score;
    lex.ranked = true;
    rankedIndices.push_back(idx);
  }

  std::sort(rankedIndices.begin(), rankedIndices.end(),
            [&](uint32_t a, uint32_t b) {
              const Lexeme& la = lexemes[a];
              const Lexeme& lb = lexemes[b];
              if (la.credit != lb.credit) return la.credit > lb.credit;
              if (la.kihonId != lb.kihonId) return la.kihonId < lb.kihonId;
              if (la.baseform != lb.baseform) return la.baseform < lb.baseform;
              if (la.pos != lb.pos) return la.pos < lb.pos;
              return la.subpos < lb.subpos;
            });

  for (size_t i = 0; i < rankedIndices.size(); ++i) {
    lexemes[rankedIndices[i]].position = static_cast<int>(i) + 1;
  }

  auto conjTypeNamesOf = [&](const Lexeme& lex) {
    std::set<uint32_t> ids;
    for (uint32_t rid : lex.records) ids.insert(dictionary.at(rid).conjType);
    std::string out;
    bool first = true;
    for (uint32_t id : ids) {
      if (!first) out += ",";
      first = false;
      out += std::to_string(id);
      out += "/";
      out += (id == 0 ? "(none)" : idName(id, conjTypeName));
    }
    return out;
  };

  auto carrierString = [&](const Lexeme& lex) {
    std::string out;
    for (size_t i = 0; i < lex.carrier.size(); ++i) {
      if (i != 0) out += "+";
      const uint32_t cid = lex.carrier[i];
      out += sp2s(dictionary.surface(cid));
      out += "(";
      out += std::to_string(cid);
      out += ")";
    }
    return out;
  };

  auto posNameOf = [&](const Lexeme& lex) {
    return fieldString(holder, "pos", dictionary.at(lex.firstRecord).posPtr);
  };
  auto subposNameOf = [&](const Lexeme& lex) {
    return fieldString(holder, "subpos",
                       dictionary.at(lex.firstRecord).subposPtr);
  };

  std::printf("MODEL %s\n", model.c_str());
  std::printf("DICTIONARY_RECORDS %zu\n", dictionary.size());
  std::printf("CONJ_SOURCE third_party/jumanpp/src/jumandic/shared/"
              "jumandic_ids.cc (conjInfo, id1=conjType, id2=conjForm)\n");
  std::printf("STOCK_WEIGHTS nceBias=%.17g unkConstantTerm=%.17g "
              "unkLengthPenalty=%.17g rnnWeight=%.17g\n",
              5.62844432562, -3.4748115191, -2.92994951022, 0.0176f);
  std::printf("CREDIT_DEF RnnScorer chain from BOS through the POS carrier "
              "then the 基本形 record (conjForm id 2); credit = last step; "
              "stock weights; numCodepoints = normalized reading length\n");
  std::printf("TIEBREAK credit desc, then 基本形 record id asc, then "
              "baseform, pos, subpos asc\n");
  std::printf("LEXEMES total=%zu conjugatable=%zu ranked=%zu "
              "not_conjugatable=%llu skipped_no_kihon=%llu "
              "ambiguous_kihon=%llu\n",
              lexemes.size(), lexemes.size() - notConjugatable,
              rankedIndices.size(),
              static_cast<unsigned long long>(notConjugatable),
              static_cast<unsigned long long>(skippedNoKihon),
              static_cast<unsigned long long>(ambiguousKihon));
  std::printf("RANKED_TOTAL %zu\n", rankedIndices.size());
  std::printf("SKIPPED_NO_KIHON %llu\n",
              static_cast<unsigned long long>(skippedNoKihon));
  std::printf("\n");

  auto printCarrierRecord = [&](const char* name, uint32_t id) {
    const auto& m = dictionary.at(id);
    std::printf("  %s id=%u surface=%s reading=%s pos=%u/%s subpos=%u/%s\n",
                name, id, sp2s(dictionary.surface(id)).c_str(),
                sp2s(dictionary.reading(id)).c_str(), m.pos,
                fieldString(holder, "pos", m.posPtr).c_str(), m.subpos,
                fieldString(holder, "subpos", m.subposPtr).c_str());
  };
  std::printf("CARRIER_RESOLUTION\n");
  std::printf("  pos_doushi=%u/%s\n", posDoushi,
              posNameById(posDoushi).c_str());
  std::printf("  pos_keiyoushi=%u/%s\n", posKeiyoushi,
              posNameById(posKeiyoushi).c_str());
  std::printf("  pos_hanteishi=%u/%s\n", posHanteishi,
              posNameById(posHanteishi).c_str());
  std::printf("  pos_setsubiji=%u/%s\n", posSetsubiji,
              posNameById(posSetsubiji).c_str());
  std::printf("  pos_jodoushi=%u/%s\n", posJodoushi,
              posNameById(posJodoushi).c_str());
  std::printf("  pos_shijishi=%u/%s\n", posShijishi,
              posNameById(posShijishi).c_str());
  std::printf("  pos_joshi=%u/%s\n", posJoshi,
              posNameById(posJoshi).c_str());
  printCarrierRecord("sore", soreId);
  printCarrierRecord("ga", gaId);
  printCarrierRecord("tabe", tabeId);
  std::printf("CARRIER_MAPPING\n");
  std::printf("  pos=%u/%s carrier=それ+が\n", posDoushi,
              posNameById(posDoushi).c_str());
  std::printf("  pos=%u/%s carrier=それ+が\n", posKeiyoushi,
              posNameById(posKeiyoushi).c_str());
  std::printf("  pos=%u/%s carrier=それ\n", posHanteishi,
              posNameById(posHanteishi).c_str());
  std::printf("  pos=%u/%s carrier=たべ\n", posSetsubiji,
              posNameById(posSetsubiji).c_str());
  std::printf("  pos=%u/%s carrier=たべ\n", posJodoushi,
              posNameById(posJodoushi).c_str());
  std::printf("  other_pos_count=%zu\n", otherPosCounts.size());
  for (const auto& kv : otherPosCounts) {
    std::printf("  OTHER_POS pos=%u/%s n=%llu carrier=それ+が\n", kv.first,
                posNameById(kv.first).c_str(),
                static_cast<unsigned long long>(kv.second));
  }
  std::printf("\n");

  std::printf("TOP%d\n", 100);
  const size_t topN = std::min<size_t>(100, rankedIndices.size());
  for (size_t i = 0; i < topN; ++i) {
    const Lexeme& lex = lexemes[rankedIndices[i]];
    std::printf("RANK %zu baseform=%s pos=%u subpos=%u posName=%s "
                "subposName=%s conjTypes=%s kihonId=%u credit=%.9f "
                "records=%zu carrier=%s other=%d\n",
                i + 1, lex.baseform.c_str(), lex.pos, lex.subpos,
                posNameOf(lex).c_str(), subposNameOf(lex).c_str(),
                conjTypeNamesOf(lex).c_str(), lex.kihonId, lex.credit,
                lex.records.size(), carrierString(lex).c_str(),
                lex.otherCarrier ? 1 : 0);
  }
  std::printf("\n");

  std::printf("BOUNDARY\n");
  auto printBoundaryRank = [&](size_t pos) {
    if (pos == 0 || pos > rankedIndices.size()) return;
    const Lexeme& lex = lexemes[rankedIndices[pos - 1]];
    std::printf("RANK %zu baseform=%s pos=%u subpos=%u posName=%s "
                "subposName=%s conjTypes=%s kihonId=%u credit=%.9f "
                "records=%zu carrier=%s other=%d\n",
                pos, lex.baseform.c_str(), lex.pos, lex.subpos,
                posNameOf(lex).c_str(), subposNameOf(lex).c_str(),
                conjTypeNamesOf(lex).c_str(), lex.kihonId, lex.credit,
                lex.records.size(), carrierString(lex).c_str(),
                lex.otherCarrier ? 1 : 0);
  };
  printBoundaryRank(100);
  printBoundaryRank(101);

  auto printTieGroup = [&](float credit) {
    std::printf("TIE_GROUP credit=%.9f members=", credit);
    bool first = true;
    for (const Lexeme& lex : lexemes) {
      if (!lex.ranked) continue;
      if (lex.credit != credit) continue;
      std::printf("%s%u", first ? "" : ",", static_cast<uint32_t>(lex.position));
      first = false;
    }
    std::printf("\n");
    for (const Lexeme& lex : lexemes) {
      if (!lex.ranked) continue;
      if (lex.credit != credit) continue;
      std::printf("  TIE_RANK %d baseform=%s pos=%u subpos=%u posName=%s "
                  "subposName=%s kihonId=%u credit=%.9f records=%zu "
                  "carrier=%s other=%d\n",
                  lex.position, lex.baseform.c_str(), lex.pos, lex.subpos,
                  posNameOf(lex).c_str(), subposNameOf(lex).c_str(),
                  lex.kihonId, lex.credit, lex.records.size(),
                  carrierString(lex).c_str(), lex.otherCarrier ? 1 : 0);
    }
  };
  if (!rankedIndices.empty()) {
    const float c100 =
        rankedIndices.size() >= 100 ? lexemes[rankedIndices[99]].credit
                                    : lexemes[rankedIndices.back()].credit;
    const float c101 =
        rankedIndices.size() >= 101 ? lexemes[rankedIndices[100]].credit
                                    : NAN;
    printTieGroup(c100);
    if (std::isfinite(c101) && c101 != c100) printTieGroup(c101);
  }
  std::printf("\n");

  const std::vector<SanityItem> sanity = {
      {"する", "する", -1, -1},
      {"ある", "ある", -1, -1},
      {"いる (動詞)", "いる", 2, -1},
      {"なる", "なる", -1, -1},
      {"行く", "行く", -1, -1},
      {"来る", "来る", -1, -1},
      {"見る", "見る", -1, -1},
      {"言う", "言う", -1, -1},
      {"ない (接尾辞)", "ない", 14, 5},
      {"れる", "れる", -1, -1},
      {"られる", "られる", -1, -1},
      {"ます", "ます", -1, -1},
      {"た", "た", -1, -1},
      {"だ", "だ", -1, -1},
      {"そう", "そう", -1, -1},
      {"しまう", "しまう", -1, -1},
      {"おく", "おく", -1, -1},
      {"みる", "みる", -1, -1},
      {"くれる", "くれる", -1, -1},
      {"あげる", "あげる", -1, -1},
  };

  std::printf("SANITY\n");
  for (const SanityItem& item : sanity) {
    std::printf("ITEM label=%s baseform=%s\n", item.label,
                item.baseform.c_str());
    bool found = false;
    for (const Lexeme& lex : lexemes) {
      if (lex.baseform != item.baseform) continue;
      if (item.pos >= 0 && lex.pos != static_cast<uint32_t>(item.pos)) continue;
      if (item.subpos >= 0 &&
          lex.subpos != static_cast<uint32_t>(item.subpos))
        continue;
      found = true;
      const char* status = "not_conjugatable";
      if (lex.ranked) {
        status = "ranked";
      } else if (lex.skippedNoKihon) {
        status = "skipped_no_kihon";
      } else if (lex.conjugatable) {
        status = "conjugatable_unranked";
      }
      std::printf("  LEX baseform=%s pos=%u subpos=%u posName=%s "
                  "subposName=%s conjTypes=%s records=%zu kihonIds=",
                  lex.baseform.c_str(), lex.pos, lex.subpos,
                  posNameOf(lex).c_str(), subposNameOf(lex).c_str(),
                  conjTypeNamesOf(lex).c_str(), lex.records.size());
      for (size_t k = 0; k < lex.kihon.size(); ++k) {
        std::printf("%s%u", k == 0 ? "" : ",", lex.kihon[k]);
      }
      if (lex.ranked) {
        std::printf(" credit=%.9f rank=%d status=%s carrier=%s other=%d\n",
                    lex.credit, lex.position, status,
                    carrierString(lex).c_str(),
                    lex.otherCarrier ? 1 : 0);
      } else {
        std::printf(" credit=absent rank=absent status=%s carrier=absent "
                    "other=0\n",
                    status);
      }
    }
    if (!found) {
      std::printf("  ABSENT\n");
    }
  }
  std::printf("\n");

  std::printf("INVENTORY\n");
  for (size_t i = 0; i < topN; ++i) {
    const Lexeme& lex = lexemes[rankedIndices[i]];
    std::printf("LEXEME rank=%zu baseform=%s pos=%u subpos=%u posName=%s "
                "subposName=%s conjTypes=%s kihonId=%u credit=%.9f "
                "records=%zu carrier=%s other=%d\n",
                i + 1, lex.baseform.c_str(), lex.pos, lex.subpos,
                posNameOf(lex).c_str(), subposNameOf(lex).c_str(),
                conjTypeNamesOf(lex).c_str(), lex.kihonId, lex.credit,
                lex.records.size(), carrierString(lex).c_str(),
                lex.otherCarrier ? 1 : 0);
    for (uint32_t rid : lex.records) {
      const auto& m = dictionary.at(rid);
      std::printf("  REC id=%u surface=%s reading=%s conjType=%u/%s "
                  "conjForm=%u/%s rnnId=%u\n",
                  rid, sp2s(dictionary.surface(rid)).c_str(),
                  sp2s(dictionary.reading(rid)).c_str(), m.conjType,
                  idName(m.conjType, conjTypeName).c_str(), m.conjForm,
                  formName(m.conjType, m.conjForm, conjFormName).c_str(),
                  m.rnnId);
    }
  }
  std::printf("\n");
  return 0;
}
