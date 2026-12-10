// Lead verification probe for the Unit-6 GREEN deviation: enumerate the pos
// column string storage of the shipped model and check
//   (a) which position holds 未定義語 (expect 24 — probe7's stock unk-node
//       pos feature), and
//   (b) that 未知語 does NOT occur in the pos column (spec literal was wrong).
#include <cstdio>
#include <string>

#include "util/status.hpp"
#include "util/string_piece.h"

#include "core/env.h"
#include "core/dic/dictionary.h"
#include "core/dic/field_reader.h"

namespace jumanpp {}
using namespace jumanpp;

int main() {
  core::JumanppEnv env;
  Status st = env.loadModel(std::string{"third_party/jumanpp/model/jumandic.jppmdl"});
  if (!st.isOk()) {
    std::fprintf(stderr, "loadModel failed: %s\n", st.message().str().c_str());
    return 1;
  }
  const core::dic::DictionaryField* posField =
      env.coreHolder()->dic().fieldByName(StringPiece("pos"));
  if (posField == nullptr) {
    std::fprintf(stderr, "no pos field\n");
    return 1;
  }
  int count = 0;
  int mitei = -1;
  int michi = -1;
  core::dic::impl::StringStorageTraversal trav{posField->strings};
  StringPiece sp;
  while (trav.next(&sp)) {
    std::printf("pos[%d] = %s\n", trav.position(), sp.str().c_str());
    if (sp == StringPiece("未定義語")) {
      mitei = trav.position();
    }
    if (sp == StringPiece("未知語")) {
      michi = trav.position();
    }
    ++count;
  }
  std::printf("---\ncount=%d 未定義語@%d 未知語@%d\n", count, mitei, michi);
  return (mitei == 24 && michi == -1) ? 0 : 2;
}
