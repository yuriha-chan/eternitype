// probe_linear_input: investigative probe for docs/phase5/SPEC-INVESTIGATE-linear-input.md
//
// Question: does LinearScorer's choice of analysis input (candidate SURFACE
// text + surface-byte-derived node spans) explain the wrong ranking at
// defaults? The probe computes, for every engine candidate:
//   - the surface-based linear score through LinearScorer::scoreSequence
//     (must equal Candidate::linear_score: sanity gate),
//   - a reading-based linear score: the SAME jpp kernel sequence as
//     LinearScorer::scoreSequence / probe_linear1, but with the AnalysisInput
//     built from the NORMALIZED KANA input and node spans taken from the
//     dictionary READING codepoint lengths.
// It also runs stock in-process on the kana input and prints the top-1 path
// with per-node perceptron/rnn scores.
//
// Read-only investigation: no repo sources/tests/CMake are modified.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

// Juman++ core
#include "core/analysis/analysis_input.h"
#include "core/analysis/analysis_result.h"
#include "core/analysis/analyzer_impl.h"
#include "core/analysis/extra_nodes.h"
#include "core/analysis/score_api.h"
#include "core/analysis/lattice_types.h"
#include "core/core_types.h"
#include "core/dic/dic_entries.h"
#include "core/dic/dictionary.h"
#include "core/env.h"
#include "core/features_api.h"
#include "core/impl/feature_impl_types.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumanpp_args.h"
#include "util/array_slice.h"
#include "util/memory.hpp"
#include "util/sliceable_array.h"
#include "util/stl_util.h"
#include "util/string_piece.h"
#include "util/types.hpp"

// eternitype
#include "eternitype/decoder.h"
#include "eternitype/engine.h"
#include "eternitype/linear_scorer.h"
#include "eternitype/morphemes.h"
#include "eternitype/normalize.h"

namespace core = jumanpp::core;
namespace dic = jumanpp::core::dic;
namespace jana = jumanpp::core::analysis;
namespace jfeat = jumanpp::core::features;
namespace jime = eternitype;
using jumanpp::StringPiece;

// ---------------------------------------------------------------------------
// Stock (JumanppExec) phase
// ---------------------------------------------------------------------------

struct MyExec : public jumanpp::jumandic::JumanppExec {
  using JumanppExec::JumanppExec;
  core::JumanppEnv* envPtr() { return &env; }
};

struct StockNode {
  int32_t raw = 0;
  std::string surface;
  float linear = 0.0f;
  float rnn = 0.0f;
  bool hasRnn = false;
};

struct StockOut {
  bool ok = false;
  std::vector<StockNode> path;
  StockNode eos;
};

static bool runStock(MyExec& exec, const std::string& input, StockOut* out) {
  if (!exec.analyze(input).isOk()) {
    std::fprintf(stderr, "stock analyze FAILED for %s\n", input.c_str());
    return false;
  }
  auto* analyzer = exec.analyzerPtr();
  const auto* lat = analyzer->impl()->lattice();
  if (lat->createdBoundaryCount() <= 3) return false;

  jana::AnalysisResult ar;
  if (!ar.reset(*analyzer).isOk()) return false;
  jana::AnalysisPath path;
  if (!ar.fillTop1(&path).isOk()) return false;

  const auto& om = analyzer->output();
  jana::StringField surfF;
  if (!om.stringField("surface", &surfF)) return false;

  jana::ConnectionPtr c;
  while (path.nextBoundary()) {
    while (path.nextNode(&c)) {
      auto* bnd = lat->boundary(c.boundary);
      StockNode n;
      n.raw = bnd->starts()->nodeInfo().at(size_t(c.right)).entryPtr().rawValue();
      auto scores = bnd->scores()->forPtr(c);
      n.linear = scores.at(0);
      if (scores.size() > 1) {
        n.rnn = scores.at(1);
        n.hasRnn = true;
      }
      jana::NodeWalker walker;
      if (om.locate(c.latticeNodePtr(), &walker) && walker.isSuccess()) {
        n.surface = surfF[walker].str();
      }
      out->path.push_back(std::move(n));
    }
  }

  auto* eosBnd = lat->boundary(lat->createdBoundaryCount() - 1);
  jana::ConnectionPtr eosPtr = eosBnd->starts()->beamData().at(0).ptr;
  auto escores = eosBnd->scores()->forPtr(eosPtr);
  out->eos.raw = eosBnd->starts()->nodeInfo().at(0).entryPtr().rawValue();
  out->eos.linear = escores.at(0);
  if (escores.size() > 1) {
    out->eos.rnn = escores.at(1);
    out->eos.hasRnn = true;
  }
  out->eos.surface = "EOS";
  out->ok = true;
  return true;
}

