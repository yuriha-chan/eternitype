// probe_illegit_table: build the closed-set illegit conjugation table for the
// 100 lexemes of INVESTIGATE-top100.md §2.
//
// Read-only measurement. The top-100 set and its credit ranks are recomputed
// with the same carrier/RNN definition as probe_top100.cpp; every record of
// each selected lexeme is then enumerated through MorphemeDictionary and
// classified with the S1..S4 rules plus the bound-lexeme host table.
//
// Build/run recipe is the standalone jpp recipe used by probe_top100.cpp.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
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
  uint32_t kihonId = 0;
  std::vector<uint32_t> carrier;
  std::string carrierLabel;
  float credit = 0.0f;
  int position = -1;
};

struct License {
  std::string bigram;
  std::string verdict;
};

struct Row {
  long long id = -1;
  std::string surface;
  std::string reading;
  uint32_t conjFormId = 0;
  std::string conjFormName;
  uint32_t rnnId = 0;
  std::string verdict = "legit";
  std::vector<License> licenses;
  std::string rule = "legit";
  std::vector<std::string> hostClasses;
};

struct LexOut {
  int rank = 0;
  std::string baseform;
  std::string posName;
  std::string subposName;
  std::string conjTypes;
  std::vector<Row> records;
  std::vector<std::string> hostClasses;
};

static std::string jsonEscape(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 8);
  for (unsigned char c : s) {
    switch (c) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
        break;
    }
  }
  return out;
}

static std::string jsonStr(const std::string& s) {
  return "\"" + jsonEscape(s) + "\"";
}

static bool isBungoCellName(const std::string& name) {
  // S2 covers the 文語 cells. POS-specific spellings (ダ列文語基本形,
  // ダ列文語連体形, ダ列文語条件形, 文語条件形, 文語音便条件形) are the
  // same literary cells for 判定詞/ナ形容詞/ぬ型, so match on the 文語 mark.
  return name.find("文語") != std::string::npos;
}

static bool isNonStemSurfaceCell(const std::string& name) {
  if (name == "未然形") return true;
  if (name == "基本形") return true;
  if (name.find("連用形") != std::string::npos) return true;
  return false;
}

static std::string licenseJson(const std::vector<License>& ls) {
  std::string out = "[";
  for (size_t i = 0; i < ls.size(); ++i) {
    if (i != 0) out += ",";
    out += "{\"bigram\":";
    out += jsonStr(ls[i].bigram);
    out += ",\"verdict\":";
    out += jsonStr(ls[i].verdict);
    out += "}";
  }
  out += "]";
  return out;
}

static std::string stringArrayJson(const std::vector<std::string>& vs) {
  std::string out = "[";
  for (size_t i = 0; i < vs.size(); ++i) {
    if (i != 0) out += ",";
    out += jsonStr(vs[i]);
  }
  out += "]";
  return out;
}

