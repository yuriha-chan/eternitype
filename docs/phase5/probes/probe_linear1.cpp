// probe_linear1: Phase A (§12) feasibility probe — manual perceptron re-scoring
// of a FIXED morpheme sequence, bit-compared against the stock lattice's
// per-connection scorer-0 values.
//
// Algorithm (all source-pinned, see docs/phase5/):
//   1. patternsAndUnigramsApply (jumandic codegen) over [n1..nk, EOS]:
//      fills pattern rows (spec.features.pattern.size() u64), t1 state (37
//      u64), t2 state-1 (4 u64) per node, and unigram scores (rotate over
//      valBuf1/valBuf2; valBuf1 must be zero-filled).
//   2. Per connection i: applyBiStep2(p1=pats[i-1]) + applyTriStep2(p1) +
//      applyTriStep3(p2=pats[i-2]) over 1-row state slices (currentElems=1,
//      buffers re-pointed to row i).
//      pats[-1] = pats[-2] = BOS constant row = fill((u32)BOS.rawValue())
//      (LatticeConstructionContext::addBos semantics).
//   3. Connection score = t0[i] + bi + tri  ==  stock forPtr(c).at(0).
//
// Build: standalone probe recipe (memo) with jpp .a group; no eternitype src.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/analysis/analysis_result.h"
#include "core/analysis/analyzer_impl.h"
#include "core/analysis/extra_nodes.h"
#include "core/env.h"
#include "core/features_api.h"
#include "core/impl/feature_impl_types.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumanpp_args.h"
#include "util/memory.hpp"

namespace jana = jumanpp::core::analysis;
namespace jfeat = jumanpp::core::features;

// JumanppExec keeps `env` protected; expose it for manual pipeline access.
struct MyExec : public jumanpp::jumandic::JumanppExec {
  using JumanppExec::JumanppExec;
  const jumanpp::core::JumanppEnv* envPtr() const { return &env; }
};

struct StockNode {
  jumanpp::core::NodeInfo info;
  std::vector<jumanpp::u64> pats;  // stock pattern row
  float linear = 0.f;              // stock connection score at(0)
  std::string surface;             // display only
  jumanpp::u32 bnd = 0;             // lattice boundary of the node
  jumanpp::u16 right = 0;           // node index within the boundary
};

struct StockRun {
  std::vector<StockNode> nodes;  // n1..nk
  std::vector<std::vector<jumanpp::core::NodeInfo>> allNodes;  // per boundary 2..nbnd-1
  jumanpp::u32 eosBnd = 0;
  jumanpp::u16 eosRight = 0;
  jumanpp::core::NodeInfo eosInfo;
  std::vector<jumanpp::u64> eosPats;
  float eosLinear = 0.f;
  jumanpp::u32 nbnd = 0;
  jumanpp::u32 numPatterns = 0;
  jumanpp::u32 numFeatures = 0;
};

static bool runStock(MyExec& exec, const std::string& input, StockRun* out) {
  using namespace jumanpp;
  if (!exec.analyze(input).isOk()) {
    std::fprintf(stderr, "analyze FAILED for %s\n", input.c_str());
    return false;
  }
  auto* analyzer = exec.analyzerPtr();
  const auto* lat = analyzer->impl()->lattice();
  out->nbnd = lat->createdBoundaryCount();
  if (out->nbnd <= 3) return false;  // empty/1-cp shape, no EOS ref
  {
    auto* lmut = const_cast<jana::Lattice*>(lat);
    auto* core = exec.envPtr()->coreHolder();
    std::fprintf(stderr,
                 "DEBUG latCfg: numFeaturePatterns=%u entrySize=%u | "
                 "spec.patterns=%zu spec.ngrams=%zu entries.numFeatures=%zu\n",
                 lmut->config().numFeaturePatterns, lmut->config().entrySize,
                 core->spec().features.pattern.size(),
                 core->spec().features.ngram.size(),
                 core->dic().entries().numFeatures());
  }
  out->numPatterns = exec.envPtr()->coreHolder()->spec().features.pattern.size();
  {
    // Stored pattern rows exclude unigram-only slots (never read back);
    // AnalyzerImpl default storeAllPatterns=false → width = pattern.size()
    // - numUniOnlyPats (verified 14 on the live model).
    const auto& fspec = exec.envPtr()->coreHolder()->spec().features;
    out->numPatterns =
        (u32)(fspec.pattern.size() - (size_t)fspec.numUniOnlyPats);
  }
  out->numFeatures = (u32)exec.envPtr()->coreHolder()->dic().entries().numFeatures();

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
      StockNode n;
      n.bnd = (jumanpp::u32)c.boundary;
      n.right = c.right;
      auto* bnd = lat->boundary(c.boundary);
      auto* starts = bnd->starts();
      n.info = starts->nodeInfo().at(size_t(c.right));
      n.linear = bnd->scores()->forPtr(c).at(0);
      auto pfd = starts->patternFeatureData();
      if (out->nodes.empty()) {
        std::fprintf(stderr,
                     "DEBUG prow.size=%zu right=%u bnd=%d numPats=%u "
                     "row0=%zu nrows=%zu nodes=%d\n",
                     pfd.row((i32)c.right).size(), (unsigned)c.right,
                     (int)c.boundary, out->numPatterns, pfd.row(0).size(),
                     (size_t)0,
                     (int)bnd->localNodeCount());
      }
      auto prow = pfd.row(size_t(c.right));
      n.pats.assign(prow.begin(), prow.end());
      jana::NodeWalker walker;
      if (om.locate(c.latticeNodePtr(), &walker) && walker.isSuccess()) {
        n.surface = surfF[walker].str();
      }
      out->nodes.push_back(std::move(n));
    }
  }

  out->allNodes.resize(out->nbnd);
  for (jumanpp::u32 b = 2; b < out->nbnd; ++b) {
    auto* bb = lat->boundary(b);
    auto infos = bb->starts()->nodeInfo();
    out->allNodes[b].assign(infos.begin(), infos.end());
  }
  jana::ConnectionPtr eosPtr =
      lat->boundary(out->nbnd - 1)->starts()->beamData().at(0).ptr;
  auto* eosBnd = lat->boundary(out->nbnd - 1);
  out->eosBnd = out->nbnd - 1;
  out->eosRight = 0;
  out->eosInfo = eosBnd->starts()->nodeInfo().at(0);
  auto eprow = eosBnd->starts()->patternFeatureData().row(0);
  out->eosPats.assign(eprow.begin(), eprow.end());
  out->eosLinear = eosBnd->scores()->forPtr(eosPtr).at(0);
  return true;
}

