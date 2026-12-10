// probe8: arbitrate the Unit-5 GREEN deviation — does stock's RNN resolver key the
// known-index trie on the BASEFORM storage position (features.at(5), plan table,
// FieldHolder says idxInEntry 5==baseform) or the READING position (features.at(6),
// the GREEN delegate's empirical swap)? probe5 only saw KANA nodes where
// baseform==reading, so both keys coincide. Kanji inputs make them diverge:
//   医者 -> baseform key gives 2389 (delegate's lookup), reading key gives 59415
// The arbiter is the stock binary itself: replicate reprOf on the stock node's
// OWN entryData row (features.at(hdr.fields)) -> id -> applyParallel score ->
// compare bit-exact vs stock's raw forPtr[1]. Also print the strings stored at
// features.at(5)/at(6) so the semantic column of each slot is visible.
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
#include "core/dic/field_reader.h"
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

int main() {
  std::string modelPath{MODEL};
  core::JumanppEnv env;
  auto st = env.loadModel(modelPath);
  if (!st) {
    std::printf("loadModel failed: %s\n", st.message().str().c_str());
    return 1;
  }

  // FieldHolder semantics: which entryData feature index is baseform / reading?
  const auto& dicH = env.coreHolder()->dic();
  const auto* fBase = dicH.fieldByName(StringPiece("baseform"));
  const auto* fRead = dicH.fieldByName(StringPiece("reading"));
  const auto* fPos = dicH.fieldByName(StringPiece("pos"));
  std::printf("field idxInEntry: baseform=%d reading=%d pos=%d\n",
              fBase->idxInEntry, fRead->idxInEntry, fPos->idxInEntry);

  auto mi = env.modelInfoCopy();
  const auto* p = mi.firstPartOf(core::model::ModelPartKind::Rnn);
  if (p == nullptr) {
    std::printf("no RNN part\n");
    return 1;
  }
  ProbeRnnHeader hdr{};
  {
    util::serialization::Loader l{p->data[0]};
    if (!l.load(&hdr)) {
      std::printf("header parse FAILED\n");
      return 1;
    }
  }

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

  auto L = hdr.rnnHeader.layerSize;
  auto V = hdr.rnnHeader.vocabSize;
  util::ArraySlice<float> rnnMatrix{
      reinterpret_cast<const float*>(p->data[3].data()), size_t(L) * size_t(L)};
  util::ArraySlice<float> maxentW{
      reinterpret_cast<const float*>(p->data[6].data()),
      size_t(hdr.rnnHeader.maxentSize)};
  jumanpp::rnn::mikolov::MikolovRnn rnn;
  if (!rnn.init(hdr.rnnHeader, rnnMatrix, maxentW)) {
    std::printf("rnn init FAILED\n");
    return 1;
  }
  if (hdr.config.rnnWeight.defined()) {
    rnn.setNceConstant(hdr.config.rnnWeight);
  }
  rnn.setNceConstant(5.62844432562f);  // shipped CLI: conf.in --rnn-nce-bias

  util::ConstSliceable<float> embeddings{
      util::ArraySlice<float>{
          reinterpret_cast<const float*>(p->data[4].data()), size_t(V) * L},
      L, static_cast<size_t>(V)};
  util::ConstSliceable<float> nceEmbeddings{
      util::ArraySlice<float>{
          reinterpret_cast<const float*>(p->data[5].data()), size_t(V) * L},
      L, static_cast<size_t>(V)};

  // BOS state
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

  // fBase/fRead/fPos (string readers) are already held from the FieldHolder
  // check above — reuse them for decoding feature slots.

  jumandic::JumanppExec exec;
  jumandic::JumanppConf conf;
  conf.modelFile = std::string{MODEL};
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

  auto runOne = [&](const char* input) -> bool {
    std::printf("\n########## input = %s ##########\n", input);
    st = exec.analyze(std::string{input});
    if (!st) {
      std::printf("analyze failed: %s\n", st.message().str().c_str());
      return false;
    }

    auto* analyzer = exec.analyzerPtr();
    const auto* lat = analyzer->impl()->lattice();
    auto nbnd = lat->createdBoundaryCount();
    auto* lastOne = lat->boundary(nbnd - 1);
    auto* lastStart = lastOne->starts();
    ConnectionPtr eosPtr = lastStart->beamData().at(0).ptr;

    AnalysisResult ar;
    if (!ar.reset(*analyzer)) return false;
    AnalysisPath path;
    if (!ar.fillTop1(&path)) return false;

    const auto& om = analyzer->output();
    StringField surfF;
    if (!om.stringField("surface", &surfF)) return false;

    // collect nodes forward (BOS->EOS)
    struct Node {
      std::string surface;
      float scoreRnn;
      std::vector<i32> features;
      i32 numCps;
      bool isDic;
    };
    std::vector<Node> nodes;
    ConnectionPtr c;
    while (path.nextBoundary()) {
      while (path.nextNode(&c)) {
        Node n;
        NodeWalker walker;
        if (om.locate(c.latticeNodePtr(), &walker) && walker.isSuccess()) {
          n.surface = surfF[walker].str();
        }
        auto* bndPtr = lat->boundary(c.boundary);
        auto* starts = bndPtr->starts();
        auto& ninfo = starts->nodeInfo().at(size_t(c.right));
        n.isDic = ninfo.entryPtr().isDic();
        n.numCps = ninfo.numCodepoints();
        auto values = starts->entryData().row(size_t(c.right));
        n.features.assign(values.begin(), values.end());
        auto raw = lat->boundary(c.boundary)->scores()->forPtr(c);
        n.scoreRnn = raw.at(1);
        nodes.push_back(std::move(n));
      }
    }
    auto eosRaw = lat->boundary(eosPtr.boundary)->scores()->forPtr(eosPtr);
    std::printf("EOS raw: feat=%.8g rnn=%.8g\n", eosRaw.at(0), eosRaw.at(1));

    std::vector<float> state = bos;
    i32 prevId = 0;
    bool allOk = true;
    for (auto& n : nodes) {
      std::printf("  node %-12s %s cps=%d feats=", n.surface.c_str(),
                  n.isDic ? "dic" : "UNK", n.numCps);
      for (auto v : n.features) std::printf("%d ", v);
      std::printf("\n");

      if (n.isDic) {
        // decode the semantic columns of the feature slots
        StringPiece s5, s6, s1;
        if (fBase->strings.readAt(n.features.at(5), &s5) &&
            fRead->strings.readAt(n.features.at(6), &s6) &&
            fPos->strings.readAt(n.features.at(1), &s1)) {
          std::printf("    feat[5]=%d -> \"%s\"   feat[6]=%d -> \"%s\"   "
                      "feat[1]=%d -> \"%s\"\n",
                      n.features.at(5), s5.str().c_str(), n.features.at(6),
                      s6.str().c_str(), n.features.at(1), s1.str().c_str());
        }

        // stock replica: key from features.at(hdr.fields) = {5,1}
        i32 idStock;
        {
          core::analysis::rnn::RnnReprBuilder bldr;
          for (auto fld : hdr.fields) {
            bldr.addInt(n.features.at(fld));
          }
          auto trav = knownIdx.traversal();
          if (trav.step(bldr.repr()) == core::dic::TraverseStatus::Ok) {
            idStock = trav.value();
          } else {
            idStock = hdr.unkIdx;
          }
        }
        // alt wiring: key from {6,1} (reading position instead of baseform)
        i32 idAlt = -1;
        {
          core::analysis::rnn::RnnReprBuilder bldr;
          bldr.addInt(n.features.at(6));
          bldr.addInt(n.features.at(1));
          auto trav = knownIdx.traversal();
          if (trav.step(bldr.repr()) == core::dic::TraverseStatus::Ok) {
            idAlt = trav.value();
          }
        }
        std::printf("    idStock(feat5-baseform)=%d   idAlt(feat6-reading)=%d\n",
                    idStock, idAlt);

        // score with the stock-replica id
        i32 id = idStock;
        float score = 0.f;
        if (id == hdr.unkIdx) {
          score = hdr.config.unkConstantTerm.value() +
                  hdr.config.unkLengthPenalty.value() * float(n.numCps);
          std::printf("    NOTE: stock key MISSED -> unk exception\n");
        } else {
          int ctxLen = maxentCtx > 0 ? maxentCtx : 1;
          std::vector<i32> ctxIds(size_t(ctxLen), prevId);
          std::vector<i32> rightIds{id};
          util::ConstSliceable<i32> ctxSlice{
              util::ArraySlice<i32>{ctxIds.data(), size_t(ctxLen)},
              size_t(ctxLen), 1};
          util::ArraySlice<i32> rightSlice{rightIds.data(), 1};
          util::ConstSliceable<float> ctx{
              util::ArraySlice<float>{state.data(), state.size()}, L, 1};
          auto nceRow = nceEmbeddings.row(size_t(id));
          util::ConstSliceable<float> nce{nceRow, L, 1};
          util::MutableArraySlice<float> out{&score, 1};
          jumanpp::rnn::mikolov::ParallelStepData psd{ctxSlice, rightSlice, ctx,
                                                      nce, out};
          rnn.applyParallel(&psd);
        }
        float diff = std::fabs(score - n.scoreRnn);
        bool ok = diff < 1e-4f;
        if (!ok) allOk = false;
        std::printf("    ours(id=%d)=%.8g stock=%.8g diff=%.3g %s\n", id, score,
                    n.scoreRnn, diff, ok ? "MATCH" : "MISMATCH");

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
        state = next;
        prevId = id;
      } else {
        std::printf("    (unknown node — not part of this arbitration)\n");
      }
    }

    // EOS from the last state
    {
      int ctxLen = maxentCtx > 0 ? maxentCtx : 1;
      std::vector<i32> ctxIds(size_t(ctxLen), prevId);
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
                  eosRaw.at(1), diff, diff <= 1e-4f ? "MATCH" : "MISMATCH");
    }
    return allOk;
  };

  bool ok1 = runOne("医者に行った");
  bool ok2 = runOne("今日は医者に行く");
  std::printf("\nFINAL: %s\n", (ok1 && ok2) ? "ALL MATCH" : "SOME MISMATCH");
  return (ok1 && ok2) ? 0 : 1;
}