int main(int argc, char** argv) {
  const std::string model =
      argc > 1 ? argv[1] : "third_party/jumanpp/model/jumandic.jppmdl";
  const std::string jsonPath = argc > 2 ? argv[2] : "";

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

  std::vector<uint32_t> rankedIndices;
  rankedIndices.reserve(lexemes.size());
  jime::RnnState bos = rnn.initialState();
  for (uint32_t idx = 0; idx < lexemes.size(); ++idx) {
    Lexeme& lex = lexemes[idx];
    if (!lex.conjugatable || lex.kihon.empty()) continue;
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

  auto posNameOf = [&](const Lexeme& lex) {
    return fieldString(holder, "pos", dictionary.at(lex.firstRecord).posPtr);
  };
  auto subposNameOf = [&](const Lexeme& lex) {
    std::string name = fieldString(
        holder, "subpos", dictionary.at(lex.firstRecord).subposPtr);
    if (name.empty()) name = "—";
    return name;
  };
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

  const std::map<std::string, std::vector<std::string>> hostTable = {
      {"れる", {"未然形 of 子音動詞", "サ変未然形"}},
      {"られる", {"未然形 of 母音動詞", "カ変未然形", "サ変未然形"}},
      {"ます", {"連用形 of any verb"}},
      {"ない", {"未然形 of any verb", "形容詞連用形"}},
      {"たい", {"連用形 of any verb"}},
      {"やすい", {"連用形 of any verb"}},
      {"にくい", {"連用形 of any verb"}},
      {"しまう", {"連用形テ形 of any verb"}},
      {"おく", {"連用形テ形 of any verb"}},
      {"みる", {"連用形テ形 of any verb"}},
      {"くれる", {"連用形テ形 of any verb"}},
      {"あげる", {"連用形テ形 of any verb"}},
      {"もらう", {"連用形テ形 of any verb"}},
      {"いただく", {"連用形テ形 of any verb"}},
      {"くださる", {"連用形テ形 of any verb"}},
      {"そう", {"連用形 of any verb", "形容詞語幹", "ナ形容詞語幹"}},
      {"だ", {"noun", "ナ形容詞語幹", "副詞"}},
      {"べし", {"終止形 of any verb", "形容詞基本形"}},
      {"う", {"未然形 of any verb"}},
      {"よう", {"未然形 of any verb"}},
      {"まい", {"未然形 of any verb"}},
      {"らしい", {"基本形 of any verb/adjective", "noun"}},
      {"みたい", {"基本形 of any verb/adjective", "noun"}},
      {"ようだ", {"基本形 of any verb/adjective", "noun"}},
      {"いる", {"テ形 of any verb"}},
      {"のだ", {"連体形 of any verb/adjective", "noun"}},
      {"いく", {"テ形 of any verb"}},
      {"させる", {"未然形 of 母音動詞", "サ変未然形"}},
      {"すぎる", {"連用形 of any verb", "形容詞語幹", "ナ形容詞語幹"}},
      {"おる", {"テ形 of any verb"}},
      {"ぬ", {"未然形 of any verb"}},
      {"ばかりだ", {"タ形 of any verb", "連体形 of any verb/adjective", "noun"}},
      {"くる", {"テ形 of any verb"}},
      {"もらえる", {"テ形 of any verb"}},
      {"べきだ", {"基本形 of any verb", "サ変未然形"}},
      {"だろう", {"基本形 of any verb/adjective", "noun"}},
      {"す", {"連用形 of any verb"}},
      {"する", {"連用形 of any verb"}},
      {"なる", {"連用形 of any verb"}},
      {"ある", {"連用形 of any verb"}},
      {"る", {"未然形 of 子音動詞"}},
      {"える", {"未然形 of 子音動詞"}},
  };

  const size_t topN = std::min<size_t>(100, rankedIndices.size());
  std::vector<LexOut> outputs;
  outputs.reserve(topN);

  size_t totalRecords = 0;
  std::map<std::string, size_t> verdictCounts = {
      {"legit", 0}, {"discouraged", 0}, {"suppressed", 0}, {"illegit", 0}};
  std::vector<std::pair<std::string, std::string>> stemShared;  // baseform,surface
  std::vector<std::string> unresolvedHosts;

  for (size_t i = 0; i < topN; ++i) {
    const Lexeme& lex = lexemes[rankedIndices[i]];
    LexOut out;
    out.rank = static_cast<int>(i) + 1;
    out.baseform = lex.baseform;
    out.posName = posNameOf(lex);
    out.subposName = subposNameOf(lex);
    out.conjTypes = conjTypeNamesOf(lex);

    const bool bound = lex.pos == posSetsubiji || lex.pos == posJodoushi ||
                       lex.pos == posHanteishi;
    bool isNaAdj = false;
    {
      const std::string t = out.conjTypes;
      if (t.find("ナ形容詞") != std::string::npos ||
          t.find("ナノ形容詞") != std::string::npos) {
        isNaAdj = true;
      }
    }

    std::set<std::string> nonStemSurfaces;
    for (uint32_t rid : lex.records) {
      const auto& m = dictionary.at(rid);
      const std::string cf =
          formName(m.conjType, m.conjForm, conjFormName);
      if (isNonStemSurfaceCell(cf)) {
        nonStemSurfaces.insert(sp2s(dictionary.surface(rid)));
      }
    }

    for (uint32_t rid : lex.records) {
      const auto& m = dictionary.at(rid);
      Row row;
      row.id = static_cast<long long>(rid);
      row.surface = sp2s(dictionary.surface(rid));
      row.reading = sp2s(dictionary.reading(rid));
      row.conjFormId = m.conjForm;
      row.conjFormName = formName(m.conjType, m.conjForm, conjFormName);
      row.rnnId = m.rnnId;

      if (m.conjForm == 1) {
        if (nonStemSurfaces.count(row.surface) != 0) {
          row.verdict = "legit";
          row.rule = "stem_shared_surface";
          stemShared.emplace_back(lex.baseform, row.surface);
        } else if (lex.pos == posKeiyoushi) {
          row.verdict = "illegit";
          row.rule = "stem_adjective";
          row.licenses.push_back({"さ", "legit"});
          row.licenses.push_back({"そう", "legit"});
          row.licenses.push_back({"すぎる", "legit"});
          if (isNaAdj) {
            row.licenses.push_back({"だ", "legit"});
            row.licenses.push_back({"な", "legit"});
            row.licenses.push_back({"に", "legit"});
          }
        } else if (lex.baseform == "ない" && lex.pos == posSetsubiji) {
          row.verdict = "illegit";
          row.rule = "stem_nai";
          row.licenses.push_back({"さ", "legit"});
          row.licenses.push_back({"そう", "legit"});
          row.licenses.push_back({"すぎる", "legit"});
          row.licenses.push_back({"かろ", "legit"});
          row.licenses.push_back({"かっ", "legit"});
        } else {
          row.verdict = "illegit";
          row.rule = "stem";
        }
      } else if (isBungoCellName(row.conjFormName)) {
        if (lex.baseform == "ない" && lex.pos == posSetsubiji &&
            row.conjFormName == "文語連用形" && row.surface == "なう") {
          row.verdict = "illegit";
          row.rule = "bungo_nai_renyou";
          row.licenses.push_back({"て", "suppressed"});
        } else {
          row.verdict = "suppressed";
          row.rule = "bungo";
        }
      } else if (row.conjFormName == "エ基本形") {
        row.verdict = "discouraged";
        row.rule = "e_kihon";
      } else {
        row.verdict = "legit";
        row.rule = "legit";
      }
      ++verdictCounts[row.verdict];
      ++totalRecords;
      out.records.push_back(std::move(row));
    }

    if (bound) {
      auto it = hostTable.find(lex.baseform);
      Row host;
      host.id = -1;
      host.surface = lex.baseform;
      host.reading = sp2s(dictionary.reading(lex.kihonId));
      host.conjFormId = 0;
      host.conjFormName = "(host)";
      host.rnnId = 0;
      host.verdict = "illegit";
      host.rule = "host_restriction";
      if (it != hostTable.end()) {
        host.hostClasses = it->second;
      } else {
        host.hostClasses = {"unresolved"};
        unresolvedHosts.push_back(lex.baseform);
      }
      out.hostClasses = host.hostClasses;
      out.records.push_back(std::move(host));
    }

    outputs.push_back(std::move(out));
  }

  std::printf("MODEL %s\n", model.c_str());
  std::printf("DICTIONARY_RECORDS %zu\n", dictionary.size());
  std::printf("TOP_LEXEMES %zu\n", outputs.size());
  std::printf("TOTAL_RECORDS %zu\n", totalRecords);
  std::printf("VERDICTS legit=%zu discouraged=%zu suppressed=%zu illegit=%zu\n",
              verdictCounts["legit"], verdictCounts["discouraged"],
              verdictCounts["suppressed"], verdictCounts["illegit"]);
  std::printf("UNRESOLVED_HOSTS %zu\n", unresolvedHosts.size());
  for (const auto& b : unresolvedHosts) {
    std::printf("  UNRESOLVED %s\n", b.c_str());
  }
  std::printf("STEM_SHARED %zu\n", stemShared.size());
  for (const auto& kv : stemShared) {
    std::printf("  STEM_SHARED lexeme=%s surface=%s\n", kv.first.c_str(),
                kv.second.c_str());
  }

  if (!jsonPath.empty()) {
    std::ofstream os(jsonPath, std::ios::binary);
    if (!os) {
      std::fprintf(stderr, "cannot open %s\n", jsonPath.c_str());
      return 2;
    }
    os << "{\n";
    os << "  \"schema\": \"eternitype.illegit.v1\",\n";
    os << "  \"model\": " << jsonStr(model) << ",\n";
    os << "  \"lexemes\": [\n";
    for (size_t li = 0; li < outputs.size(); ++li) {
      const LexOut& lo = outputs[li];
      os << "    {\n";
      os << "      \"baseform\": " << jsonStr(lo.baseform) << ",\n";
      os << "      \"pos\": " << jsonStr(lo.posName) << ",\n";
      os << "      \"subpos\": " << jsonStr(lo.subposName) << ",\n";
      os << "      \"conjType\": " << jsonStr(lo.conjTypes) << ",\n";
      os << "      \"credit_rank\": " << lo.rank << ",\n";
      os << "      \"records\": [\n";
      for (size_t ri = 0; ri < lo.records.size(); ++ri) {
        const Row& r = lo.records[ri];
        os << "        {\"id\": " << r.id;
        os << ", \"surface\": " << jsonStr(r.surface);
        os << ", \"reading\": " << jsonStr(r.reading);
        os << ", \"conjForm_id\": " << r.conjFormId;
        os << ", \"conjForm_name\": " << jsonStr(r.conjFormName);
        os << ", \"rnnId\": " << r.rnnId;
        os << ", \"verdict\": " << jsonStr(r.verdict);
        os << ", \"licenses\": " << licenseJson(r.licenses);
        os << ", \"rule\": " << jsonStr(r.rule);
        if (!r.hostClasses.empty()) {
          os << ", \"host_classes\": " << stringArrayJson(r.hostClasses);
        }
        os << "}";
        if (ri + 1 != lo.records.size()) os << ",";
        os << "\n";
      }
      os << "      ],\n";
      os << "      \"host_classes\": " << stringArrayJson(lo.hostClasses)
         << "\n";
      os << "    }";
      if (li + 1 != outputs.size()) os << ",";
      os << "\n";
    }
    os << "  ],\n";
    os << "  \"counts\": {\"lexemes\": " << outputs.size()
       << ", \"records\": " << totalRecords
       << ", \"legit\": " << verdictCounts["legit"]
       << ", \"discouraged\": " << verdictCounts["discouraged"]
       << ", \"suppressed\": " << verdictCounts["suppressed"]
       << ", \"illegit\": " << verdictCounts["illegit"]
       << ", \"unresolved_hosts\": " << unresolvedHosts.size() << "}\n";
    os << "}\n";
  }
  return 0;
}
