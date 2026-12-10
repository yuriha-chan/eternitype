// probe7 — Unit 6 planning facts, round 2:
//  (1) is the unk node's POS feature (field 1) always the same storage ptr
//      (24 = "未知語") across script classes? (subpos differs but is NOT an
//      RNN field, so the RNN key shape may be constant)
//  (2) does the unkIndex HIT for any (surface + varint(1) + varint(pos))
//      stock-shaped key? (candidates: likely training-corpus unknowns)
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
  if (!st) return 1;
  auto mi = env.modelInfoCopy();
  const auto* p = mi.firstPartOf(core::model::ModelPartKind::Rnn);
  ProbeRnnHeader hdr{};
  {
    util::serialization::Loader l{p->data[0]};
    if (!l.load(&hdr)) return 1;
  }
  core::dic::DoubleArray unkIdx;
  if (!unkIdx.loadFromMemory(p->data[2])) return 1;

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

  // ---------- (1) unk-node pos feature across script classes ----------
  const char* inputs[] = {
      "ポポポンポポ",      // katakana (in dic? ポポポ likely unknown)
      "𠮷𠮷𠮷𠮷",          // rare kanji (BMP-ext, surely unknown)
      "ABC123xyz",       // alnum
      "3.14159",         // numbers/punct
      "((-_-))",         // symbols
      "あかさたなはまやらわをん"};
  for (auto* input : inputs) {
    std::printf("### %s\n", input);
    st = exec.analyze(std::string{input});
    if (!st) {
      std::printf("  analyze FAILED\n");
      continue;
    }
    auto* analyzer = exec.analyzerPtr();
    const auto* lat = analyzer->impl()->lattice();
    AnalysisResult ar;
    if (!ar.reset(*analyzer)) continue;
    AnalysisPath path;
    if (!ar.fillTop1(&path)) continue;
    const auto& om = analyzer->output();
    StringField surfF;
    om.stringField("surface", &surfF);
    ConnectionPtr c;
    while (path.nextBoundary()) {
      while (path.nextNode(&c)) {
        NodeWalker walker;
        std::string surf = "?";
        if (om.locate(c.latticeNodePtr(), &walker) && walker.isSuccess()) {
          surf = surfF[walker].str();
        }
        auto* bndPtr = lat->boundary(c.boundary);
        auto* starts = bndPtr->starts();
        auto& ninfo = starts->nodeInfo().at(size_t(c.right));
        if (ninfo.entryPtr().isDic()) {
          std::printf("  dic  %-12s\n", surf.c_str());
          continue;
        }
        auto values = starts->entryData().row(size_t(c.right));
        std::printf("  UNK  %-12s cps=%d feats[0..7]:", surf.c_str(),
                    ninfo.numCodepoints());
        for (auto v : values) std::printf(" %" PRId32, v);
        std::printf("\n");
      }
    }
  }

  // ---------- (2) unkIndex hits with the exact stock key shape ----------
  // key = addString(surface) then addInt(posFeats1) — we probe pos values
  // observed above + the exact stock sequence.
  std::printf("\n=== unkIndex stock-key probes ===\n");
  const char* cands[] = {
      "ポポポンポポ", "𠮷", "ABC", "XYZ", "123", "2020", "iPhone", "NASA",
      "Windows", "Wikipedia", "COVID", "www", "orz", "HP", "TV", "CM",
      "IBM", "gmail", "2ch", "abc", "x", "zzz", "!", "?", "-", "ＡＢＣ",
      "マサチューセッツ", "アインシュタイン", "ボブ", "ジョン"};
  const i32 posValues[] = {24, 25, 26, 27, 28, 30, 40, 78};
  int hits = 0;
  for (auto* cd : cands) {
    std::string s{cd};
    for (i32 pos : posValues) {
      core::analysis::rnn::RnnReprBuilder b;
      b.addString(s);
      b.addInt(pos);
      auto t = unkIdx.traversal();
      if (t.step(b.repr()) == core::dic::TraverseStatus::Ok) {
        std::printf("HIT surface=%s pos=%d -> id=%d\n", s.c_str(), pos,
                    t.value());
        ++hits;
      }
    }
  }
  std::printf("total hits: %d\n", hits);
  return 0;
}