// ---------------------------------------------------------------------------
// Reading-based kernel stack (replica of LinearScorer::Impl + scoreSequence)
// ---------------------------------------------------------------------------

struct ReadStack {
  const core::CoreHolder* holder = nullptr;
  const jana::FeatureScorer* scorerBase = nullptr;
  const jfeat::GeneratedPatternFeatureApply* pat = nullptr;
  const jfeat::PartialNgramFeatureApply* ngram = nullptr;
  const core::dic::FieldsHolder* fields = nullptr;
  core::dic::DictionaryEntries entries{nullptr};
  jumanpp::u32 numPatterns = 0;
  jumanpp::u32 numFeatures = 0;
  jumanpp::u64 bosRow = 0;
  std::unique_ptr<jumanpp::util::memory::Manager> mgr;
  std::unique_ptr<jumanpp::util::memory::PoolAlloc> pool;
  jfeat::FeatureBuffer fbuf{};
  std::unique_ptr<jana::ExtraNodesContext> emptyCtx;
};

static bool initReadStack(core::JumanppEnv* env, ReadStack* s) {
  const core::CoreHolder* holder = env->coreHolder();
  if (holder == nullptr) return false;
  if (holder->features().patternStatic == nullptr) {
    if (!env->initFeatures(jumanpp::jumandic::jumandicStaticFeatures()).isOk()) {
      return false;
    }
  }
  s->holder = holder;
  s->scorerBase = env->featureScorer();
  s->pat = holder->features().patternStatic.get();
  s->ngram = holder->features().ngramPartial;
  s->fields = &holder->dic().fields();
  s->entries = holder->dic().entries();
  const auto& fspec = holder->spec().features;
  s->numPatterns =
      static_cast<jumanpp::u32>(fspec.pattern.size() - (size_t)fspec.numUniOnlyPats);
  s->numFeatures = static_cast<jumanpp::u32>(s->entries.numFeatures());
  s->bosRow =
      static_cast<jumanpp::u64>(static_cast<jumanpp::u32>(core::EntryPtr::BOS().rawValue()));

  s->mgr = std::make_unique<jumanpp::util::memory::Manager>(size_t{1} << 22);
  s->pool = s->mgr->core();
  auto* pool = s->pool.get();
  const jumanpp::u32 cap = static_cast<jumanpp::u32>(jime::LinearScorer::kMaxMorphemes + 1);
  jfeat::AnalysisRunStats stats{cap, cap};
  s->ngram->allocateBuffers(&s->fbuf, stats, pool);
  s->emptyCtx = std::make_unique<jana::ExtraNodesContext>(
      pool, static_cast<jumanpp::i32>(s->numFeatures),
      static_cast<jumanpp::i32>(fspec.numPlaceholders));
  return true;
}

