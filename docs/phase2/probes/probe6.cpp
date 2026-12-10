// probe6 — Unit 6 planning facts (lead investigation):
//  (1) the stock unk node's entryData features row (values per field index)
//  (2) the exact RnnReprBuilder key reprOf builds for it (hex dump)
//  (3) which candidate surfaces hit/miss the unkIndex under the reprOf key
//      shape, so Unit 6's resolveUnknownId tests have both a hit and miss
// Based on probe5 Part 3 (verbatim walk) — see /tmp/opencode/probe5.cpp.
#include <cinttypes>
#include <cstdio>
#include <string>
#include <vector>

#include "core/analysis/analysis_result.h"
#include "core/analysis/analyzer_impl.h"
#include "core/analysis/output.h"
#include "core/analysis/rnn_id_resolver.h"
#include "core/dic/darts_trie.h"
#include "core/env.h"
#include "core/impl/model_format.h"
#include "jumandic/shared/jumandic_env.h"
#include "rnn/mikolov_rnn.h"
#include "util/serialization.h"

using namespace jumanpp;
using namespace jumanpp::core::analysis;

static const char* MODEL =
    "/workspace/jumanpp-ime/third_party/jumanpp/model/jumandic.jppmdl";

// Mirror of RnnModelHeader serialization (probe5 lines 42–67).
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

static void dumpKey(const char* label, const StringPiece& repr) {
  std::printf("  key(%s) len=%zu:", label, repr.size());
  for (auto b : repr) std::printf(" %02x", (unsigned char)b);
  std::printf("  [");
  std::string s{repr.begin(), repr.end()};
  std::printf("%s", s.c_str());
  std::printf("]\n");
}

int main() {
  std::string modelPath{MODEL};
  core::JumanppEnv env;
  auto st = env.loadModel(modelPath);
  if (!st) return 1;
  auto mi = env.modelInfoCopy();
  const auto* p = mi.firstPartOf(core::model::ModelPartKind::Rnn);
  ProbeRnnHeader hdr{};
  {
    util::serialization::Loader l{p->data[0]};
    if (!l.load(&hdr)) return 1;
  }
  core::dic::DoubleArray knownIdx;
  if (!knownIdx.loadFromMemory(p->data[1])) return 1;
  core::dic::DoubleArray unkIdx;
  if (!unkIdx.loadFromMemory(p->data[2])) return 1;

  // ---------- (1)+(2) unk node features + reprOf key ----------
  jumandic::JumanppExec exec;
  jumandic::JumanppConf conf;
  conf.modelFile = modelPath;
  conf.rnnConfig.nceBias = 5.62844432562f;
  conf.rnnConfig.unkConstantTerm = -3.4748115191f;
  conf.rnnConfig.unkLengthPenalty = -2.92994951022f;
  conf.rnnConfig.perceptronWeight = 1.0f;
  conf.rnnConfig.rnnWeight = 0.0176f;
  st = exec.init(conf);
  if (!st) return 1;

  const char* inputs[] = {"ぴぽぱぺぽをよんだ", "んんん"};
  for (auto* input : inputs) {
    std::printf("### input = %s\n", input);
    st = exec.analyze(std::string{input});
    if (!st) return 1;
    auto* analyzer = exec.analyzerPtr();
    const auto* lat = analyzer->impl()->lattice();
    AnalysisResult ar;
    if (!ar.reset(*analyzer)) return 1;
    AnalysisPath path;
    if (!ar.fillTop1(&path)) return 1;
    const auto& om = analyzer->output();
    StringField surfF;
    om.stringField("surface", &surfF);
    ConnectionPtr c;
    while (path.nextBoundary()) {
      while (path.nextNode(&c)) {
        NodeWalker walker;
        std::string surf = "<locate-failed>";
        if (om.locate(c.latticeNodePtr(), &walker) && walker.isSuccess()) {
          surf = surfF[walker].str();
        }
        auto* bndPtr = lat->boundary(c.boundary);
        auto* starts = bndPtr->starts();
        auto& ninfo = starts->nodeInfo().at(size_t(c.right));
        if (ninfo.entryPtr().isDic()) continue;  // dic nodes only
        auto values = starts->entryData().row(size_t(c.right));
        std::printf("UNK node surface=%s cps=%d features[%zu]:", surf.c_str(),
                    ninfo.numCodepoints(), values.size());
        for (auto v : values) std::printf(" %" PRId32, v);
        std::printf("\n");
        // reprOf for the unk node, exactly probe5 Part 4
        core::analysis::rnn::RnnReprBuilder bldr;
        for (auto fld : hdr.fields) {
          i32 v = values.at(fld);
          if (v >= 0) {
            bldr.addInt(v);
          } else {
            bldr.addString(surf);
          }
        }
        dumpKey("reprOf", bldr.repr());
        auto trav = unkIdx.traversal();
        auto tr = trav.step(bldr.repr());
        std::printf("  unkIndex step: %s value=%d\n",
                    tr == core::dic::TraverseStatus::Ok ? "OK" : "MISS",
                    tr == core::dic::TraverseStatus::Ok ? trav.value() : -1);
      }
    }
  }

  // ---------- (3) candidate probes against unkIndex ----------
  // Key shape hypotheses for a runtime unknown with only `surface` available:
  //  K1: reprOf-like: addString(surface) for EVERY rnn field (all "negative")
  //  K2: single addString(surface) (one field only)
  //  K3: length varint + raw surface bytes (the CodedBuffer addString form)
  struct Cand {
    const char* surface;
  };
  const Cand cands[] = {
      {"ぴ"}, {"ぽ"}, {"ん"}, {"ン"}, {"ア"}, {"ー"}, {"ヴ"},
      {"ぴぽぱぺぽをよんだ"}, {"ひらがな"}, {"未知語"}, {"カタカナ"},
      {"<unk>"}, {"xyz"}, {"あ"}, {"𠮷"}};
  for (auto& cd : cands) {
    std::string s{cd.surface};
    // K1: one addString per field
    core::analysis::rnn::RnnReprBuilder b1;
    for (size_t f = 0; f < hdr.fields.size(); ++f) b1.addString(s);
    auto t1 = unkIdx.traversal();
    auto r1 = t1.step(b1.repr());
    // K2: single addString
    core::analysis::rnn::RnnReprBuilder b2;
    b2.addString(s);
    auto t2 = unkIdx.traversal();
    auto r2 = t2.step(b2.repr());
    std::printf("cand %-24s K1=%-4s K2=%-4s\n", s.c_str(),
                r1 == core::dic::TraverseStatus::Ok ? "HIT" : "miss",
                r2 == core::dic::TraverseStatus::Ok ? "HIT" : "miss");
    if (r1 == core::dic::TraverseStatus::Ok) {
      std::printf("  K1 value=%d\n", t1.value());
      dumpKey("K1", b1.repr());
    }
    if (r2 == core::dic::TraverseStatus::Ok) {
      std::printf("  K2 value=%d\n", t2.value());
      dumpKey("K2", b2.repr());
    }
  }

  std::printf("fields =");
  for (auto f : hdr.fields) std::printf(" %u", f);
  std::printf("  unkIdx=%d\n", hdr.unkIdx);
  return 0;
}
