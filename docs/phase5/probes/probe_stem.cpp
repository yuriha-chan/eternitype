// probe_stem: fact-finding for 和語動詞 stem entries (surface=走 reading=はし).
// Enumerates the shipped jumandic model through MorphemeDictionary and dumps
// every dictionary field for selected records plus signature statistics.
//
// Build: standard probe recipe (see docs/phase5/probes), links
// src/dictionary/morphemes.cpp + libjpp group.

#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/dic/dic_entries.h"
#include "core/dic/dictionary.h"
#include "core/env.h"
#include "eternitype/morphemes.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumanpp_args.h"

namespace core = jumanpp::core;
namespace dic = jumanpp::core::dic;
using jumanpp::StringPiece;
using eternitype::Morpheme;
using eternitype::MorphemeDictionary;

static std::string sp2s(StringPiece sp) { return std::string(sp.begin(), sp.end()); }

struct Exec : public jumanpp::jumandic::JumanppExec {
  using JumanppExec::JumanppExec;
  core::JumanppEnv* envPtr() { return &env; }
};

static void dumpFields(const dic::DictionaryHolder& d, const dic::DicEntryBuffer& buf) {
  auto feats = buf.features();
  const auto& fh = d.fields();
  for (size_t i = 0; i < fh.totalFields(); ++i) {
    const auto& f = fh.at((jumanpp::i32)i);
    if (f.idxInEntry < 0 || f.idxInEntry >= (jumanpp::i32)feats.size()) continue;
    std::printf("      %-14s idx=%d raw=%d ", sp2s(f.name).c_str(), f.idxInEntry,
                feats[f.idxInEntry]);
    if (f.columnType == core::spec::FieldType::String) {
      StringPiece s;
      if (f.strings.readAt(feats[f.idxInEntry], &s)) {
        std::printf("str='%s'", sp2s(s).c_str());
      }
    }
    std::printf("\n");
  }
}

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s MODEL\n", argv[0]);
    return 2;
  }
  Exec exec;
  jumanpp::jumandic::JumanppConf conf;
  conf.modelFile = argv[1];
  conf.rnnConfig.nceBias = 5.62844432562f;
  conf.rnnConfig.unkConstantTerm = -3.4748115191f;
  conf.rnnConfig.unkLengthPenalty = -2.92994951022f;
  conf.rnnConfig.perceptronWeight = 1.0f;
  conf.rnnConfig.rnnWeight = 0.0176f;
  if (!exec.init(conf).isOk()) {
    std::fprintf(stderr, "init FAILED\n");
    return 2;
  }
  core::JumanppEnv* env = exec.envPtr();
  const dic::DictionaryHolder& d = env->coreHolder()->dic();

  const auto& fh = d.fields();
  std::printf("total fields = %zu\n", fh.totalFields());
  for (size_t i = 0; i < fh.totalFields(); ++i) {
    const auto& f = fh.at((jumanpp::i32)i);
    std::printf("  field[%zu] %-14s type=%d idxInEntry=%d\n", i,
                sp2s(f.name).c_str(), (int)f.columnType, f.idxInEntry);
  }

  MorphemeDictionary md;
  auto st = MorphemeDictionary::load(env, &md);
  if (!st.isOk()) {
    std::fprintf(stderr, "MorphemeDictionary::load FAILED\n");
    return 2;
  }
  std::printf("total morphemes = %zu\n", md.size());

  std::set<std::string> targets = {"走", "貼", "食", "聞", "食う",
                                   "走る", "貼る", "食べる", "聞く"};
  for (size_t i = 0; i < md.size(); ++i) {
    std::string surf = sp2s(md.surface(i));
    if (!targets.count(surf)) continue;
    const Morpheme& m = md.at(i);
    std::printf("\n== id=%zu surface='%s' reading='%s' baseform='%s'\n", i,
                surf.c_str(), sp2s(md.reading(i)).c_str(),
                sp2s(md.baseform(i)).c_str());
    std::printf("   entryPtrRaw=%d pos=%u subpos=%u conjType=%u conjForm=%u "
                "(ptr pos=%d sub=%d ct=%d cf=%d)\n",
                m.entryPtrRaw, m.pos, m.subpos, m.conjType, m.conjForm,
                m.posPtr, m.subposPtr, m.conjTypePtr, m.conjFormPtr);
    dic::DicEntryBuffer buf;
    if (d.entries().fillBuffer(core::EntryPtr{m.entryPtrRaw}, &buf)) {
      dumpFields(d, buf);
      auto data = buf.data();
      std::printf("   data.num=%u:", (unsigned)data.size());
      for (size_t k = 0; k < data.size(); ++k) std::printf(" %d", data[k]);
      std::printf("\n");
    }
  }

  const dic::DictionaryField* posF = d.fieldByName(StringPiece("pos"));
  const dic::DictionaryField* subposF = d.fieldByName(StringPiece("subpos"));
  const dic::DictionaryField* conjformF = d.fieldByName(StringPiece("conjform"));
  const dic::DictionaryField* conjtypeF = d.fieldByName(StringPiece("conjtype"));
  const dic::DictionaryField* readingF = d.fieldByName(StringPiece("reading"));

  auto fieldStr = [](const dic::DictionaryField* f, int32_t ptr) {
    StringPiece s;
    if (f != nullptr && ptr >= 0 && f->strings.readAt(ptr, &s)) return sp2s(s);
    return std::string("<bad>");
  };

  size_t nStem = 0, nStemNonVerb = 0, nVerb = 0, nStemSurfEqReading = 0;
  size_t nVerbStem = 0, nVerbStemKanjiSurf = 0, nVerbStemSurfEqRead = 0;
  std::map<jumanpp::u32, size_t> resolvedCfForStem, resolvedPosForStem;
  std::map<jumanpp::u32, size_t> resolvedCfAll;
  std::map<std::string, size_t> rawCfByResolved1;
  std::map<std::string, size_t> stemByConjType, posByConjformStem;
  std::map<std::string, size_t> conjformHist;
  std::vector<size_t> stemSamples;
  std::vector<std::string> seenConjTypes;
  for (size_t i = 0; i < md.size(); ++i) {
    const Morpheme& m = md.at(i);
    std::string pos = fieldStr(posF, m.posPtr);
    std::string cf = fieldStr(conjformF, m.conjFormPtr);
    std::string ct = fieldStr(conjtypeF, m.conjTypePtr);
    conjformHist[cf]++;
    resolvedCfAll[m.conjForm]++;
    if (m.conjForm == 1) rawCfByResolved1[cf]++;
    if (pos == "動詞") ++nVerb;
    if (cf == "語幹") {
      ++nStem;
      resolvedCfForStem[m.conjForm]++;
      resolvedPosForStem[m.pos]++;
      if (pos != "動詞") ++nStemNonVerb;
      if (pos == "動詞") {
        ++nVerbStem;
        if (sp2s(md.surface(i)) != sp2s(md.reading(i))) ++nVerbStemKanjiSurf;
        if (sp2s(md.surface(i)) == sp2s(md.reading(i))) ++nVerbStemSurfEqRead;
      }
      stemByConjType[ct]++;
      posByConjformStem[pos]++;
      if (sp2s(md.surface(i)) == sp2s(md.reading(i))) ++nStemSurfEqReading;
      bool haveCt = false;
      for (auto& x : seenConjTypes)
        if (x == ct) haveCt = true;
      const bool kanjiSurface = sp2s(md.surface(i)) != sp2s(md.reading(i));
      if (pos == "動詞" && kanjiSurface && !haveCt && stemSamples.size() < 20) {
        seenConjTypes.push_back(ct);
        stemSamples.push_back(i);
      }
    }
  }
  std::printf("\n== signature stats ==\n");
  std::printf("verbs(pos='動詞')=%zu conjform='語幹' total=%zu nonVerbWithStem=%zu "
              "stemSurfEqReading=%zu\n",
              nVerb, nStem, nStemNonVerb, nStemSurfEqReading);
  std::printf("stem by pos: ");
  for (auto& kv : posByConjformStem) std::printf("[%s]=%zu ", kv.first.c_str(), kv.second);
  std::printf("\n");
  std::printf("verb-stem total=%zu kanjiSurface(surf!=read)=%zu surf==read=%zu\n",
              nVerbStem, nVerbStemKanjiSurf, nVerbStemSurfEqRead);
  std::printf("resolved conjForm id histogram (raw cf='語幹'): ");
  for (auto& kv : resolvedCfForStem) std::printf("[%u]=%zu ", kv.first, kv.second);
  std::printf("\nresolved pos id histogram (raw cf='語幹'): ");
  for (auto& kv : resolvedPosForStem) std::printf("[%u]=%zu ", kv.first, kv.second);
  std::printf("\nresolved conjForm id histogram (ALL records): ");
  for (auto& kv : resolvedCfAll) std::printf("[%u]=%zu ", kv.first, kv.second);
  std::printf("\nraw conjform strings that resolve to id 1: ");
  for (auto& kv : rawCfByResolved1)
    std::printf("[%s]=%zu ", kv.first.c_str(), kv.second);
  std::printf("\nstem by conjtype:\n");
  for (auto& kv : stemByConjType) std::printf("  %-14s %zu\n", kv.first.c_str(), kv.second);
  std::printf("conjform histogram:\n");
  for (auto& kv : conjformHist) std::printf("  %-10s %zu\n", kv.first.c_str(), kv.second);

  std::printf("\n== 語幹 samples (one per conjtype) ==\n");
  for (size_t i : stemSamples) {
    const Morpheme& m = md.at(i);
    std::printf("  id=%zu surf='%s' read='%s' base='%s' ct='%s' cf='%s' pos='%s'\n",
                i, sp2s(md.surface(i)).c_str(), sp2s(md.reading(i)).c_str(),
                sp2s(md.baseform(i)).c_str(), fieldStr(conjtypeF, m.conjTypePtr).c_str(),
                fieldStr(conjformF, m.conjFormPtr).c_str(),
                fieldStr(posF, m.posPtr).c_str());
  }
  return 0;
}
