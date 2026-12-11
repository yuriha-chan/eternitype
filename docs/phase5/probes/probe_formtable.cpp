// probe_formtable: complete conjugation tables for four jumandic families.
// Read-only measurement for INVESTIGATE-formtable.md.
//
// For every dictionary record of each family the probe selects one analysis:
//   natural  - a stock JumanppExec top-1 parse of a candidate sentence, or an
//              engine (ConversionEngine) candidate, that contains the record.
//   forced   - only when no natural analysis contains it: [prev, target, next]
//              with prev/next fixed per family.
// It then reports the RNN step chain (BOS -> nodes) and the per-connection
// linear steps of the same fixed id chain.
//
// It also reports the engine's own candidates for two inputs, and six
// hand-built illegit chains.
//
// Build: standalone probe recipe (jpp .a group under build/eternitype) plus
// the engine sources (engine/decoder/constraint/reading-index).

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

#include "core/analysis/analysis_result.h"
#include "core/analysis/analyzer_impl.h"
#include "core/core_types.h"
#include "core/dic/dictionary.h"
#include "core/dic/field_reader.h"
#include "core/env.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumandic_ids.h"
#include "jumandic/shared/jumanpp_args.h"

#include "eternitype/engine.h"
#include "eternitype/linear_scorer.h"
#include "eternitype/morphemes.h"
#include "eternitype/normalize.h"
#include "eternitype/rnn_scorer.h"

namespace core = jumanpp::core;
namespace dic = jumanpp::core::dic;
namespace jime = eternitype;
namespace jana = jumanpp::core::analysis;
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

struct Rec {
  uint32_t id = 0;
  std::string surface;
  std::string reading;
  std::string baseform;
  uint32_t pos = 0;
  uint32_t subpos = 0;
  uint32_t conjType = 0;
  uint32_t conjForm = 0;
  uint32_t rnnId = 0;
  std::string posName;
  std::string subposName;
};

struct Node {
  int32_t raw = 0;
  uint32_t id = 0;
  std::string surface;
  std::string reading;
  std::string baseform;
  uint32_t pos = 0;
  uint32_t subpos = 0;
  uint32_t conjType = 0;
  uint32_t conjForm = 0;
  uint32_t rnnId = 0;
  bool synthetic = false;
  bool hasStock = false;
  float stockScore = 0.0f;
};

struct Chain {
  std::string source;   // stock | engine | forced
  std::string input;    // candidate sentence / engine input / "(forced)"
  std::string detail;   // e.g. engine candidate number
  int originFamily = -1;  // family whose frame produced this stock chain
  std::vector<Node> nodes;
};

struct Scores {
  std::vector<float> rnnSteps;
  float rnnSum = 0.0f;
  bool linearOk = false;
  std::vector<float> linSteps;  // k+1, last is EOS
  float linTotal = 0.0f;
};

struct Family {
  const char* label;
  std::string baseform;
  uint32_t pos;
  uint32_t subpos;
  std::vector<Rec> records;
  uint32_t carrierPrev = 0;
  uint32_t carrierNext = 0;
  std::vector<std::string> frames;
};

static Node nodeFromDict(const jime::MorphemeDictionary& d, uint32_t id) {
  const auto& m = d.at(id);
  Node n;
  n.id = id;
  n.surface = sp2s(d.surface(id));
  n.reading = sp2s(d.reading(id));
  n.baseform = sp2s(d.baseform(id));
  n.pos = m.pos;
  n.subpos = m.subpos;
  n.conjType = m.conjType;
  n.conjForm = m.conjForm;
  n.rnnId = m.rnnId;
  return n;
}

static bool collectStock(jumanpp::jumandic::JumanppExec& exec,
                         const jime::MorphemeDictionary& d,
                         const std::unordered_map<int32_t, uint32_t>& rawToId,
                         const std::string& input, Chain* out) {
  auto st = exec.analyze(input);
  if (!st.isOk()) return false;
  auto* analyzer = exec.analyzerPtr();
  const auto* lat = analyzer->impl()->lattice();
  const jumanpp::u32 nbnd = lat->createdBoundaryCount();
  if (nbnd <= 3) return false;

  jana::AnalysisResult ar;
  if (!ar.reset(*analyzer)) return false;
  jana::AnalysisPath path;
  if (!ar.fillTop1(&path)) return false;

  out->source = "stock";
  out->input = input;
  out->nodes.clear();

  jana::ConnectionPtr c;
  while (path.nextBoundary()) {
    while (path.nextNode(&c)) {
      auto* bnd = lat->boundary(c.boundary);
      jumanpp::core::NodeInfo info =
          bnd->starts()->nodeInfo().at(size_t(c.right));
      const int32_t raw = info.entryPtr().rawValue();
      auto it = rawToId.find(raw);
      if (it == rawToId.end()) return false;

      Node n = nodeFromDict(d, it->second);
      n.raw = raw;
      n.hasStock = true;
      n.stockScore = bnd->scores()->forPtr(c).at(0);
      out->nodes.push_back(std::move(n));
    }
  }
  return !out->nodes.empty();
}

