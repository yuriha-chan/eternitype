// probe_surface: きしゃのきしゃ spurious-prefix investigation.
// Dumps records reachable from ReadingIndex::exactSearch for the segment
// readings, raw surface bytes (hex), and any surface containing U+FF12/U+2212.
// Also verifies the suspicious surface in the raw jpp dictionary trie and
// prints adjacent surface-storage strings around its aligned offset.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/dic/dic_entries.h"
#include "core/dic/dictionary.h"
#include "core/dic/field_reader.h"
#include "core/env.h"
#include "eternitype/morphemes.h"
#include "eternitype/normalize.h"
#include "eternitype/reading_index.h"
#include "jumandic/shared/jumandic_env.h"
#include "jumandic/shared/jumanpp_args.h"

namespace core = jumanpp::core;
namespace dic = jumanpp::core::dic;
using jumanpp::StringPiece;
using eternitype::Morpheme;
using eternitype::MorphemeDictionary;
using eternitype::MorphemeId;

static std::string sp2s(StringPiece sp) { return std::string(sp.begin(), sp.end()); }

static std::string hexBytes(const std::string& s) {
  static const char* h = "0123456789abcdef";
  std::string out;
  for (unsigned char c : s) {
    out += h[c >> 4];
    out += h[c & 0xF];
  }
  return out;
}

struct Exec : public jumanpp::jumandic::JumanppExec {
  using JumanppExec::JumanppExec;
  core::JumanppEnv* envPtr() { return &env; }
};

