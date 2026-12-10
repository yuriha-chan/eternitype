# IMPLPLAN-2 — Unit 2: Morpheme struct + dictionary enumeration (§6.1)

Unit of work: Phase 1 / Unit 2 (TASKS.md). TDD: this plan covers the RED step
(test-writing). GREEN/REFACTOR are separate delegations.

## 1. Objective

Materialize design §6.1: enumerate EVERY dictionary morpheme of the pinned
jumandic model into `jumanpp::ime::Morpheme` records, with fields accessible
functionally. This is the data source for the Unit 3 ReadingIndex.

Design §6.1 (design.md, 実装指示書):
- Morpheme fields: id, surface, reading, baseform, pos, subpos,
  conjugation_type, conjugation_form, rnn_id, is_unknown.
- Design note (verbatim): 「実際の実装では文字列の重複保持を避け、可能な限り
  Juman++ の辞書ストレージを参照する」— avoid duplicating strings; reference
  Juman++ dictionary storage as much as possible.

## 2. Settled design decisions (Lead, do not relitigate in RED/GREEN)

1. **Storage-referencing strings.** `Morpheme` stores 32-bit offsets into the
   model's SHARED string storage (surface∪baseform∪reading share one storage:
   REPORT-B §4, jumandic_spec.cc:37-38). Strings are resolved on demand to
   `jumanpp::util::StringPiece` views into the mmap'd model — zero copies, per
   the design note above. Lifetime: views are valid while the `JumanppEnv`
   (model file) is alive; tests keep the env alive.
2. **No hardcoded feature indexes.** Feature positions are looked up at load
   time via `DictionaryHolder::fieldByName(name)->idxInEntry` (positive →
   `features()[idxInEntry]`, REPORT-B §2). For the shipped model the values are
   surface=0, pos=1, subpos=2, conjform=3, conjtype=4, baseform=5, reading=6
   (REPORT-B §2) — tests may assert these indirectly via resolved values, but
   implementation code must use the lookups.
3. **rnn_id**: field exists per §6.1 but is `0` (sentinel = unresolved) in this
   unit. Population is Phase 2 (RNN adapter, §9). Documented, not a stub lie:
   the header comment states it.
4. **is_unknown**: always `false` here — §11 unknowns are runtime-generated
   (Phase 3), never enumerated from storage (REPORT-B §5: ExtraNode,
   unkCreators rows are not in the trie).
5. **Alias rows are deliberately skipped.** Multiple `DicEntryData` rows under
   one alias-bit `EntryPtr` differ ONLY in data (non-feature) columns
   (REPORT-B §4); all seven fields we need are features → identical across
   alias rows. One `Morpheme` per `EntryPtr` (i.e. per distinct dedup key:
   surface,reading,baseform,pos,subpos,conjtype,conjform — REPORT-B §4).
6. **Error handling**: `jumanpp::Status` (jpp convention, no parallel error
   abstraction). Load failure = returned Status, never exception.
7. **Enumeration order** = storage order (deterministic for a given model
   file); `id` = sequential 0..N-1 in enumeration order. Tests must NOT depend
   on absolute order; use find-by-value scans.
8. **Model access**: `core::JumanppEnv::loadModel(path)` alone suffices —
   it constructs `CoreHolder{spec, dicHolder_}` (env.cc:32). `initFeatures`
   is NOT needed for enumeration (only for lattice analysis).
9. **POS ids are EXTERNAL Juman ids.** `Morpheme.pos/subpos/conjType/conjForm`
   hold external jumandic ids (名詞=6, 動詞=2, タ形=10). The raw `features()`
   values for these string columns are string-storage pointers (measured:
   医者 raw pos=1 ↔ ext 6; 行った raw conjform=6 ↔ ext タ形=10) and MUST be
   converted per record via `jumandic::JumandicIdResolver`
   (jumandic/shared/jumandic_id_resolver.h): `Status initialize(const
   core::dic::DictionaryHolder&)` once per load, then
   `JumandicPosId dicToJuman(JumandicPosId) const`. CAUTION:
   `JumandicPosId` field order is {pos, subpos, conjType, conjForm}.
   Raw pointers never leave `load()`. Ruling confirmed by Lead 2026-12-10
   after firsthand probe verification.