static bool scoreChain(const jime::RnnScorer& rnn,
                       const jime::LinearScorer& linear,
                       const Chain& c, Scores* out) {
  out->rnnSteps.clear();
  out->linSteps.clear();
  out->rnnSum = 0.0f;
  out->linTotal = 0.0f;
  out->linearOk = false;

  jime::RnnState state = rnn.initialState();
  bool anySynthetic = false;
  for (const Node& n : c.nodes) {
    if (n.synthetic) anySynthetic = true;
    jime::RnnStepInput in;
    in.rnnId = n.rnnId;
    const size_t cps = jime::normalize(
                           std::string_view(n.reading.data(), n.reading.size()))
                           .size();
    in.numCodepoints = static_cast<uint32_t>(cps);
    jime::RnnStepResult r = rnn.step(state, in);
    out->rnnSteps.push_back(r.score);
    out->rnnSum += r.score;
    state = r.state;
  }

  if (anySynthetic) return false;

  std::vector<jime::MorphemeId> ids;
  ids.reserve(c.nodes.size());
  std::string surface;
  for (const Node& n : c.nodes) {
    ids.push_back(n.id);
    surface += n.surface;
  }
  jime::LinearScores ls;
  if (!linear.scoreSequence(StringPiece{surface}, ids, &ls)) return false;
  out->linearOk = true;
  out->linSteps = ls.steps;
  out->linTotal = ls.total;
  return true;
}

static void printFloat(const char* label, float v) {
  if (std::isfinite(v)) {
    std::printf(" %s=%.6f", label, v);
  } else {
    std::printf(" %s=NA", label);
  }
}

static std::string chainMarked(const Chain& c, int target) {
  std::string s;
  for (size_t i = 0; i < c.nodes.size(); ++i) {
    if (i != 0) s += " | ";
    if (static_cast<int>(i) == target) s += "[";
    s += c.nodes[i].surface;
    s += "(id=";
    s += std::to_string(c.nodes[i].id);
    s += ")";
    if (static_cast<int>(i) == target) s += "]";
  }
  return s;
}

static std::string chainIds(const Chain& c, int target) {
  std::string s;
  for (size_t i = 0; i < c.nodes.size(); ++i) {
    if (i != 0) s += " ";
    if (static_cast<int>(i) == target) s += "*";
    s += std::to_string(c.nodes[i].id);
  }
  return s;
}

static uint32_t findFirst(const jime::MorphemeDictionary& d,
                          const std::string& surface,
                          const std::string& reading, uint32_t pos,
                          uint32_t subpos, uint32_t conjForm) {
  for (size_t i = 0; i < d.size(); ++i) {
    const auto& m = d.at(i);
    if (sp2s(d.surface(i)) != surface) continue;
    if (sp2s(d.reading(i)) != reading) continue;
    if (m.pos != pos) continue;
    if (subpos != UINT32_MAX && m.subpos != subpos) continue;
    if (conjForm != UINT32_MAX && m.conjForm != conjForm) continue;
    return static_cast<uint32_t>(i);
  }
  return UINT32_MAX;
}

static void printScores(const Scores& s, int target) {
  const bool hasPrev = target > 0;
  const bool hasNextRnn = static_cast<size_t>(target + 1) < s.rnnSteps.size();
  const float rnnTarget = s.rnnSteps.at(target);
  printFloat("rnn_target", rnnTarget);
  if (hasPrev) {
    printFloat("rnn_prev", s.rnnSteps.at(target - 1));
  } else {
    std::printf(" rnn_prev=BOS");
  }
  if (hasNextRnn) {
    printFloat("rnn_next", s.rnnSteps.at(target + 1));
  } else {
    std::printf(" rnn_next=EOS");
  }
  printFloat("rnn_sum", s.rnnSum);
  std::printf("\n");
  if (!s.linearOk) {
    std::printf("  LIN linear=NA (synthetic id or rejected surface)\n");
    return;
  }
  const float linTarget = s.linSteps.at(target);
  printFloat("lin_target", linTarget);
  if (hasPrev) {
    printFloat("lin_prev", s.linSteps.at(target - 1));
  } else {
    std::printf(" lin_prev=BOS");
  }
  if (static_cast<size_t>(target + 1) < s.linSteps.size()) {
    const bool isEos =
        static_cast<size_t>(target + 1) == s.linSteps.size() - 1;
    if (isEos) {
      printFloat("lin_next_EOS", s.linSteps.at(target + 1));
    } else {
      printFloat("lin_next", s.linSteps.at(target + 1));
    }
  } else {
    std::printf(" lin_next=NA");
  }
  printFloat("lin_total", s.linTotal);
  std::printf(" lin_steps_n=%zu\n", s.linSteps.size());
}

