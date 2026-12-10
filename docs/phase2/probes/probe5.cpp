// Phase 2 pre-investigation probe (design §9 / §17.2 groundwork).
// 1) Parse the RNN model part of jumandic.jppmdl with jpp's own serialization.
// 2) Build a standalone adapter: own DoubleArray (known/unk index), MikolovRnn,
//    embeddings, BOS state; replicate the C-constant chain of the stock load path.
// 3) Run the stock pipeline (JumanppExec = the shipped binary's own code path)
//    with the exact conf.in flags; extract the top-1 path + raw per-connection
//    scores + EOS score from the lattice.
// 4) Score the same morpheme sequence with the standalone adapter step chain
//    and compare against the stock raw RNN scores.
// EMPIRICALLY SETTLED (earlier runs): stock effective C = nceBias (5.62844...);
// AnalysisPath walk yields FORWARD (BOS->EOS) order; known-node chain matches
// stock bit-exactly (diff=0. This run adds: unknown-node key path (reprOf
// addString / unkIndex / unkId scoring exception) via a gibberish input.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/analysis/analysis_result.h"
#include "core/analysis/analyzer_impl.h"
#include "core/analysis/rnn_id_resolver.h"
#include "core/analysis/rnn_scorer.h"
#include "core/dic/darts_trie.h"
#include "core/env.h"
#include "core/impl/model_format.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumanpp_args.h"
#include "rnn/mikolov_rnn.h"
#include "util/cfg.h"
#include "util/serialization.h"

using namespace jumanpp;
using namespace jumanpp::core::analysis;

static const char* MODEL =
    "/workspace/jumanpp-ime/third_party/jumanpp/model/jumandic.jppmdl";

// Mirror of RnnModelHeader serialization in rnn_scorer_gbeam.cc (field order
// must match exactly; member types identical so SerializeImpl dispatches the
// same).
struct ProbeRnnHeader {
  core::analysis::rnn::RnnInferenceConfig config;
  i32 unkIdx;
  std::vector<u32> fields;
  jumanpp::rnn::mikolov::MikolovRnnModelHeader rnnHeader;
};

template <typename Arch>
void Serialize(Arch& a, ProbeRnnHeader& o) {
  a & o.config.nceBias;
  a & o.config.unkConstantTerm;
  a & o.config.unkLengthPenalty;
  a & o.config.perceptronWeight;
  a & o.config.rnnWeight;
  a & o.config.eosSymbol;
  a & o.config.unkSymbol;
  a & o.config.rnnFields;
  a & o.config.fieldSeparator;
  a & o.unkIdx;
  a & o.fields;
  a & o.rnnHeader.layerSize;
  a & o.rnnHeader.maxentOrder;
  a & o.rnnHeader.maxentSize;
  a & o.rnnHeader.vocabSize;
  a & o.rnnHeader.nceLnz;
}

static void printCfg(const char* name, const util::Cfg<float>& c) {
  std::printf("  %s = %.8g (defined=%d)\n", name, c.value(),
              c.defined() ? 1 : 0);
}