static bool scoreWithInput(ReadStack& s, jana::AnalysisInput& input,
                           const std::vector<core::NodeInfo>& nodeInfos,
                           jime::LinearScores* out) {
  using jumanpp::i32;
  using jumanpp::u64;
  const size_t N = nodeInfos.size();
  const size_t numFeatures = s.numFeatures;
  const size_t numPatterns = s.numPatterns;

  std::vector<i32> entryStore(N * numFeatures);
  jumanpp::util::Sliceable<i32> entryRows{
      jumanpp::util::MutableArraySlice<i32>{entryStore.data(), entryStore.size()},
      numFeatures, N};
  std::vector<u64> patStore(N * numPatterns);
  jumanpp::util::Sliceable<u64> patternMatrix{
      jumanpp::util::MutableArraySlice<u64>{patStore.data(), patStore.size()},
      numPatterns, N};
  std::vector<float> t0(N, 0.0f);

  jfeat::FeatureBuffer fb = s.fbuf;
  jumanpp::util::fill(fb.valueBuffer1, 0u);

  jfeat::impl::PrimitiveFeatureContext pfc{s.emptyCtx.get(), *s.fields,
                                           s.entries, input.codepoints()};
  jana::FeatureScorer* scorerMut =
      const_cast<jana::FeatureScorer*>(s.scorerBase);

  fb.currentElems = static_cast<jumanpp::u32>(N);
  s.pat->patternsAndUnigramsApply(
      &pfc, jumanpp::util::ArraySlice<core::NodeInfo>{nodeInfos}, entryRows, &fb,
      patternMatrix, scorerMut,
      jumanpp::util::MutableArraySlice<float>{t0.data(), t0.size()});

  const auto t1Orig = fb.t1Buffer;
  const auto t21Orig = fb.t2Buffer1;
  const auto t22Orig = fb.t2Buffer2;
  const jumanpp::u32 numBigrams = s.ngram->numBigrams();
  const jumanpp::u32 numTrigrams = s.ngram->numTrigrams();
  const u64 bosRow = s.bosRow;

  std::vector<float> steps(N, 0.0f);
  std::vector<float> res(1, 0.0f);
  std::vector<u64> p1row(numPatterns, bosRow);
  std::vector<u64> p2row(numPatterns, bosRow);
  for (size_t i = 0; i < N; ++i) {
    std::fill(p1row.begin(), p1row.end(), bosRow);
    std::fill(p2row.begin(), p2row.end(), bosRow);
    if (i >= 1) {
      std::memcpy(p1row.data(), &patStore[(i - 1) * numPatterns],
                  numPatterns * sizeof(u64));
    }
    if (i >= 2) {
      std::memcpy(p2row.data(), &patStore[(i - 2) * numPatterns],
                  numPatterns * sizeof(u64));
    }

    fb.currentElems = 1;
    fb.t1Buffer = jumanpp::util::MutableArraySlice<u64>{
        t1Orig, static_cast<size_t>(i * numBigrams),
        static_cast<size_t>(numBigrams * (N - i))};
    fb.t2Buffer1 = jumanpp::util::MutableArraySlice<u64>{
        t21Orig, static_cast<size_t>(i * numTrigrams),
        static_cast<size_t>(numTrigrams * (N - i))};
    fb.t2Buffer2 = jumanpp::util::MutableArraySlice<u64>{
        t22Orig, static_cast<size_t>(i * numTrigrams),
        static_cast<size_t>(numTrigrams * (N - i))};

    res[0] = t0[i];
    s.ngram->applyBiStep2(
        &fb, jumanpp::util::ArraySlice<u64>{p1row}, scorerMut,
        jumanpp::util::MutableArraySlice<float>{res.data(), res.size()});
    s.ngram->applyTriStep2(&fb, jumanpp::util::ArraySlice<u64>{p1row});
    s.ngram->applyTriStep3(
        &fb, jumanpp::util::ArraySlice<u64>{p2row}, scorerMut,
        jumanpp::util::MutableArraySlice<float>{res.data(), res.size()});
    steps[i] = res[0];
  }

  float total = 0.0f;
  for (float step : steps) total += step;
  out->steps = std::move(steps);
  out->total = total;
  return true;
}