## 3. API contract (header: include/jumanpp_ime/morphemes.h)

```cpp
#include <cstdint>
#include <vector>
#include "util/status.h"       // jpp
#include "util/string_piece.h" // jpp

namespace jumanpp {
namespace core { class JumanppEnv; }
namespace ime {

// §6.1. String fields are stored as offsets into the model's shared string
// storage (design §6.1 note: avoid string duplication) and resolved through
// MorphemeDictionary accessors.
struct Morpheme {
  uint32_t id;      // sequential, assigned at enumeration time
  int32_t surfacePtr, readingPtr, baseformPtr;  // shared-storage offsets
  uint32_t pos, subpos, conjType, conjForm;    // jumandic ids (e.g. 名詞=6)
  uint32_t rnnId;   // 0 = unresolved; populated in Phase 2 (§9)
  bool isUnknown;   // false for dictionary morphemes (§11 is runtime)
};

class MorphemeDictionary {
 public:
  // env must have successfully loadModel()'d the jumandic model.
  static Status load(core::JumanppEnv* env, MorphemeDictionary* result);

  size_t size() const noexcept;
  const Morpheme& at(size_t idx) const;  // asserts idx < size()

  // Zero-copy views into mmap'd model storage; valid while env/model alive.
  util::StringPiece surface(size_t idx) const;
  util::StringPiece reading(size_t idx) const;
  util::StringPiece baseform(size_t idx) const;
};

}  // namespace ime
}  // namespace jumanpp
```

## 4. Enumeration algorithm (GREEN reference; provenance REPORT-B)

```
const auto* dic = env->coreHolder()->dic();                    // core.h:40
fields = {surface, reading, baseform, pos, subpos, conjtype, conjform}
        ← dic->fieldByName(name) each                          // dictionary.h:61
jumandic::JumandicIdResolver resolver;                          // §2.9
resolver.initialize(*dic)  // Status, once per load; jumandic_id_resolver.cc:31
impl::StringStorageTraversal trav{surfaceField->strings};      // field_reader.h:224
while (trav.next(&s)):                                         // :231
  if (s.empty()) continue;                    // ptr 0 / empty (REPORT-B §1)
  IndexTraversal it = dic->entries().traversal();             // dic_entries.h:203
  if (it.step(s) != TraverseStatus::Ok) continue;  // non-surface string
  IndexedEntries entries = it.entries();                      // dic_entries.h:171
  while (entries.readOnePtr()):                               // :171
    EntryPtr ptr = entries.currentPtr();
    if (ptr.isSpecial()) continue;              // BOS/EOS/Invalid guard (§5)
    DicEntryBuffer buf;
    if (!entries.fillEntryData(&buf)) return Status::InvalidState()...;
    feats = buf.features();                     // ArraySlice<i32>
    Morpheme m{};
    m.surfacePtr  = feats[surfaceField->idxInEntry];
    m.readingPtr  = feats[readingField->idxInEntry];
    m.baseformPtr = feats[baseformField->idxInEntry];
    // §2.9: raw feats for pos/subpos/conjtype/conjform are string-storage
    // pointers; convert to external Juman ids. JumandicPosId order is
    // pos,subpos,conjType,conjForm.
    auto raw = jumandic::JumandicPosId{feats[posField->idxInEntry],
                                       feats[subposField->idxInEntry],
                                       feats[conjtypeField->idxInEntry],
                                       feats[conjformField->idxInEntry]};
    auto ext = resolver.dicToJuman(raw);
    m.pos = ext.pos; m.subpos = ext.subpos;
    m.conjType = ext.conjType; m.conjForm = ext.conjForm;
    m.id = morphemes.size();  m.isUnknown = false;  m.rnnId = 0;
    morphemes.push_back(m);   // alias data rows intentionally skipped (§2.5)
```