int main(int argc, char** argv) {
  const std::string model =
      argc > 1 ? argv[1] : "third_party/jumanpp/model/jumandic.jppmdl";
  const std::string cache = argc > 2 ? argv[2] : "";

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

  jumanpp::jumandic::JumanppConf conf;
  conf.modelFile = model;
  conf.rnnConfig.nceBias = 5.62844432562f;
  conf.rnnConfig.unkConstantTerm = -3.4748115191f;
  conf.rnnConfig.unkLengthPenalty = -2.92994951022f;
  conf.rnnConfig.perceptronWeight = 1.0f;
  conf.rnnConfig.rnnWeight = 0.0176f;
  jumanpp::jumandic::JumanppExec exec;
  if (!exec.init(conf).isOk()) {
    std::fprintf(stderr, "JumanppExec init FAILED\n");
    return 2;
  }

  std::unordered_map<int32_t, uint32_t> rawToId;
  rawToId.reserve(dictionary.size());
  for (size_t i = 0; i < dictionary.size(); ++i) {
    rawToId.emplace(dictionary.at(i).entryPtrRaw, static_cast<uint32_t>(i));
  }

  jime::ModelConfig engineCfg;
  engineCfg.model_path = model;
  engineCfg.cache_path = cache;
  jime::ConversionEngine engine;
  if (!jime::ConversionEngine::load(engineCfg, &engine).isOk()) {
    std::fprintf(stderr, "ConversionEngine load FAILED\n");
    return 2;
  }

  const dic::DictionaryHolder& holder = env.coreHolder()->dic();

  std::map<uint32_t, std::string> conjTypeName;
  std::map<std::pair<uint32_t, uint32_t>, std::string> conjFormName;
  std::map<uint32_t, std::vector<std::pair<uint32_t, std::string>>>
      conjFormsByType;
  for (size_t i = 0; i < jumanpp::jumandic::conjInfoCount; ++i) {
    const auto& t = jumanpp::jumandic::conjInfo[i];
    conjTypeName[t.id1] = sp2s(t.part1);
    conjFormName[{t.id1, t.id2}] = sp2s(t.part2);
    conjFormsByType[t.id1].push_back({t.id2, sp2s(t.part2)});
  }

  std::vector<Family> families;
  families.push_back({"ない (接尾辞/形容詞性述語接尾辞)", "ない", 14, 5, {}, 0, 0,
                      {"たべなさそう", "たべない", "するなかれ", "たべなかろう",
                       "たべなかろ", "たべなければ", "たべなくなる", "たべなかった",
                       "たべなかったろう", "たべなかったろ", "たべなかったら",
                       "たべなくて", "たべなかったり", "たべなくちゃ",
                       "たべなくっちゃ", "たべなけりゃ", "たべなきゃ", "たべなし",
                       "たべなから", "たべなうて", "たべなきこと", "たべなかれ",
                       "たべねえ", "たべないこと"}});
  families.push_back({"泳ぐ (動詞)", "泳ぐ", 2, 0, {}, 0, 0,
                      {"とても泳ぐこと", "泳がない", "泳ごうと思う", "泳ご",
                       "泳げと", "泳げばいい", "泳ぎます", "泳いそう",
                       "泳いでいる", "泳いだこと", "泳いだろうか",
                       "泳いだろね", "泳いだらいい", "泳いだりする",
                       "泳いじゃった", "泳ぎゃいい",
                       "泳ぐ", "泳ごう", "泳げば", "泳い", "泳いで",
                       "泳いだ", "泳いだろう", "泳いだろ", "泳いだら",
                       "泳いだり", "泳いじゃ", "泳ぎゃ"}});
  families.push_back({"いる (動詞)", "いる", 2, 0, {}, 0, 0,
                      {"ここにいる", "ここにいない",
                       "ここにいよう", "ここにいよ", "ここにいろ",
                       "ここにいれば", "ここにいます", "ここにいた",
                       "ここにいたろう", "ここにいたろ", "ここにいたら",
                       "ここにいて", "ここにいたり", "ここにいちゃ",
                       "ここにいりゃ", "ここにいそう", "ここにいさそう",
                       "かねがいる", "かねがいらない", "かねがいろう",
                       "かねがいろ", "かねがいれ", "かねがいれば",
                       "かねがいります", "かねがいっちゃ", "かねがいった",
                       "かねがいったろう", "かねがいったろ", "かねがいったら",
                       "かねがいって", "かねがいったり", "かねがいりゃ",
                       "かねがいること",
                       "ずっといること"}});
  families.push_back({"いる (接尾辞/動詞性接尾辞)", "いる", 14, 7, {}, 0, 0,
                      {"たべている", "たべていない", "たべていよう", "たべていよ",
                       "たべていろ", "たべていれば", "たべています", "たべてい",
                       "たべていた", "たべていたろう", "たべていたろ",
                       "たべていたら", "たべていて", "たべていたり",
                       "たべていちゃ", "たべていりゃ", "たべていそう",
                       "たべていさそう", "たべていること"}});

  for (size_t i = 0; i < dictionary.size(); ++i) {
    const auto& m = dictionary.at(i);
    const std::string bf = sp2s(dictionary.baseform(i));
    for (Family& f : families) {
      if (bf == f.baseform && m.pos == f.pos && m.subpos == f.subpos) {
        Rec r;
        r.id = static_cast<uint32_t>(i);
        r.surface = sp2s(dictionary.surface(i));
        r.reading = sp2s(dictionary.reading(i));
        r.baseform = bf;
        r.pos = m.pos;
        r.subpos = m.subpos;
        r.conjType = m.conjType;
        r.conjForm = m.conjForm;
        r.rnnId = m.rnnId;
        r.posName = fieldString(holder, "pos", m.posPtr);
        r.subposName = fieldString(holder, "subpos", m.subposPtr);
        f.records.push_back(std::move(r));
        break;
      }
    }
  }

  for (Family& f : families) {
    std::sort(f.records.begin(), f.records.end(),
              [](const Rec& a, const Rec& b) {
                if (a.conjType != b.conjType) return a.conjType < b.conjType;
                if (a.conjForm != b.conjForm) return a.conjForm < b.conjForm;
                if (a.surface != b.surface) return a.surface < b.surface;
                return a.id < b.id;
              });
  }

  auto verifyId = [&](uint32_t id, const char* label,
                      const std::string& baseform, uint32_t pos, uint32_t subpos,
                      const std::string& surface, uint32_t conjForm) -> bool {
    if (id >= dictionary.size()) {
      std::fprintf(stderr, "STOP: %s id=%u does not exist\n", label, id);
      return false;
    }
    const auto& m = dictionary.at(id);
    const bool ok = sp2s(dictionary.baseform(id)) == baseform &&
                    m.pos == pos && m.subpos == subpos &&
                    sp2s(dictionary.surface(id)) == surface &&
                    m.conjForm == conjForm;
    if (!ok) {
      std::fprintf(stderr,
                   "STOP: %s id=%u mismatch: baseform=%s pos=%u subpos=%u "
                   "surface=%s conjForm=%u (expected %s %u %u %s %u)\n",
                   label, id, sp2s(dictionary.baseform(id)).c_str(), m.pos,
                   m.subpos, sp2s(dictionary.surface(id)).c_str(), m.conjForm,
                   baseform.c_str(), pos, subpos, surface.c_str(), conjForm);
    }
    return ok;
  };

  if (!verifyId(8995, "ない 語幹", "ない", 14, 5, "な", 1)) return 2;
  if (!verifyId(16296, "ない 文語連用形", "ない", 14, 5, "なう", 20)) return 2;
  if (!verifyId(58, "いる 接尾辞 語幹", "いる", 14, 7, "い", 1)) return 2;

  for (Family& f : families) {
    if (f.records.empty()) {
      std::fprintf(stderr, "STOP: family %s has no records\n", f.label);
      return 2;
    }
  }

  uint32_t prevNai = findFirst(dictionary, "たべ", "たべ", 2, UINT32_MAX, 3);
  uint32_t nextKoto =
      findFirst(dictionary, "こと", "こと", 6, 8, UINT32_MAX);
  uint32_t prevOyogu =
      findFirst(dictionary, "とても", "とても", 8, UINT32_MAX, UINT32_MAX);
  uint32_t prevIru =
      findFirst(dictionary, "ずっと", "ずっと", 8, UINT32_MAX, UINT32_MAX);
  uint32_t prevIruSuffix = findFirst(dictionary, "およいで", "およいで", 2,
                                     UINT32_MAX, 14);
  if (prevNai == UINT32_MAX || nextKoto == UINT32_MAX ||
      prevOyogu == UINT32_MAX || prevIru == UINT32_MAX ||
      prevIruSuffix == UINT32_MAX) {
    std::fprintf(stderr, "STOP: a forced-carrier record was not found\n");
    return 2;
  }
  families[0].carrierPrev = prevNai;
  families[0].carrierNext = nextKoto;
  families[1].carrierPrev = prevOyogu;
  families[1].carrierNext = nextKoto;
  families[2].carrierPrev = prevIru;
  families[2].carrierNext = nextKoto;
  families[3].carrierPrev = prevIruSuffix;
  families[3].carrierNext = nextKoto;

  std::printf("MODEL %s\n", model.c_str());
  std::printf("CACHE %s\n", cache.empty() ? "(memory)" : cache.c_str());
  std::printf("DICTIONARY_RECORDS %zu\n", dictionary.size());
  std::printf("CONJ_SOURCE third_party/jumanpp/src/jumandic/shared/"
              "jumandic_ids.cc (conjInfo, JumandicTuple id1=conjType, "
              "id2=conjForm; generated by scripts/grammar_id_mapping.py)\n");
  std::printf("STOCK_WEIGHTS nceBias=%.17g unkConstantTerm=%.17g "
              "unkLengthPenalty=%.17g perceptronWeight=1 rnnWeight=%.17g\n",
              5.62844432562, -3.4748115191, -2.92994951022, 0.0176f);
  std::printf("ENGINE_OPTIONS beam=64 nbest=10 rnn_weight=0.0176 "
              "linear_weight=1 local_weight=1 unknown_penalty=3 "
              "stem_penalty=3\n\n");

  std::printf("CARRIERS\n");
  auto printCarrier = [&](const char* fam, uint32_t prev, uint32_t next) {
    std::printf("  %s prev=id%u/%s next=id%u/%s\n", fam, prev,
                dictionary.surface(prev).str().c_str(), next,
                dictionary.surface(next).str().c_str());
  };
  printCarrier("ない", families[0].carrierPrev, families[0].carrierNext);
  printCarrier("泳ぐ", families[1].carrierPrev, families[1].carrierNext);
  printCarrier("いる(動詞)", families[2].carrierPrev, families[2].carrierNext);
  printCarrier("いる(接尾辞)", families[3].carrierPrev,
               families[3].carrierNext);
  std::printf("\n");

  std::vector<Chain> stockChains;
  for (size_t fi = 0; fi < families.size(); ++fi) {
    const Family& f = families[fi];
    for (const std::string& sentence : f.frames) {
      bool already = false;
      for (const Chain& c : stockChains) {
        if (c.input == sentence) {
          already = true;
          break;
        }
      }
      if (already) continue;
      Chain c;
      if (collectStock(exec, dictionary, rawToId, sentence, &c)) {
        c.originFamily = static_cast<int>(fi);
        stockChains.push_back(std::move(c));
      }
    }
  }
  std::printf("STOCK_ANALYSES %zu\n", stockChains.size());
  for (const Chain& c : stockChains) {
    std::printf("  STOCK input=\"%s\" nodes=%zu ids=", c.input.c_str(),
                c.nodes.size());
    for (size_t i = 0; i < c.nodes.size(); ++i) {
      std::printf("%s%u", i == 0 ? "" : ",", c.nodes[i].id);
    }
    std::printf(" surfaces=");
    for (size_t i = 0; i < c.nodes.size(); ++i) {
      std::printf("%s%s", i == 0 ? "" : "|", c.nodes[i].surface.c_str());
    }
    std::printf("\n");
  }
  std::printf("\n");

  const std::vector<std::string> engineInputs = {
      "いるかがおよぐきれいなうみ", "くけいせんたくりょういき"};
  std::vector<std::vector<Chain>> engineChains;
  std::vector<std::vector<jime::Candidate>> engineCands;
  for (const std::string& input : engineInputs) {
    jime::ConversionOptions options;
    std::vector<jime::Candidate> cands = engine.convert(input, options);
    std::vector<Chain> chains;
    std::printf("ENGINE_INPUT \"%s\" candidates=%zu\n", input.c_str(),
                cands.size());
    for (size_t k = 0; k < cands.size(); ++k) {
      const jime::Candidate& cand = cands[k];
      Chain c;
      c.source = "engine";
      c.input = input;
      c.detail = "candidate " + std::to_string(k + 1);
      bool ok = true;
      std::string reconstructed;
      for (jime::MorphemeId id : cand.morphemes) {
        if (id < dictionary.size()) {
          Node n = nodeFromDict(dictionary, id);
          reconstructed += n.surface;
          c.nodes.push_back(std::move(n));
        } else {
          Node n;
          n.synthetic = true;
          n.id = id;
          n.surface = engine.surfaceOf(input, id);
          n.reading = jime::toUtf8(engine.readingOf(input, id));
          n.rnnId = static_cast<uint32_t>(rnn.resolveUnknownId(StringPiece{
              n.surface.data(), n.surface.size()}));
          reconstructed += n.surface;
          c.nodes.push_back(std::move(n));
          ok = false;
        }
      }
      if (reconstructed != cand.surface) {
        std::fprintf(stderr,
                     "STOP: engine candidate surface mismatch input=%s "
                     "candidate=%zu reconstructed=%s candidate=%s\n",
                     input.c_str(), k + 1, reconstructed.c_str(),
                     cand.surface.c_str());
        return 2;
      }
      std::printf("  CAND %zu surface=\"%s\" ids=", k + 1, cand.surface.c_str());
      for (size_t i = 0; i < cand.morphemes.size(); ++i) {
        std::printf("%s%u", i == 0 ? "" : ",", cand.morphemes[i]);
      }
      std::printf(" rnn_score=%.6f linear_score=%.6f local_score=%.6f "
                  "final=%.6f\n",
                  cand.rnn_score, cand.linear_score, cand.local_score,
                  cand.score);
      Scores s;
      const bool linOk = scoreChain(rnn, linear, c, &s);
      std::printf("    chain=");
      for (size_t i = 0; i < c.nodes.size(); ++i) {
        std::printf("%s%s(id=%u)", i == 0 ? "" : " | ",
                    c.nodes[i].surface.c_str(), c.nodes[i].id);
      }
      std::printf("\n    recalc rnn_sum=%.6f", s.rnnSum);
      if (linOk && s.linearOk) {
        std::printf(" lin_total=%.6f", s.linTotal);
      } else {
        std::printf(" lin_total=NA");
      }
      std::printf(" rnn_match=%s lin_match=%s\n",
                  std::fabs(s.rnnSum - cand.rnn_score) < 1e-3f ? "YES" : "NO",
                  (linOk && s.linearOk &&
                   std::fabs(s.linTotal - cand.linear_score) < 1e-3f)
                      ? "YES"
                      : "NO");
      std::printf("    rnn_steps=");
      for (size_t i = 0; i < s.rnnSteps.size(); ++i) {
        std::printf("%s%.6f", i == 0 ? "" : ",", s.rnnSteps[i]);
      }
      std::printf("\n    lin_steps=");
      if (linOk && s.linearOk) {
        for (size_t i = 0; i < s.linSteps.size(); ++i) {
          std::printf("%s%.6f", i == 0 ? "" : ",", s.linSteps[i]);
        }
      } else {
        std::printf("NA");
      }
      std::printf("\n");
      chains.push_back(std::move(c));
    }
    engineChains.push_back(std::move(chains));
    engineCands.push_back(std::move(cands));
    std::printf("\n");
  }

  // ---- family tables ----
  for (size_t fi = 0; fi < families.size(); ++fi) {
    const Family& f = families[fi];
    std::printf("============================================================\n");
    std::printf("FAMILY %zu %s baseform=%s pos=%u subpos=%u records=%zu\n", fi + 1,
                f.label, f.baseform.c_str(), f.pos, f.subpos,
                f.records.size());
    std::set<uint32_t> conjTypes;
    std::set<uint32_t> rnnIds;
    std::set<std::string> surfaces;
    for (const Rec& r : f.records) {
      conjTypes.insert(r.conjType);
      rnnIds.insert(r.rnnId);
      surfaces.insert(r.surface);
    }
    std::printf("  distinct_surfaces=%zu distinct_rnnIds=%zu (", surfaces.size(),
                rnnIds.size());
    for (uint32_t id : rnnIds) std::printf("%u ", id);
    std::printf(") distinct_conjTypes=%zu (", conjTypes.size());
    for (uint32_t t : conjTypes) {
      std::printf("%u/%s ", t, idName(t, conjTypeName).c_str());
    }
    std::printf(")\n");
    for (const Rec& r : f.records) {
      std::printf("  REC id=%u surface=%s reading=%s conjType=%u/%s "
                  "conjForm=%u/%s rnnId=%u\n",
                  r.id, r.surface.c_str(), r.reading.c_str(), r.conjType,
                  idName(r.conjType, conjTypeName).c_str(), r.conjForm,
                  formName(r.conjType, r.conjForm, conjFormName).c_str(),
                  r.rnnId);
    }

    std::printf("  PARADIGM\n");
    for (uint32_t ct : conjTypes) {
      std::printf("    CONJTYPE %u/%s\n", ct,
                  idName(ct, conjTypeName).c_str());
      const auto& forms = conjFormsByType[ct];
      for (const auto& form : forms) {
        std::vector<const Rec*> present;
        for (const Rec& r : f.records) {
          if (r.conjType == ct && r.conjForm == form.first) present.push_back(&r);
        }
        if (present.empty()) {
          std::printf("      FORM %u/%s ABSENT\n", form.first,
                      form.second.c_str());
        } else {
          std::printf("      FORM %u/%s PRESENT", form.first,
                      form.second.c_str());
          for (const Rec* r : present) {
            std::printf(" id=%u surface=%s", r->id, r->surface.c_str());
          }
          std::printf("\n");
        }
      }
    }

    for (const Rec& r : f.records) {
      Chain chosen;
      int target = -1;
      bool natural = false;
      auto searchChains = [&](const std::vector<Chain>& chains,
                              bool sameFamilyOnly) {
        for (const Chain& c : chains) {
          if (sameFamilyOnly &&
              c.originFamily != static_cast<int>(fi)) {
            continue;
          }
          for (size_t i = 0; i < c.nodes.size(); ++i) {
            if (c.nodes[i].id == r.id) {
              chosen = c;
              target = static_cast<int>(i);
              natural = true;
              return true;
            }
          }
        }
        return false;
      };
      searchChains(stockChains, true);
      if (!natural) searchChains(stockChains, false);
      if (!natural) {
        for (size_t gi = 0; gi < engineChains.size() && !natural; ++gi) {
          searchChains(engineChains[gi], false);
        }
      }
      if (!natural) {
        chosen.source = "forced";
        chosen.input = "(fixed carrier)";
        chosen.detail.clear();
        chosen.nodes.clear();
        chosen.nodes.push_back(
            nodeFromDict(dictionary, f.carrierPrev));
        chosen.nodes.push_back(nodeFromDict(dictionary, r.id));
        chosen.nodes.push_back(
            nodeFromDict(dictionary, f.carrierNext));
        target = 1;
      }

      Scores s;
      const bool linOk = scoreChain(rnn, linear, chosen, &s);
      std::printf("  ROW id=%u surface=%s reading=%s conjType=%u/%s "
                  "conjForm=%u/%s rnnId=%u\n",
                  r.id, r.surface.c_str(), r.reading.c_str(), r.conjType,
                  idName(r.conjType, conjTypeName).c_str(), r.conjForm,
                  formName(r.conjType, r.conjForm, conjFormName).c_str(),
                  r.rnnId);
      std::printf("    ANALYSIS label=%s source=%s input=\"%s\" %s "
                  "target_index=%d/%zu\n",
                  natural ? "natural" : "forced", chosen.source.c_str(),
                  chosen.input.c_str(), chosen.detail.c_str(), target,
                  chosen.nodes.size());
      std::printf("    CHAIN %s\n", chainMarked(chosen, target).c_str());
      std::printf("    CHAIN_IDS %s\n", chainIds(chosen, target).c_str());
      std::printf("    SCORES");
      printScores(s, target);
      if (!linOk || !s.linearOk) {
        std::printf("    LINEAR_NOTE scoreSequence failed\n");
      }
      std::printf("\n");
    }

    // engine candidates that contain a record of this family
    std::printf("  ENGINE_ANALYSES_TOUCHING_FAMILY\n");
    bool anyFamilyCandidate = false;
    for (size_t gi = 0; gi < engineChains.size(); ++gi) {
      for (size_t k = 0; k < engineChains[gi].size(); ++k) {
        const Chain& c = engineChains[gi][k];
        std::vector<uint32_t> hits;
        for (const Node& n : c.nodes) {
          for (const Rec& r : f.records) {
            if (n.id == r.id) {
              hits.push_back(r.id);
              break;
            }
          }
        }
        if (hits.empty()) continue;
        anyFamilyCandidate = true;
        int target = -1;
        for (size_t i = 0; i < c.nodes.size(); ++i) {
          for (uint32_t hit : hits) {
            if (c.nodes[i].id == hit) {
              target = static_cast<int>(i);
              break;
            }
          }
          if (target >= 0) break;
        }
        Scores s;
        scoreChain(rnn, linear, c, &s);
        std::printf("    ENGINE %s %s hits=", c.input.c_str(),
                    c.detail.c_str());
        for (size_t i = 0; i < hits.size(); ++i) {
          std::printf("%s%u", i == 0 ? "" : ",", hits[i]);
        }
        std::printf(" chain=");
        for (size_t i = 0; i < c.nodes.size(); ++i) {
          std::printf("%s%s(id=%u)", i == 0 ? "" : " | ",
                      c.nodes[i].surface.c_str(), c.nodes[i].id);
        }
        std::printf("\n      target_index=%d rnn_steps=", target);
        for (size_t i = 0; i < s.rnnSteps.size(); ++i) {
          std::printf("%s%.6f", i == 0 ? "" : ",", s.rnnSteps[i]);
        }
        std::printf(" rnn_sum=%.6f", s.rnnSum);
        if (s.linearOk) {
          std::printf(" lin_steps=");
          for (size_t i = 0; i < s.linSteps.size(); ++i) {
            std::printf("%s%.6f", i == 0 ? "" : ",", s.linSteps[i]);
          }
          std::printf(" lin_total=%.6f", s.linTotal);
        } else {
          std::printf(" lin=NA");
        }
        std::printf("\n");
      }
    }
    if (!anyFamilyCandidate) {
      std::printf("    NONE\n");
    }
    std::printf("\n");
  }

  // ---- hand-built illegit chains ----
  auto findFromEngine = [&](const std::string& input,
                            const std::string& surface) -> uint32_t {
    for (size_t gi = 0; gi < engineChains.size(); ++gi) {
      if (engineChains[gi].empty()) continue;
      if (engineChains[gi][0].input != input) continue;
      for (const Chain& c : engineChains[gi]) {
        for (const Node& n : c.nodes) {
          if (n.surface == surface) return n.id;
        }
      }
    }
    return UINT32_MAX;
  };

  uint32_t idKire = findFromEngine(engineInputs[0], "切れ");
  if (idKire == UINT32_MAX)
    idKire = findFirst(dictionary, "切れ", "きれ", 2, UINT32_MAX, UINT32_MAX);
  uint32_t idAji = findFromEngine(engineInputs[0], "味");
  if (idAji == UINT32_MAX)
    idAji = findFirst(dictionary, "味", "み", 6, UINT32_MAX, UINT32_MAX);
  uint32_t idUmi = findFirst(dictionary, "うみ", "うみ", 6, UINT32_MAX,
                             UINT32_MAX);
  if (idUmi == UINT32_MAX)
    idUmi = findFirst(dictionary, "海", "うみ", 6, UINT32_MAX, UINT32_MAX);
  uint32_t idTabe = findFirst(dictionary, "たべ", "たべ", 2, UINT32_MAX, 3);
  uint32_t idYon = UINT32_MAX;
  uint32_t idDe = UINT32_MAX;
  {
    Chain c;
    if (collectStock(exec, dictionary, rawToId, "よんで", &c) &&
        c.nodes.size() >= 2) {
      idYon = c.nodes[0].id;
      idDe = c.nodes[1].id;
    }
  }
  if (idYon == UINT32_MAX)
    idYon = findFirst(dictionary, "よん", "よん", 2, UINT32_MAX, UINT32_MAX);
  if (idDe == UINT32_MAX)
    idDe = findFirst(dictionary, "で", "で", 9, UINT32_MAX, UINT32_MAX);

  if (idKire == UINT32_MAX || idAji == UINT32_MAX || idUmi == UINT32_MAX ||
      idTabe == UINT32_MAX || idYon == UINT32_MAX || idDe == UINT32_MAX) {
    std::fprintf(stderr, "STOP: an illegit-chain record was not found\n");
    return 2;
  }

  std::printf("============================================================\n");
  std::printf("ILLEGIT_HAND_BUILT\n");
  std::printf("  RESOLVED 切れ=%u(%s) 味=%u(%s) うみ=%u(%s) たべ=%u(%s) "
              "よん=%u(%s) で=%u(%s)\n",
              idKire, dictionary.surface(idKire).str().c_str(), idAji,
              dictionary.surface(idAji).str().c_str(), idUmi,
              dictionary.surface(idUmi).str().c_str(), idTabe,
              dictionary.surface(idTabe).str().c_str(), idYon,
              dictionary.surface(idYon).str().c_str(), idDe,
              dictionary.surface(idDe).str().c_str());

  struct Illegit {
    const char* label;
    std::vector<uint32_t> ids;
  };
  const std::vector<Illegit> illegit = {
      {"切れ + い(58)", {idKire, 58}},
      {"い(58) + なう(16296) + 味", {58, 16296, idAji}},
      {"切れ + い(58) + なう(16296) + 味", {idKire, 58, 16296, idAji}},
      {"たべ + なう(16296)", {idTabe, 16296}},
      {"たべ + な(8995) + うみ", {idTabe, 8995, idUmi}},
      {"よん + で + い(58) + なう(16296) + うみ",
       {idYon, idDe, 58, 16296, idUmi}},
  };
  for (const Illegit& item : illegit) {
    Chain c;
    c.source = "illegit";
    c.input = "(hand-built)";
    c.detail = item.label;
    for (uint32_t id : item.ids) {
      c.nodes.push_back(nodeFromDict(dictionary, id));
    }
    Scores s;
    const bool linOk = scoreChain(rnn, linear, c, &s);
    int target = 0;  // no single target; mark first node only for CHAIN print
    std::printf("  ILLEGIT label=\"%s\" ids=", item.label);
    for (size_t i = 0; i < item.ids.size(); ++i) {
      std::printf("%s%u", i == 0 ? "" : ",", item.ids[i]);
    }
    std::printf(" chain=");
    for (size_t i = 0; i < c.nodes.size(); ++i) {
      std::printf("%s%s(id=%u)", i == 0 ? "" : " | ",
                  c.nodes[i].surface.c_str(), c.nodes[i].id);
    }
    std::printf("\n    rnn_steps=");
    for (size_t i = 0; i < s.rnnSteps.size(); ++i) {
      std::printf("%s%.6f", i == 0 ? "" : ",", s.rnnSteps[i]);
    }
    std::printf(" rnn_sum=%.6f", s.rnnSum);
    if (linOk && s.linearOk) {
      std::printf(" lin_steps=");
      for (size_t i = 0; i < s.linSteps.size(); ++i) {
        std::printf("%s%.6f", i == 0 ? "" : ",", s.linSteps[i]);
      }
      std::printf(" lin_total=%.6f", s.linTotal);
    } else {
      std::printf(" lin=NA");
    }
    std::printf("\n");
    (void)target;
  }
  std::printf("\n");

  return 0;
}