static size_t readingLength(const jime::MorphemeDictionary& d, jime::MorphemeId id) {
  StringPiece r = d.reading(id);
  return jime::normalize(std::string_view(r.data(), r.size())).size();
}

// Reading-based variant: same kernel call as LinearScorer::scoreSequence, but
// the AnalysisInput is the normalized kana input and the node spans are the
// cumulative normalized dictionary-reading codepoint lengths.
static bool scoreReadingBased(ReadStack& s, const jime::MorphemeDictionary& d,
                              const std::u32string& norm,
                              const std::vector<jime::MorphemeId>& ids,
                              jime::LinearScores* out, std::string* err) {
  for (jime::MorphemeId id : ids) {
    if (static_cast<size_t>(id) >= d.size()) {
      *err = "contains synthetic id " + std::to_string(id);
      return false;
    }
  }
  const std::string kana = jime::toUtf8(norm);
  jana::AnalysisInput input{kana.size() + 1};
  if (!input.reset(StringPiece{kana}).isOk()) {
    *err = "AnalysisInput::reset failed";
    return false;
  }
  const auto& cps = input.codepoints();
  const size_t cpCount = cps.size();

  const size_t k = ids.size();
  const size_t N = k + 1;
  std::vector<core::NodeInfo> nodeInfos;
  nodeInfos.reserve(N);
  size_t cpPos = 0;
  for (size_t j = 0; j < k; ++j) {
    const size_t len = readingLength(d, ids[j]);
    if (cpPos + len > cpCount) {
      *err = "reading spans exceed input length";
      return false;
    }
    nodeInfos.push_back(core::NodeInfo{
        core::EntryPtr{d.at(ids[j]).entryPtrRaw},
        static_cast<jumanpp::u16>(cpPos),
        static_cast<jumanpp::u16>(cpPos + len)});
    cpPos += len;
  }
  if (cpPos != cpCount) {
    *err = "reading span total " + std::to_string(cpPos) +
           " != input codepoints " + std::to_string(cpCount);
    return false;
  }
  const auto endPos = static_cast<jumanpp::u16>(cpCount);
  nodeInfos.push_back(core::NodeInfo{core::EntryPtr::EOS(), endPos, endPos});
  if (!scoreWithInput(s, input, nodeInfos, out)) {
    *err = "kernel call failed";
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Probe data
// ---------------------------------------------------------------------------

struct CandRow {
  std::string surface;
  std::vector<jime::MorphemeId> ids;
  float rnn = 0.0f;
  float engineLinear = 0.0f;
  bool engineAllDic = false;

  bool surfOk = false;
  float surf = 0.0f;
  std::string surfErr;

  bool readOk = false;
  float read = 0.0f;
  std::string readErr;

  int engineRank = 0;
  int surfRank = 0;
  int readRank = 0;
};

struct InputData {
  std::string raw;
  std::u32string norm;
  std::string normUtf8;
  std::vector<CandRow> cands;
  StockOut stock;
};

static const char* goldFor(const std::string& raw) {
  if (raw == "いるかがおよぐきれいなうみ") return "イルカが泳ぐきれいな海";
  if (raw == "くけいせんたくりょういき") return "矩形選択領域";
  if (raw == "きょうあいなたにまのしゅうらく") return "狭隘な谷間の集落";
  return "";
}

static void ranksBy(const std::vector<CandRow>& cands, float CandRow::*member,
                    bool CandRow::*okField, std::vector<int>* ranks) {
  const size_t n = cands.size();
  std::vector<size_t> order;
  order.reserve(n);
  for (size_t i = 0; i < n; ++i) {
    if (cands[i].*okField) order.push_back(i);
  }
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    return cands[a].*member > cands[b].*member;
  });
  ranks->assign(n, 0);
  for (size_t r = 0; r < order.size(); ++r) (*ranks)[order[r]] = static_cast<int>(r + 1);
}