Exclusions handled: empty surface strings (ptr 0), non-surface storage strings
(trie miss), special EntryPtrs. Unk pattern rows / runtime ExtraNodes are
never in the trie (REPORT-B §5) — nothing extra to filter.

## 5. Ground truth for tests (direct enumeration probe, 2026-12-10)

Method: probe enumerating the dictionary with EXACTLY the §4 traversal +
§2.9 resolver, cross-checked against the stock binary. Reference probe kept
at /tmp/opencode/probe.cpp (outside the repo). All id values below are
EXTERNAL Juman ids. Model resolves to **1,778,692 records** (sanity floor
for tests: >50,000).

| surface | reading | baseform | pos | subpos | conjType | conjForm | notes |
|---------|---------|----------|-----|--------|----------|----------|-------|
| 医者 | いしゃ | 医者 | 6 | 1 | 0 | 0 | 1 record |
| 今日 | きょう | 今日 | 6 | 10 | 0 | 0 | surface has 3 records |
| 今日 | こんにち | 今日 | 6 | 10 | 0 | 0 | same surface, 2nd reading |
| 今日 | きょう | 今日 | 6 | 5 | 0 | 0 | same surface+reading, 2nd subpos |
| 行った | いった | 行く | 2 | 0 | 3 | 10 | surface has 2 records |
| 行った | おこなった | 行う | 2 | 0 | 12 | 10 | same surface, 2nd reading |
| 読んだ | よんだ | 読む | 2 | 0 | 9 | 10 | |
| 行く | いく | 行く | 2 | 0 | 3 | 2 | ONLY record under surface 行く |
| ゆく | ゆく | ゆく | 2 | 0 | 2 | 2 | separate surface, NOT a 行く reading |
| 橋 | はし | 橋 | 6 | 1 | 0 | 0 | |

Structural facts (measured):
- Reading はし: 7 records — noun homophones はし/橋/ハシ/箸/端 (each
  pos=6, subpos=1, conjType=0, conjForm=0) PLUS verbs はし (base はしる)
  and 走 (base 走る), each pos=2, conjType=10, conjForm=1.
- きう is NOT a dictionary entry (input きう splits き+う) — do not test it.
- CORRECTION 2026-12-10 (earlier plan drafts were wrong, caught by RED
  delegate): surface 行く has exactly ONE record (reading いく). The genuine
  same-surface multi-reading examples are 今日 (きょう/こんにち) and
  行った (いった/おこなった).

## 6. Test matrix (RED delegate writes these as Catch2 TEST_CASEs)

File: tests/morphemes_test.cpp (created by Lead with fixture shell; delegate
adds TEST_CASEs ONLY in this file). Fixture loads the real model once per
TEST_CASE (load ≈30ms warm, mmap — cheap). Model path from compile definition
JUMANPP_IME_TEST_MODEL (wired by Lead in CMakeLists).

1. `loadModel` + `MorphemeDictionary::load` succeed (Status ok).
2. `size() > 50000` (scale sanity).
3. Find 医者 (scan by `surface(idx)`): reading いしゃ, baseform 医者,
   pos==6, subpos==1, conjType==0, conjForm==0. `id` equals its scan index.
4. Find 今日 (existence-scoped — this surface has 3 records): ≥1 record with
   reading きょう, baseform 今日, pos==6, subpos==10.
5. Find 行った (existence-scoped — this surface has 2 records): ≥1 record
   with reading いった, baseform 行く, pos==2, conjType==3, conjForm==10.
6. Find 読んだ: reading よんだ, baseform 読む, pos==2, conjType==9,
   conjForm==10.