static bool manualRescore(MyExec& exec, const StockRun& stock,
                          std::vector<float>* outScores,
                          std::vector<std::vector<jumanpp::u64>>* outPats,
                          std::string* err) {
  using namespace jumanpp;
  auto* env = exec.envPtr();
  auto* core = env->coreHolder();
  const auto& feats = core->features();
  auto* pat = feats.patternStatic.get();
  auto* ngram = feats.ngramPartial;
  if (pat == nullptr || ngram == nullptr) {
    *err = "static features not initialized";
    return false;
  }
  auto* analyzer = exec.analyzerPtr();
  auto* scorer = const_cast<core::analysis::FeatureScorer*>(env->featureScorer());

  const auto numPatterns = stock.numPatterns;
  const auto numFeatures = stock.numFeatures;
  const size_t k = stock.nodes.size();
  const size_t N = k + 1;  // [n1..nk, EOS]

  util::memory::Manager mgr{1 << 20};
  auto pool = mgr.core();
  jfeat::FeatureBuffer fbuf;
  jfeat::AnalysisRunStats stats{(u32)N, (u32)N};
  ngram->allocateBuffers(&fbuf, stats, pool.get());
  util::fill(fbuf.valueBuffer1, 0u);

  // node batch [n1..nk, EOS] — the PROVEN shape (v1): pattern rows
  // bit-identical to stock, connection scores within float noise.
  std::vector<core::NodeInfo> nodeInfos;
  nodeInfos.reserve(N);
  for (const auto& n : stock.nodes) nodeInfos.push_back(n.info);
  nodeInfos.push_back(stock.eosInfo);

  std::vector<i32> entryStore(N * numFeatures);
  util::Sliceable<i32> entryRows{
      util::MutableArraySlice<i32>{entryStore.data(), entryStore.size()},
      numFeatures, N};
  std::vector<u64> patStore(N * numPatterns);
  util::Sliceable<u64> patternMatrix{
      util::MutableArraySlice<u64>{patStore.data(), patStore.size()},
      numPatterns, N};
  std::vector<float> t0(N, 0.f);

  // dictionary + EOS sequence: the analyzer's extra-node context is never
  // dereferenced for these entry kinds; passing it keeps the probe faithful
  // for any future batch composition.
  jfeat::impl::PrimitiveFeatureContext pfc{
      analyzer->impl()->extraNodesContext(), core->dic().fields(),
      core->dic().entries(), analyzer->impl()->input().codepoints()};

  fbuf.currentElems = (u32)N;
  pat->patternsAndUnigramsApply(
      &pfc, util::ArraySlice<core::NodeInfo>{nodeInfos}, entryRows, &fbuf,
      patternMatrix, scorer,
      util::MutableArraySlice<float>{t0.data(), t0.size()});

  const u64 bosRow = static_cast<u32>(core::EntryPtr::BOS().rawValue());
  auto t1Orig = fbuf.t1Buffer;
  auto t21Orig = fbuf.t2Buffer1;
  auto t22Orig = fbuf.t2Buffer2;
  const auto numBigrams = ngram->numBigrams();
  const auto numTrigrams = ngram->numTrigrams();

  outScores->assign(N, 0.f);
  outPats->assign(N, {});
  std::vector<float> res(1, 0.f);
  std::vector<u64> p1row(numPatterns, bosRow);
  std::vector<u64> p2row(numPatterns, bosRow);
  for (size_t i = 0; i < N; ++i) {
    (*outPats)[i].assign(patStore.begin() + i * numPatterns,
                        patStore.begin() + (i + 1) * numPatterns);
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

    fbuf.currentElems = 1;
    fbuf.t1Buffer = util::MutableArraySlice<u64>{
        t1Orig, (i32)(i * numBigrams), (i32)(numBigrams * (N - i))};
    fbuf.t2Buffer1 = util::MutableArraySlice<u64>{
        t21Orig, (i32)(i * numTrigrams), (i32)(numTrigrams * (N - i))};
    fbuf.t2Buffer2 = util::MutableArraySlice<u64>{
        t22Orig, (i32)(i * numTrigrams), (i32)(numTrigrams * (N - i))};

    res[0] = t0[i];
    ngram->applyBiStep2(&fbuf, util::ArraySlice<u64>{p1row}, scorer,
                        util::MutableArraySlice<float>{res.data(), res.size()});
    ngram->applyTriStep2(&fbuf, util::ArraySlice<u64>{p1row});
    ngram->applyTriStep3(&fbuf, util::ArraySlice<u64>{p2row}, scorer,
                         util::MutableArraySlice<float>{res.data(), res.size()});
    (*outScores)[i] = res[0];
  }
  return true;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s MODEL [inputs...]\n", argv[0]);
    return 2;
  }
  const std::string model = argv[1];

  MyExec exec;
  jumanpp::jumandic::JumanppConf conf;
  conf.modelFile = model;
  // shipped conf.in flags (same as score_compat fixture / stock binary)
  conf.rnnConfig.nceBias = 5.62844432562f;
  conf.rnnConfig.unkConstantTerm = -3.4748115191f;
  conf.rnnConfig.unkLengthPenalty = -2.92994951022f;
  conf.rnnConfig.perceptronWeight = 1.0f;
  conf.rnnConfig.rnnWeight = 0.0176f;
  if (!exec.init(conf).isOk()) {
    std::fprintf(stderr, "exec init FAILED\n");
    return 2;
  }
  auto* env = exec.envPtr();
  std::fprintf(stdout, "perceptron weights: %zu\n",
               env->featureScorer()->weights().size());

  std::vector<std::string> inputs = {"今日は医者に行く", "本を読んだ",
                                     "東京大学"};
  for (int i = 2; i < argc; ++i) {
    inputs.push_back(argv[i]);
  }

  int failures = 0;
  for (const auto& input : inputs) {
    StockRun stock;
    if (!runStock(exec, input, &stock)) {
      std::fprintf(stdout, "[%s] stock run FAILED\n", input.c_str());
      ++failures;
      continue;
    }
    std::vector<float> mine;
    std::vector<std::vector<jumanpp::u64>> myPats;
    std::string err;
    if (!manualRescore(exec, stock, &mine, &myPats, &err)) {
      std::fprintf(stdout, "[%s] manual FAILED: %s\n", input.c_str(),
                   err.c_str());
      ++failures;
      continue;
    }

    std::fprintf(stdout, "\n[%s] nbnd=%u nodes=%zu numPatterns=%u\n",
                 input.c_str(), stock.nbnd, stock.nodes.size(),
                 stock.numPatterns);
    int localFail = 0;
    int exactCnt = 0;
    for (size_t i = 0; i < stock.nodes.size(); ++i) {
      const auto& s = stock.nodes[i];
      float diff = mine[i] - s.linear;
      if (diff == 0.f) ++exactCnt;
      bool patEq = myPats[i].size() == s.pats.size() &&
                   std::memcmp(myPats[i].data(), s.pats.data(),
                               s.pats.size() * sizeof(jumanpp::u64)) == 0;
      // gate: score_compat's §17.2 tolerance + bit-exact pattern rows
      if (!(std::fabs(diff) < 1e-4f) || !patEq) ++localFail;
      std::fprintf(stdout,
                   "  %-8s linear stock=%10.6f mine=%10.6f diff=%g pats=%s\n",
                   s.surface.c_str(), s.linear, mine[i], (double)diff,
                   patEq ? "EQ" : "DIFF");
    }
    float eosDiff = mine[stock.nodes.size()] - stock.eosLinear;
    if (eosDiff == 0.f) ++exactCnt;
    bool eosPatEq =
        std::memcmp(myPats[stock.nodes.size()].data(), stock.eosPats.data(),
                    stock.eosPats.size() * sizeof(jumanpp::u64)) == 0;
    if (!(std::fabs(eosDiff) < 1e-4f) || !eosPatEq) ++localFail;
    std::fprintf(stdout,
                 "  EOS      linear stock=%10.6f mine=%10.6f diff=%g pats=%s\n",
                 stock.eosLinear, mine[stock.nodes.size()], (double)eosDiff,
                 eosPatEq ? "EQ" : "DIFF");
    std::fprintf(stdout, "[%s] %s (exact scores: %d/%zu)\n", input.c_str(),
                 localFail == 0 ? "GATE-PASS" : "MISMATCH", exactCnt,
                 stock.nodes.size() + 1);
    failures += localFail;
  }
  std::fprintf(stdout, "\nprobe verdict: %s (%d mismatches)\n",
               failures == 0 ? "PASS" : "FAIL", failures);
  return failures == 0 ? 0 : 1;
}