static void printRecord(const MorphemeDictionary& md, const dic::DictionaryHolder& d,
                        MorphemeId id) {
  const Morpheme& m = md.at(id);
  const dic::DictionaryField* posF = d.fieldByName(StringPiece("pos"));
  const dic::DictionaryField* subF = d.fieldByName(StringPiece("subpos"));
  const dic::DictionaryField* ctF = d.fieldByName(StringPiece("conjtype"));
  const dic::DictionaryField* cfF = d.fieldByName(StringPiece("conjform"));
  auto fs = [](const dic::DictionaryField* f, int32_t p) {
    StringPiece s;
    if (f && p >= 0 && f->strings.readAt(p, &s)) return sp2s(s);
    return std::string("<bad>");
  };
  std::string surf = sp2s(md.surface(id));
  std::string read = sp2s(md.reading(id));
  std::string base = sp2s(md.baseform(id));
  std::printf("    id=%u ptr=%d surf='%s' hex=%s read='%s' base='%s' "
              "pos=%u[%s] sub=%u[%s] ct=%u[%s] cf=%u[%s]\n",
              id, m.entryPtrRaw, surf.c_str(), hexBytes(surf).c_str(),
              read.c_str(), base.c_str(), m.pos, fs(posF, m.posPtr).c_str(),
              m.subpos, fs(subF, m.subposPtr).c_str(), m.conjType,
              fs(ctF, m.conjTypePtr).c_str(), m.conjForm,
              fs(cfF, m.conjFormPtr).c_str());
}

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  Exec exec;
  jumanpp::jumandic::JumanppConf conf;
  conf.modelFile = argv[1];
  conf.rnnConfig.nceBias = 5.62844432562f;
  conf.rnnConfig.unkConstantTerm = -3.4748115191f;
  conf.rnnConfig.unkLengthPenalty = -2.92994951022f;
  conf.rnnConfig.perceptronWeight = 1.0f;
  conf.rnnConfig.rnnWeight = 0.0176f;
  if (!exec.init(conf).isOk()) return 2;
  core::JumanppEnv* env = exec.envPtr();
  const dic::DictionaryHolder& d = env->coreHolder()->dic();

  MorphemeDictionary md;
  if (!MorphemeDictionary::load(env, &md).isOk()) return 2;
  eternitype::ReadingIndex idx;
  if (!eternitype::ReadingIndex::build(md, &idx).isOk()) return 2;
  std::printf("morphemes=%zu distinctReadings=%zu\n", md.size(), idx.numReadings());

  const dic::DictionaryField* surfF = d.fieldByName(StringPiece("surface"));
  const dic::DictionaryField* readF = d.fieldByName(StringPiece("reading"));

  const char* segs[] = {"きしゃ", "き", "しゃ", "の"};
  for (const char* seg : segs) {
    std::u32string u32 = eternitype::normalize(seg);
    auto ids = idx.exactSearch(u32);
    std::printf("\n== exactSearch(%s) -> %zu records ==\n", seg, ids.size());
    for (MorphemeId id : ids) printRecord(md, d, id);
  }

  auto hasPrefix = [](const std::string& s, const std::string& needle) {
    return s.find(needle) != std::string::npos;
  };
  const std::string marker = "\xef\xbc\x92\xe2\x88\x92\xef\xbc\x93";  // ２−３
  std::printf("\n== records whose surface contains fullwidth ２−３ ==\n");
  size_t scanHits = 0;
  for (size_t i = 0; i < md.size(); ++i) {
    if (hasPrefix(sp2s(md.surface(i)), marker)) {
      ++scanHits;
      printRecord(md, d, (MorphemeId)i);
    }
  }
  std::printf("scan hits=%zu\n", scanHits);

  std::printf("\n== records whose surface contains U+2212 or fullwidth ２ ==\n");
  size_t u2212 = 0;
  const std::string u2212b = "\xe2\x88\x92";
  const std::string fw2 = "\xef\xbc\x92";
  for (size_t i = 0; i < md.size(); ++i) {
    std::string s = sp2s(md.surface(i));
    if (s.find(u2212b) != std::string::npos || s.find(fw2) != std::string::npos) {
      if (++u2212 <= 60) printRecord(md, d, (MorphemeId)i);
    }
  }
  std::printf("surfaces with U+2212/fullwidth2 total=%zu (first 60 shown)\n", u2212);

  // Raw jpp trie query for the suspicious surface and its variants.
  std::printf("\n== raw jpp trie step ==\n");
  const char* queries[] = {
      "\xef\xbc\x92\xe2\x88\x92\xef\xbc\x93\xe6\x9c\xa8",              // ２−３木
      "\xe8\x80\x85",                                                  // 者
      "\xef\xbc\x92\xe2\x88\x92\xef\xbc\x93\xe6\x9c\xa8\xe8\x80\x85",  // ２−３木者
      "\xe6\x9c\xa8\xe8\x80\x85",                                      // 木者
      "\xef\xbc\x92", "\xe2\x88\x92", "\xef\xbc\x93"};
  for (const char* q : queries) {
    auto trav = d.entries().traversal();
    auto st = trav.step(StringPiece(q, std::strlen(q)));
    std::printf("  step('%s' hex=%s) -> status=%d\n", q, hexBytes(q).c_str(),
                (int)st);
    if (st == dic::TraverseStatus::Ok) {
      auto ents = trav.entries();
      int n = 0;
      while (ents.readOnePtr()) {
        if (ents.currentPtr().isSpecial()) continue;
        dic::DicEntryBuffer buf;
        if (!ents.fillEntryData(&buf)) continue;
        auto feats = buf.features();
        StringPiece s, r;
        if (surfF->strings.readAt(feats[surfF->idxInEntry], &s) &&
            readF->strings.readAt(feats[readF->idxInEntry], &r)) {
          std::printf("    ent ptr=%d surf='%s' read='%s'\n",
                      ents.currentPtr().rawValue(), sp2s(s).c_str(),
                      sp2s(r).c_str());
          ++n;
        }
      }
      std::printf("    entries=%d\n", n);
    }
  }

  // Adjacent surface-storage strings around the suspicious record's offset.
  std::printf("\n== surface string storage around suspicious offset ==\n");
  for (size_t i = 0; i < md.size(); ++i) {
    std::string s = sp2s(md.surface(i));
    if (s.find(marker) == std::string::npos) continue;
    int32_t target = md.at(i).surfacePtr;
    struct Item { int32_t pos; std::string s; };
    std::vector<Item> items;
    dic::impl::StringStorageTraversal trav{surfF->strings};
    StringPiece cur;
    while (trav.next(&cur)) items.push_back({trav.position(), sp2s(cur)});
    int at = -1;
    for (size_t k = 0; k < items.size(); ++k)
      if (items[k].pos == target) at = (int)k;
    std::printf("  target ptr=%d found_at=%d total_strings=%zu\n", target, at,
                items.size());
    if (at >= 0) {
      for (int k = at - 4; k <= at + 4; ++k) {
        if (k < 0 || k >= (int)items.size()) continue;
        std::printf("    %s[%d] pos=%d str='%s' hex=%s\n",
                    k == at ? ">>" : "  ", k, items[k].pos,
                    items[k].s.c_str(), hexBytes(items[k].s).c_str());
      }
    }
  }
  return 0;
}