7. Homophones (SCOPED — reading はし has 7 records incl. verbs): ≥3
   morphemes with reading()==はし AND surface in {橋, 端, 箸}; each pos==6,
   subpos==1, conjType==0, conjForm==0. Also ≥1 morpheme with
   reading()==はし AND pos==2 (verbs はし/走 — proves enumeration is not
   noun-only). Do NOT assert "all はし-reading records are pos 6" (false).
8. Same surface, multiple readings: ≥2 morphemes with surface()==今日 and
   distinct ids; the reading set includes きょう AND こんにち. (Corrected
   2026-12-10: 行く has only reading いく — see §5.)
9. Non-vacuity precondition REQUIRED (else passes against empty stub):
   REQUIRE(size() > 50000) first. Then: all morphemes have non-empty
   surface() view (no BOS/EOS/special leaks).
10. Same precondition as case 9. All morphemes have rnnId==0 &&
    isUnknown==false in this unit (documented sentinel; Phase 2 will change
    this — test asserts CURRENT contract).
11. Same precondition. `at()` for all idx in [0,size) round-trips
    consistently (surface(idx) non-empty); ids are exactly 0..size-1
    (uniqueness scan).
12. Error case: `MorphemeDictionary::load` with env whose loadModel FAILED
    (bad path) returns non-Ok Status (must not crash).

Case 12 needs a fresh env with a bogus model path — trivial, no model load.

## 7. RED protocol for the delegate

- Skeleton (header, stub impl `return Status::Ok() with empty vector`,
  CMake target, test fixture shell) is ALREADY created and BUILDS by the Lead.
- Write TEST_CASEs in tests/morphemes_test.cpp ONLY (do not touch headers,
  impl, or CMakeLists — those are Lead-owned for this unit).
- Build: `export PATH="$HOME/.local/bin:$PATH" && cmake --build build/ime -j 2`
- Run: `./build/ime/ime_morphemes_test` — MUST observe every case failing
  HONESTLY (stub enumerates nothing: size()==0 → cases 2-11 fail, where
  cases 9-11 fail on their non-vacuity precondition; case 1 may pass if
  load() stub returns Ok on valid env — that is acceptable for one
  case, note it; case 12 fails if stub returns Ok unconditionally — good).
- Record observed RED output in docs/phase1/Implementation_Notes.Morphemes_RED.md
  + in-chat summary with pass/fail counts.
- If a ground-truth expectation in §5 looks wrong while writing tests, STOP
  and report — do not silently adjust the expectation.

---

## §9 Amendment (Phase 2, lead-owned — behavior-preserving data-carrier extension)

- Morpheme struct gains 4 fields: `posPtr`, `subposPtr`, `conjTypePtr`,
  `conjFormPtr` (int32, RAW shared-storage positions — the same values as the
  entryData features row at jumandic indexes pos=1, subpos=2, conjform=3,
  conjtype=4). They were already in hand inside load()'s `feats` row; the
  ext-id conversion (§2.9) is unchanged. No existing field, test, or behavior
  changes; morphemes regression observed firsthand after the edit
  (12/12 cases, 67 assertions, ctest 4/4).
- Rationale: (a) Phase-2 RNN vocab keys are built from these raw positions
  exactly like `RnnIdResolver::reprOf` (features.at(fld) ≥ 0 → addInt), so
  key construction is a faithful replication instead of a string→position
  re-derivation; (b) the §17.2 compat gate matches stock lattice nodes to our
  records by 7-int feature-row equality (alias rows share all 7 values, the
  model's build dedup guarantees row-uniqueness) — no test-side
  JumandicIdResolver scaffolding needed.
- `MorphemeDictionary::setRnnId(size_t, uint32_t)` added: narrow mutator for
  the Phase-2 adapter to fill §6.1 rnn_id per record. No other mutation
  surface. Its observable behavior is covered by Phase 2 Unit 5 tests
  (rnnId populated through `RnnScorer::buildVocabMap`).