int main() {
  std::string modelPath{MODEL};
  // ---------- Part 1+2: standalone parse & adapter construction ----------
  core::JumanppEnv env;
  auto st = env.loadModel(modelPath);
  if (!st) {
    std::printf("loadModel failed: %s\n", st.message().str().c_str());
    return 1;
  }
  auto mi = env.modelInfoCopy();
  const auto* p = mi.firstPartOf(core::model::ModelPartKind::Rnn);
  if (p == nullptr) {
    std::printf("no RNN part\n");
    return 1;
  }
  std::printf("RNN part: blobs=%zu\n", p->data.size());

  ProbeRnnHeader hdr{};
  {
    util::serialization::Loader l{p->data[0]};
    if (!l.load(&hdr)) {
      std::printf("header parse FAILED\n");
      return 1;
    }
  }
  std::printf("parsed RNN header:\n");
  printCfg("nceBias", hdr.config.nceBias);
  printCfg("unkConstantTerm", hdr.config.unkConstantTerm);
  printCfg("unkLengthPenalty", hdr.config.unkLengthPenalty);
  printCfg("perceptronWeight", hdr.config.perceptronWeight);
  printCfg("rnnWeight", hdr.config.rnnWeight);
  std::printf("  eosSymbol = %s unkSymbol = %s\n",
              hdr.config.eosSymbol.value().c_str(),
              hdr.config.unkSymbol.value().c_str());
  std::printf("  unkIdx = %d\n", hdr.unkIdx);
  std::printf("  fields (resolver targets) = ");
  for (auto f : hdr.fields) std::printf("%u ", f);
  std::printf("\n  rnnHeader: layerSize=%u maxentOrder=%u maxentSize=%llu "
              "vocabSize=%llu nceLnz=%.8g\n",
              hdr.rnnHeader.layerSize, hdr.rnnHeader.maxentOrder,
              (unsigned long long)hdr.rnnHeader.maxentSize,
              (unsigned long long)hdr.rnnHeader.vocabSize,
              hdr.rnnHeader.nceLnz);

  // known/unk double arrays from blobs
  core::dic::DoubleArray knownIdx;
  if (!knownIdx.loadFromMemory(p->data[1])) {
    std::printf("knownIndex load FAILED\n");
    return 1;
  }
  core::dic::DoubleArray unkIdx;
  if (!unkIdx.loadFromMemory(p->data[2])) {
    std::printf("unkIndex load FAILED\n");
    return 1;
  }
  std::printf("double arrays loaded (known/unk)\n");

  auto L = hdr.rnnHeader.layerSize;
  auto V = hdr.rnnHeader.vocabSize;
  util::ArraySlice<float> rnnMatrix{
      reinterpret_cast<const float*>(p->data[3].data()),
      size_t(L) * size_t(V)};
  util::ArraySlice<float> maxentW{
      reinterpret_cast<const float*>(p->data[6].data()),
      size_t(hdr.rnnHeader.maxentSize)};
  jumanpp::rnn::mikolov::MikolovRnn rnn;
  if (!rnn.init(hdr.rnnHeader, rnnMatrix, maxentW)) {
    std::printf("rnn init FAILED\n");
    return 1;
  }
  std::printf("C after init (=nceLnz): %.8g\n", rnn.nceConstant());

  // replicate RnnScorerGbeamFactory::load line 465: rnnWeight override
  if (hdr.config.rnnWeight.defined()) {
    rnn.setNceConstant(hdr.config.rnnWeight);
  }
  // replicate the shipped CLI behavior: setRnnConfig(nceBias) after load.
  const float kStockNceBias = 5.62844432562f;
  rnn.setNceConstant(kStockNceBias);
  std::printf("C after CLI-equivalent (=nceBias): %.8g  <== stock effective C\n",
              rnn.nceConstant());

  // embeddings
  util::ConstSliceable<float> embeddings{
      util::ArraySlice<float>{
          reinterpret_cast<const float*>(p->data[4].data()), size_t(V) * L},
      L, static_cast<size_t>(V)};
  util::ConstSliceable<float> nceEmbeddings{
      util::ArraySlice<float>{
          reinterpret_cast<const float*>(p->data[5].data()), size_t(V) * L},
      L, static_cast<size_t>(V)};

  // BOS state: sigmoid(W^T * 0 + emb[0]) — replicate computeBosState(0)
  std::vector<float> zeros(L, 0.0f);
  std::vector<float> bos(L);
  {
    util::ConstSliceable<float> zeroCtx{
        util::ArraySlice<float>{zeros.data(), zeros.size()}, L, 1};
    util::ConstSliceable<float> emb0{embeddings.row(0), L, 1};
    util::Sliceable<float> out{
        util::MutableArraySlice<float>{bos.data(), bos.size()}, L, 1};
    jumanpp::rnn::mikolov::ParallelContextData pcd{zeroCtx, emb0, out};
    rnn.computeNewParCtx(&pcd);
  }
  std::printf("bosState computed (first 3: %.6f %.6f %.6f)\n", bos[0], bos[1],
              bos[2]);

  // ---------- Part 3: stock pipeline (exec initialized ONCE) ----------
  jumandic::JumanppExec exec;
  jumandic::JumanppConf conf;
  conf.modelFile = std::string{MODEL};
  // exact jumandic.conf.in flags
  conf.rnnConfig.nceBias = 5.62844432562f;
  conf.rnnConfig.unkConstantTerm = -3.4748115191f;
  conf.rnnConfig.unkLengthPenalty = -2.92994951022f;
  conf.rnnConfig.perceptronWeight = 1.0f;
  conf.rnnConfig.rnnWeight = 0.0176f;
  st = exec.init(conf);
  if (!st) {
    std::printf("JumanppExec init failed: %s\n", st.message().str().c_str());
    return 1;
  }

  int maxentCtx = int(hdr.rnnHeader.maxentOrder) - 1;
  std::printf("maxent context size = %d\n", maxentCtx);

  // Per-input: stock analyze + path walk + our chain comparison.
  auto runOne = [&](const char* input) -> bool {
    std::printf("\n########## input = %s ##########\n", input);
    st = exec.analyze(std::string{input});
    if (!st) {
      std::printf("analyze failed: %s\n", st.message().str().c_str());
      return false;
    }
    std::printf("=== stock output ===\n%s\n=== end stock output ===\n",
                exec.output().str().c_str());

    auto* analyzer = exec.analyzerPtr();
    const auto* lat = analyzer->impl()->lattice();
    auto nbnd = lat->createdBoundaryCount();

    // EOS connection (best into EOS), copied from AnalysisPath::fillIn
    auto* lastOne = lat->boundary(nbnd - 1);
    auto* lastStart = lastOne->starts();
    ConnectionPtr eosPtr = lastStart->beamData().at(0).ptr;

    AnalysisResult ar;
    if (!ar.reset(*analyzer)) {
      std::printf("AnalysisResult reset failed\n");
      return false;
    }
    AnalysisPath path;
    if (!ar.fillTop1(&path)) {
      std::printf("fillTop1 failed\n");
      return false;
    }

    const auto& om = analyzer->output();
    StringField surfF;
    if (!om.stringField("surface", &surfF)) {
      std::printf("stringField failed\n");
      return false;
    }

    struct StockNode {
      std::string surface;
      float scoreFeat;
      float scoreRnn;
      std::vector<i32> features;  // entryData row (same as resolveId sees)
      i32 numCps;                 // from NodeInfo::numCodepoints()
      bool isDic;                 // EntryPtr::isDic()
    };
    std::vector<StockNode> stockNodes;  // forward order (BOS->EOS)
    ConnectionPtr c;
    while (path.nextBoundary()) {
      while (path.nextNode(&c)) {
        StockNode n;
        NodeWalker walker;
        if (om.locate(c.latticeNodePtr(), &walker) && walker.isSuccess()) {
          n.surface = surfF[walker].str();
        } else {
          n.surface = "<locate-failed>";
        }
        // exact same data the stock resolver used (resolveId, rnn_id_resolver.cc:284-288)
        auto* bndPtr = lat->boundary(c.boundary);
        auto* starts = bndPtr->starts();
        auto& ninfo = starts->nodeInfo().at(size_t(c.right));
        n.isDic = ninfo.entryPtr().isDic();
        n.numCps = ninfo.numCodepoints();
        auto values = starts->entryData().row(size_t(c.right));
        n.features.assign(values.begin(), values.end());
        auto raw = lat->boundary(c.boundary)->scores()->forPtr(c);
        n.scoreFeat = raw.at(0);
        n.scoreRnn = raw.at(1);
        stockNodes.push_back(std::move(n));
      }
    }
    auto eosRaw = lat->boundary(eosPtr.boundary)->scores()->forPtr(eosPtr);
    std::printf("EOS raw: feat=%.8g rnn=%.8g\n", eosRaw.at(0), eosRaw.at(1));

    std::printf("=== stock path (forward = BOS->EOS) ===\n");
    for (auto& n : stockNodes) {
      std::printf("  %-12s feat=%9.4f rnn=%.8g %s cps=%d\n", n.surface.c_str(),
                  n.scoreFeat, n.scoreRnn, n.isDic ? "dic" : "UNK", n.numCps);
    }

    // ---------- Part 4: our scoring of the same sequence ----------
    std::printf("=== our chain (forward) vs stock ===\n");
    std::vector<float> state = bos;
    i32 prevId = 0;  // BOS id
    bool allOk = true;
    int unkSeen = 0;
    for (auto& n : stockNodes) {
      // build vocab key exactly like RnnIdResolver::reprOf:
      // features.at(fld) >= 0 -> addInt(feature); negative -> addString(surface)
      core::analysis::rnn::RnnReprBuilder bldr;
      for (auto fld : hdr.fields) {
        i32 v = n.features.at(fld);
        if (v >= 0) {
          bldr.addInt(v);
        } else {
          bldr.addString(n.surface);
        }
      }
      // resolution exactly like RnnIdContainer::resolveId:
      // dic -> knownIndex (miss -> unkId); unk -> unkIndex (miss -> unkId)
      i32 id;
      if (n.isDic) {
        auto trav = knownIdx.traversal();
        if (trav.step(bldr.repr()) == core::dic::TraverseStatus::Ok) {
          id = trav.value();
        } else {
          id = hdr.unkIdx;
          std::printf("  [%s] DIC KNOWN-MISS -> unkId %d\n", n.surface.c_str(),
                      id);
        }
      } else {
        unkSeen += 1;
        auto trav = unkIdx.traversal();
        if (trav.step(bldr.repr()) == core::dic::TraverseStatus::Ok) {
          id = trav.value();
          std::printf("  [%s] UNK resolved via unkIndex -> id %d\n",
                      n.surface.c_str(), id);
        } else {
          id = hdr.unkIdx;
        }
      }

      // non-destructive check inputs
      std::vector<float> stateBefore = state;

      float score = 0.f;
      if (id == hdr.unkIdx) {
        // unk exception, rnn_scorer_gbeam.cc:237-239:
        // score = unkConstantTerm + unkLengthPenalty * numCodepoints
        score = hdr.config.unkConstantTerm.value() +
                hdr.config.unkLengthPenalty.value() * float(n.numCps);
      } else {
        // score via applyParallel
        std::vector<i32> ctxIds(size_t(maxentCtx > 0 ? maxentCtx : 1), prevId);
        int ctxLen = maxentCtx > 0 ? maxentCtx : 1;
        std::vector<i32> rightIds{id};
        util::ConstSliceable<i32> ctxSlice{
            util::ArraySlice<i32>{ctxIds.data(), size_t(ctxLen)},
            size_t(ctxLen), 1};
        util::ArraySlice<i32> rightSlice{rightIds.data(), 1};
        util::ConstSliceable<float> ctx{
            util::ArraySlice<float>{state.data(), state.size()}, L, 1};
        auto nceRow = nceEmbeddings.row(size_t(id < 0 ? 0 : id));
        util::ConstSliceable<float> nce{nceRow, L, 1};
        util::MutableArraySlice<float> out{&score, 1};
        jumanpp::rnn::mikolov::ParallelStepData psd{ctxSlice, rightSlice, ctx,
                                                   nce, out};
        rnn.applyParallel(&psd);
      }

      // state update (always advances via embeddings.row(id), incl. unkId)
      std::vector<float> next(L);
      {
        util::ConstSliceable<float> ctx{
            util::ArraySlice<float>{state.data(), state.size()}, L, 1};
        auto embRow = embeddings.row(size_t(id < 0 ? 0 : id));
        util::ConstSliceable<float> emb{embRow, L, 1};
        util::Sliceable<float> outc{
            util::MutableArraySlice<float>{next.data(), next.size()}, L, 1};
        jumanpp::rnn::mikolov::ParallelContextData pcd{ctx, emb, outc};
        rnn.computeNewParCtx(&pcd);
      }

      bool unchanged = std::memcmp(stateBefore.data(), state.data(),
                                   sizeof(float) * state.size()) == 0;

      float diff = std::fabs(score - n.scoreRnn);
      bool ok = diff < 1e-4f;
      if (!ok) allOk = false;
      std::printf("  %-12s id=%-6d ours=%.8g stock=%.8g diff=%.3g %s%s\n",
                  n.surface.c_str(), id, score, n.scoreRnn, diff,
                  ok ? "OK" : "MISMATCH",
                  unchanged ? "" : " STATE-CHANGED!");
      state = next;
      prevId = id;
    }

    // finish = EOS score from final state
    {
      std::vector<i32> ctxIds(size_t(maxentCtx > 0 ? maxentCtx : 1), prevId);
      int ctxLen = maxentCtx > 0 ? maxentCtx : 1;
      std::vector<i32> rightIds{0};
      float score = 0.f;
      util::ConstSliceable<i32> ctxSlice{
          util::ArraySlice<i32>{ctxIds.data(), size_t(ctxLen)}, size_t(ctxLen),
          1};
      util::ArraySlice<i32> rightSlice{rightIds.data(), 1};
      util::ConstSliceable<float> ctx{
          util::ArraySlice<float>{state.data(), state.size()}, L, 1};
      auto nceRow = nceEmbeddings.row(0);
      util::ConstSliceable<float> nce{nceRow, L, 1};
      util::MutableArraySlice<float> out{&score, 1};
      jumanpp::rnn::mikolov::ParallelStepData psd{ctxSlice, rightSlice, ctx,
                                                 nce, out};
      rnn.applyParallel(&psd);
      float diff = std::fabs(score - eosRaw.at(1));
      if (diff > 1e-4f) allOk = false;
      std::printf("  EOS/finish: ours=%.8g stock=%.8g diff=%.3g %s\n", score,
                  eosRaw.at(1), diff, diff <= 1e-4f ? "OK" : "MISMATCH");
    }
    std::printf("input result: %s (unk nodes on path: %d)\n",
                allOk ? "ALL MATCH" : "SOME MISMATCH", unkSeen);
    return allOk;
  };

  bool ok1 = runOne("きょうはいしゃにいく");
  bool ok2 = runOne("ぴぽぱぺぽをよんだ");

  std::printf("\nFINAL: %s\n", (ok1 && ok2) ? "ALL MATCH" : "SOME MISMATCH");
  return (ok1 && ok2) ? 0 : 1;
}