static void printOrder(const std::vector<CandRow>& cands, float CandRow::*member,
                       bool CandRow::*okField, const char* label) {
  std::vector<size_t> order;
  for (size_t i = 0; i < cands.size(); ++i) {
    if (cands[i].*okField) order.push_back(i);
  }
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    return cands[a].*member > cands[b].*member;
  });
  std::printf("  %s order:", label);
  for (size_t i = 0; i < order.size(); ++i) {
    std::printf(" %s(%.4f)", cands[order[i]].surface.c_str(),
                (double)(cands[order[i]].*member));
  }
  if (order.size() != cands.size()) {
    std::printf(" [+%zu unscorable]", cands.size() - order.size());
  }
  std::printf("\n");
}

int main(int argc, char** argv) {
  const std::string model =
      argc > 1 ? argv[1] : "third_party/jumanpp/model/jumandic.jppmdl";

  std::vector<InputData> inputs;
  auto addInput = [&](const std::string& raw) {
    InputData d;
    d.raw = raw;
    d.norm = jime::normalize(raw);
    d.normUtf8 = jime::toUtf8(d.norm);
    inputs.push_back(std::move(d));
  };
  for (int i = 2; i < argc; ++i) addInput(argv[i]);
  if (inputs.empty()) {
    addInput("いるかがおよぐきれいなうみ");
    addInput("くけいせんたくりょういき");
    addInput("きょうあいなたにまのしゅうらく");
  }

  int stop = 0;

  // --- 1. Stock in-process (top-1 path on the kana input) ----------------
  {
    MyExec exec;
    jumanpp::jumandic::JumanppConf conf;
    conf.modelFile = model;
    conf.rnnConfig.nceBias = 5.62844432562f;
    conf.rnnConfig.unkConstantTerm = -3.4748115191f;
    conf.rnnConfig.unkLengthPenalty = -2.92994951022f;
    conf.rnnConfig.perceptronWeight = 1.0f;
    conf.rnnConfig.rnnWeight = 0.0176f;
    if (!exec.init(conf).isOk()) {
      std::fprintf(stderr, "stock exec init FAILED\n");
      return 2;
    }
    for (auto& in : inputs) {
      in.stock.ok = runStock(exec, in.raw, &in.stock);
    }
  }

  // --- 2. Engine candidates (defaults, nbest=10) ---------------------------
  size_t dicSize = 0;
  {
    jime::ModelConfig mc;
    mc.model_path = model;
    jime::ConversionEngine engine;
    auto st = jime::ConversionEngine::load(mc, &engine);
    if (!st.isOk()) {
      std::string msg(st.message().data(), st.message().size());
      std::fprintf(stderr, "engine load FAILED: %s\n", msg.c_str());
      return 2;
    }
    dicSize = engine.dictionarySize();
    const jime::ConversionOptions opts{};  // defaults: alpha .0176, beta 1, gamma 1
    for (auto& in : inputs) {
      auto cands = engine.convert(in.raw, opts);
      for (size_t i = 0; i < cands.size(); ++i) {
        CandRow row;
        row.surface = cands[i].surface;
        row.ids = cands[i].morphemes;
        row.rnn = cands[i].rnn_score;
        row.engineLinear = cands[i].linear_score;
        row.engineAllDic = true;
        for (auto id : row.ids) {
          if (static_cast<size_t>(id) >= dicSize) row.engineAllDic = false;
        }
        row.engineRank = static_cast<int>(i + 1);
        in.cands.push_back(std::move(row));
      }
    }
  }

  // --- 3. Independent stack: surface + reading based linear scores ---------
  core::JumanppEnv env;
  if (!env.loadModel(StringPiece{model}).isOk()) {
    std::fprintf(stderr, "env loadModel FAILED\n");
    return 2;
  }
  jime::MorphemeDictionary dictionary;
  if (!jime::MorphemeDictionary::load(&env, &dictionary).isOk()) {
    std::fprintf(stderr, "MorphemeDictionary load FAILED\n");
    return 2;
  }
  jime::LinearScorer linear;
  if (!jime::LinearScorer::load(&env, &dictionary, &linear).isOk()) {
    std::fprintf(stderr, "LinearScorer load FAILED\n");
    return 2;
  }
  ReadStack readStack;
  if (!initReadStack(&env, &readStack)) {
    std::fprintf(stderr, "read stack init FAILED\n");
    return 2;
  }
  if (dictionary.size() != dicSize) {
    std::fprintf(stderr, "FATAL: dictionary size mismatch (engine %zu, probe %zu)\n",
                 dicSize, dictionary.size());
    return 2;
  }
  {
    std::unordered_map<int32_t, jime::MorphemeId> rawToId;
    rawToId.reserve(dictionary.size());
    for (size_t i = 0; i < dictionary.size(); ++i) {
      rawToId.emplace(dictionary.at(i).entryPtrRaw,
                      static_cast<jime::MorphemeId>(i));
    }

    for (auto& in : inputs) {
      for (auto& row : in.cands) {
        bool allDic = true;
        for (auto id : row.ids) {
          if (static_cast<size_t>(id) >= dictionary.size()) allDic = false;
        }
        if (!allDic) {
          row.readErr = "contains synthetic id: not scorable in reading variant";
          continue;
        }
        jime::LinearScores ls;
        if (linear.scoreSequence(StringPiece{row.surface}, row.ids, &ls)) {
          row.surfOk = true;
          row.surf = ls.total;
        } else {
          row.surfErr = "LinearScorer::scoreSequence returned false";
        }
        jime::LinearScores lr;
        std::string err;
        if (scoreReadingBased(readStack, dictionary, in.norm, row.ids, &lr, &err)) {
          row.readOk = true;
          row.read = lr.total;
        } else {
          row.readErr = err;
        }
      }
      std::vector<int> surfRanks;
      std::vector<int> readRanks;
      ranksBy(in.cands, &CandRow::surf, &CandRow::surfOk, &surfRanks);
      ranksBy(in.cands, &CandRow::read, &CandRow::readOk, &readRanks);
      for (size_t i = 0; i < in.cands.size(); ++i) {
        in.cands[i].surfRank = surfRanks[i];
        in.cands[i].readRank = readRanks[i];
      }
    }

    // --- print ----------------------------------------------------------
    for (auto& in : inputs) {
      std::printf("\n===== INPUT '%s' =====\n", in.raw.c_str());
      std::printf("normalized: '%s' (%zu codepoints), dicSize=%zu, candidates=%zu\n",
                  in.normUtf8.c_str(), in.norm.size(), dicSize, in.cands.size());
      std::printf("  %-3s %-30s %10s %12s %12s %12s %5s %5s %5s  %s\n",
                  "#", "surface", "rnn_score", "engine_lin", "surf_lin",
                  "read_lin", "eRk", "sRk", "rRk", "status");
      for (size_t i = 0; i < in.cands.size(); ++i) {
        const auto& r = in.cands[i];
        std::printf("  %-3zu %-30s %10.5f %12.6f ", i + 1, r.surface.c_str(),
                    (double)r.rnn, (double)r.engineLinear);
        if (r.surfOk) std::printf("%12.6f ", (double)r.surf);
        else std::printf("%12s ", "N/A");
        if (r.readOk) std::printf("%12.6f ", (double)r.read);
        else std::printf("%12s ", "N/A");
        std::printf("%5d %5d %5d  ", r.engineRank,
                    r.surfOk ? r.surfRank : -1, r.readOk ? r.readRank : -1);
        if (!r.surfOk) std::printf("SURF-FAIL(%s) ", r.surfErr.c_str());
        if (!r.readOk) std::printf("READ-FAIL(%s) ", r.readErr.c_str());
        std::printf("\n");
        if (r.surfOk) {
          float d = r.surf - r.engineLinear;
          if (d != 0.0f) {
            std::printf("      SANITY-GATE MISMATCH: surf=%.9g engine=%.9g diff=%g\n",
                        (double)r.surf, (double)r.engineLinear, (double)d);
            ++stop;
          }
        }
        if (r.engineAllDic && !r.surfOk) {
          std::printf("      SANITY-GATE: engine scored this candidate but the "
                      "surface-based probe failed\n");
          ++stop;
        }
      }
      printOrder(in.cands, &CandRow::engineLinear, &CandRow::engineAllDic,
                 "engine");
      printOrder(in.cands, &CandRow::surf, &CandRow::surfOk, "surface");
      printOrder(in.cands, &CandRow::read, &CandRow::readOk, "reading");

      const char* gold = goldFor(in.raw);
      if (gold != nullptr && gold[0] != '\0') {
        int goldIdx = -1;
        for (size_t i = 0; i < in.cands.size(); ++i) {
          if (in.cands[i].surface == gold) goldIdx = static_cast<int>(i);
        }
        if (goldIdx < 0) {
          std::printf("  GOLD '%s': NOT among the %zu candidates\n", gold,
                      in.cands.size());
        } else {
          const auto& g = in.cands[goldIdx];
          std::printf("  GOLD '%s': engineRank=%d surfRank=%s readRank=%s",
                      gold, g.engineRank,
                      g.surfOk ? std::to_string(g.surfRank).c_str() : "N/A",
                      g.readOk ? std::to_string(g.readRank).c_str() : "N/A");
          std::printf("  (read=%.6f, surf=%.6f, rnn=%.5f)\n",
                      (double)g.read, (double)g.surf, (double)g.rnn);
        }
      }

      // --- part 4: stock top-1 vs gold segmentation ---------------------
      std::printf("  -- stock (in-process, kana input) top-1 --\n");
      if (!in.stock.ok) {
        std::printf("     stock run FAILED / no path\n");
      } else {
        for (size_t i = 0; i < in.stock.path.size(); ++i) {
          const auto& n = in.stock.path[i];
          std::printf("     [%zu] entryPtrRaw=%d surface='%s' linear(at0)=%.6f "
                      "rnn(at1)=%.6f\n",
                      i, n.raw, n.surface.c_str(), (double)n.linear,
                      (double)n.rnn);
        }
        const auto& e = in.stock.eos;
        std::printf("     EOS entryPtrRaw=%d linear(at0)=%.6f rnn(at1)=%.6f\n",
                    e.raw, (double)e.linear, (double)e.rnn);

        // Validate the reading-based kernel replica against stock's own
        // per-connection linear scores on stock's path (kana input, reading
        // spans == stock spans for this path).
        std::vector<jime::MorphemeId> stockIds;
        bool stockAllDic = true;
        for (const auto& n : in.stock.path) {
          auto it = rawToId.find(n.raw);
          if (it == rawToId.end()) {
            stockAllDic = false;
            break;
          }
          stockIds.push_back(it->second);
        }
        if (stockAllDic) {
          jime::LinearScores ls;
          std::string err;
          if (scoreReadingBased(readStack, dictionary, in.norm, stockIds, &ls,
                                &err)) {
            float maxDiff = 0.0f;
            std::printf("     reading-replica of stock path (validation):\n");
            for (size_t i = 0; i < in.stock.path.size(); ++i) {
              float d = ls.steps[i] - in.stock.path[i].linear;
              maxDiff = std::max(maxDiff, std::fabs(d));
              std::printf("       [%zu] '%s' stock=%.6f replica=%.6f diff=%g\n",
                          i, in.stock.path[i].surface.c_str(),
                          (double)in.stock.path[i].linear, (double)ls.steps[i],
                          (double)d);
            }
            float eosDiff = ls.steps.back() - in.stock.eos.linear;
            maxDiff = std::max(maxDiff, std::fabs(eosDiff));
            std::printf("       EOS stock=%.6f replica=%.6f diff=%g\n",
                        (double)in.stock.eos.linear, (double)ls.steps.back(),
                        (double)eosDiff);
            std::printf("       reading-replica vs stock: %s (max |diff|=%g)\n",
                        maxDiff < 1e-4f ? "PASS" : "MISMATCH", (double)maxDiff);
          } else {
            std::printf("     reading-replica FAILED: %s\n", err.c_str());
          }
        } else {
          std::printf("     reading-replica: stock path has a node outside the "
                      "dictionary id space\n");
        }

        if (gold != nullptr && gold[0] != '\0') {
          int goldIdx = -1;
          for (size_t i = 0; i < in.cands.size(); ++i) {
            if (in.cands[i].surface == gold) goldIdx = static_cast<int>(i);
          }
          if (goldIdx >= 0) {
            const auto& g = in.cands[goldIdx];
            std::vector<int32_t> goldRaws;
            bool goldAllDic = true;
            for (auto id : g.ids) {
              if (static_cast<size_t>(id) >= dictionary.size()) {
                goldAllDic = false;
                break;
              }
              goldRaws.push_back(dictionary.at(id).entryPtrRaw);
            }
            bool same = goldAllDic && goldRaws.size() == in.stock.path.size();
            if (same) {
              for (size_t i = 0; i < goldRaws.size(); ++i) {
                if (goldRaws[i] != in.stock.path[i].raw) same = false;
              }
            }
            std::printf("     gold ids->raws:");
            for (int32_t r : goldRaws) std::printf(" %d", r);
            std::printf("\n     stock raws     :");
            for (const auto& n : in.stock.path) std::printf(" %d", n.raw);
            std::printf("\n     stock kana parse == gold segmentation: %s\n",
                        same ? "YES" : "NO");
            auto canonOf = [&](int32_t raw) -> std::string {
              auto it = rawToId.find(raw);
              if (it == rawToId.end()) return "?";
              StringPiece s = dictionary.surface(it->second);
              return std::string(s.data(), s.size());
            };
            std::string stockCanon;
            for (const auto& n : in.stock.path) stockCanon += canonOf(n.raw);
            std::printf("     stock canonical rendering: '%s'\n",
                        stockCanon.c_str());
            std::printf("     gold  surface            : '%s'\n", gold);
            auto recInfo = [&](jime::MorphemeId id) -> std::string {
              const auto& m = dictionary.at(id);
              StringPiece s = dictionary.surface(id);
              StringPiece r = dictionary.reading(id);
              char buf[256];
              std::snprintf(buf, sizeof(buf),
                            "id=%zu raw=%d surface='%.*s' reading='%.*s' "
                            "pos=%u subpos=%u conjType=%u conjForm=%u",
                            (size_t)id, m.entryPtrRaw, (int)s.size(), s.data(),
                            (int)r.size(), r.data(), m.pos, m.subpos,
                            m.conjType, m.conjForm);
              return std::string(buf);
            };
            std::printf("     stock records:\n");
            for (auto id : stockIds) {
              std::printf("       %s\n", recInfo(id).c_str());
            }
            std::printf("     gold records:\n");
            for (auto id : g.ids) {
              if (static_cast<size_t>(id) < dictionary.size()) {
                std::printf("       %s\n", recInfo(id).c_str());
              }
            }
          } else {
            std::printf("     gold not in candidate set; cannot compare\n");
          }
        }
      }
    }
  }

  std::printf("\nprobe verdict: %s\n", stop == 0 ? "GATE-PASS" : "STOP");
  return stop == 0 ? 0 : 1;
}
