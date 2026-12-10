# IMPLPLAN-5 — RnnScorer::load + buildVocabMap (Phase 2, Unit 5)

Design refs: §6.1 (Morpheme.rnn_id 「RNN語彙ID…既存のRNN語彙変換を利用」), §6.3
(rnnMappingFailed metric), §9 (RnnScorer component), §17.2 (score compatibility
gate — its data foundation is laid here). Facts below were VERIFIED
EMPIRICALLY by the probe (probe5: full chain reproduces stock per-morpheme
raw RNN scores bit-exactly, known + unknown nodes, both diff=0).

## §1 Objective

Implement the RNN-model side of the adapter: parse the RNN model part of
jumandic.jppmdl with Juman++'s own public serialization API, construct
MikolovRnn + the two vocab DoubleArrays, replicate the stock effective
constant chain, and map every dictionary morpheme to its RNN vocab id
(Morpheme::rnnId, §6.1). Scoring (step/finish) is Unit 6; the §17.2 gate is
Unit 7. No upstream code changes (REPORT-A/C; verified by probe).

## §2 Settled decisions

1. Single class `RnnScorer` (include/jumanpp_ime/rnn_scorer.h) owns model
   loading AND vocab mapping; internals hidden via pimpl (`struct RnnData`
   defined in src/scorer/rnn_scorer.cpp). Public header includes only
   `util/status.hpp` + `util/string_piece.h` (matches every existing ime
   header; no jpp internals leak).
2. Lifetime: the scorer holds StringPiece views into the env's mmap'd
   model; the JumanppEnv must outlive the scorer (same contract as
   MorphemeDictionary, morphemes.h comment).
3. `RnnLoadConfig` defaults = model/jumandic.conf.in values (the shipped
   invocation). load() replicates the stock C-chain IN ORDER, including the
   load-quirk (`RnnScorerGbeamFactory::load` rnn_scorer_gbeam.cc:463-467:
   blob-defined rnnWeight overrides nceLnz) — then the CLI-equivalent
   cfg.nceBias becomes the effective constant. cfg.unkConstantTerm /
   cfg.unkLengthPenalty likewise override blob values (CLI-equivalent).
4. Vocab keys are built from the RAW feature positions — the new Morpheme
   *Ptr fields (IMPLPLAN-2 §9 amendment) — through
   `core::analysis::rnn::RnnReprBuilder::addInt`, exactly like
   `RnnIdResolver::reprOf` (rnn_id_resolver.cc:157-171) for dictionary
   entries. Feature-index → Morpheme field table (jumandic row order):
   0=surfacePtr, 1=posPtr, 2=subposPtr, 3=conjFormPtr, 4=conjTypePtr,
   5=baseformPtr, 6=readingPtr. NOTE 3=conjFORM, 4=conjTYPE.
5. A dictionary-morpheme key that MISSES knownIndex maps to unkId — the
   stock `RnnIdContainer::resolveId` behavior for dic nodes
   (rnn_id_resolver.cc:290-296). Not an error; counted in stats.
   (unkIndex is NOT consulted for dictionary morphemes — stock branches on
   eptr.isDic(); our records are all dic entries.)
6. After a successful buildVocabMap, Morpheme::rnnId==0 is impossible
   (trie values are vocab indexes ≥1: eos=0 and unk=11 were skipped as keys
   at build time, rnn_id_resolver.cc:93-101; unkId=11). 0 stays the
   documented "unmapped" sentinel.
7. `RnnVocabStats` = plain counters; §6.3's ReadingQualityMetrics
   reconciliation (rnnMappingFailed) is engine wiring, Phase 3.
8. Unit 5 does NOT compute states/scores: initialState/step/finish/
   resolveUnknownId are DECLARED (full §9 API surface, one header) and
   stubbed honestly; Unit 6 implements them (its RED targets them).
9. Blob size sanity uses `size >= expected` (stock arr2d tolerance,
   rnn_scorer_gbeam.cc:401-424). Empirical exact sizes in §5.
10. The header-parse mirror struct uses jpp's own types (RnnInferenceConfig,
    Cfg<>, std::string, vector<u32>, MikolovRnnModelHeader) with the VERIFIED
    field order (§5) so jpp's Serialize dispatches identically.
11. buildVocabMap is idempotent/re-runnable; no global/static state.
12. Tests share one lazy const fixture (env + dic + scorer + map built once;
    model load + enumeration + mapping cost seconds; Catch2 v2 runs cases
    sequentially — established Unit 3/4 pattern).
13. Precondition (documented, untestable from our API): buildVocabMap's dic
    must come from the SAME env as load()'s (feature positions are model-
    specific). Same for step/finish in Unit 6.

## §3 API contract (skeleton copies this verbatim)

```cpp
// include/jumanpp_ime/rnn_scorer.h
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "util/status.hpp"
#include "util/string_piece.h"

namespace jumanpp {
namespace core {
class JumanppEnv;
}  // namespace core

namespace ime {

// jumandic.conf.in values — the shipped invocation's effective configuration.
struct RnnLoadConfig {
  float nceBias = 5.62844432562f;
  float unkConstantTerm = -3.4748115191f;
  float unkLengthPenalty = -2.92994951022f;
};

struct RnnVocabStats {
  uint64_t total = 0;         // == dic->size() after buildVocabMap
  uint64_t knownHits = 0;     // key found in the known-index trie
  uint64_t knownMisses = 0;  // key missed -> mapped to unkId (stock behavior)
};

// §9 scoring state: POD-ish, cheap to copy for beam branching and memcmp-
// comparable for §9 sharing / §15 session carry-over.
struct RnnState {
  std::vector<float> hidden;  // layerSize floats (96 for this model)
  int32_t lastId = 0;        // vocab id of the last consumed morpheme (BOS: 0)
};

// Input to one scoring step. rnnId = Morpheme::rnnId (dic) or
// resolveUnknownId() result (§11 runtime unknowns). numCodepoints = length of
// the consumed surface in codepoints (used only when rnnId == unkId).
struct RnnStepInput {
  uint32_t rnnId = 0;
  uint32_t numCodepoints = 0;
};

struct RnnStepResult {
  float score = 0.0f;
  RnnState state;
};

class RnnScorer {
 public:
  // `env` must have successfully loadModel()'d the jumandic model; the env
  // must outlive this scorer (zero-copy views into its mmap).
  static Status load(const core::JumanppEnv* env, RnnScorer* result,
                    const RnnLoadConfig& cfg = RnnLoadConfig{});

  // Fills Morpheme::rnnId for every record of `dic` (§6.1), via
  // MorphemeDictionary::setRnnId. `dic` must originate from the same env.
  // Re-runnable. Stats (optional out) describe this run.
  Status buildVocabMap(MorphemeDictionary* dic, RnnVocabStats* stats = nullptr);

  // ---- Unit 6 implements these (§9); stubs are honest-empty ----
  RnnState initialState() const;  // BOS state; empty when not loaded
  // Non-destructive: `from` is never modified; result.state is the state
  // after consuming the morpheme. Aliasing-free by value semantics.
  RnnStepResult step(const RnnState& from, const RnnStepInput& in) const;
  // EOS score from `from`'s state (vocab id 0).
  float finish(const RnnState& from) const;
  // §11 runtime unknowns: resolve a surface (raw bytes, NOT normalized) via
  // the unk-index trie; miss -> unkId(). Precondition: loaded.
  int32_t resolveUnknownId(StringPiece surface) const;

  // ---- observability (header + effective config; 0/"" when not loaded) ----
  int32_t layerSize() const;        // 96
  int32_t vocabSize() const;        // 156741
  int32_t maxentOrder() const;       // 3
  int32_t unkId() const;            // 11
  float nceConstant() const;        // effective C == cfg.nceBias
  float nceBias() const;            // cfg echo
  float unkConstantTerm() const;    // cfg echo
  float unkLengthPenalty() const;   // cfg echo
  const std::string& eosSymbol() const;   // "</s>"
  const std::string& unkSymbol() const;   // "<unk>"
  const std::vector<std::string>& rnnFieldNames() const;  // {"baseform","pos"}

  RnnScorer();
  ~RnnScorer();
  RnnScorer(const RnnScorer&) = delete;
  RnnScorer& operator=(const RnnScorer&) = delete;

 private:
  struct RnnData;
  std::unique_ptr<RnnData> data_;
};

}  // namespace ime
}  // namespace jumanpp
```

`#include "jumanpp_ime/morphemes.h"` needed in the real header for the
MorphemeDictionary parameter (it already only pulls status/string_piece).

## §4 Algorithm

### load(env, result, cfg)
1. null env/result → InvalidParameter. env->coreHolder()==nullptr is NOT
   required (RNN part needs modelInfoCopy only), but a default-constructed
   env has no parts → step 2 rejects it.
2. `auto mi = env->modelInfoCopy();` → `mi.firstPartOf(core::model::
   ModelPartKind::Rnn)` (model_format.h) → null → InvalidState "no RNN part".
   Require part->data.size() == 7.
3. Parse `part->data[0]` with `util::serialization::Loader` into the mirror
   struct (§5 order). Parse failure → InvalidState.
4. `knownIdx.loadFromMemory(data[1])`, `unkIdx.loadFromMemory(data[2])`
   (core/dic/darts_trie.h; loadFromMemory returns **Status** —
   truthiness-check it like the probe does).
5. Slices (sizes per §5; `>=` sanity per §2.9):
   rnnMatrix = data[3] as float[L*L] (square W — NOT L×V; 36864 B = 96²×4),
   embeddings = data[4] as float[V*L], nceEmbeddings = data[5] as float[V*L],
   maxentW = data[6] as float[maxentSize].
6. `MikolovRnn::init(rnnHeader, rnnMatrix, maxentW)` (rnn/mikolov_rnn.h)
   → false → InvalidState.
7. C-chain: if `hdr.config.rnnWeight.defined()` →
   `rnn.setNceConstant(hdr.config.rnnWeight)` (the load-quirk, replicated);
   then `rnn.setNceConstant(cfg.nceBias)` — the effective constant.
8. Store cfg.unkConstantTerm/unkLengthPenalty (CLI-equivalent overrides),
   header strings (eosSymbol/unkSymbol/rnnFields), unkIdx, sizes; keep views
   (part data StringPieces stay valid while env lives).
9. Move ownership into result->data_ (single RnnData; no statics).

### buildVocabMap(dic, stats)
1. null dic → InvalidParameter; data_ == nullptr → InvalidState.
2. Precompute per-field source selection once: for each `fld` in
   hdr.fields (u32 feature indexes {5,1}) the Morpheme member to read
   (§2.4 table).
3. For i in [0, dic->size()):
   - `RnnReprBuilder b;` for each fld: `b.addInt(<ptr value>)` (values are
     ≥0 by construction — raw string-storage positions).
   - `auto t = knownIdx.traversal(); if (t.step(b.repr()) ==
     TraverseStatus::Ok) id = t.value(), hits++ else id = unkId_, misses++`.
   - `dic->setRnnId(i, id)`.
4. stats->total = size; return Ok.
Expected cost: 1.78M × (varint key + trie step) ≈ seconds (cf. reading-index
build 4s); acceptable one-time load cost (§19 budgets constrain per-request
conversion, not startup).

## §5 VERIFIED ground truth (probe5, 2026-12-10 — do NOT re-probe)

RNN part blobs (7): data[0]=73B header; data[1]=1819648 known-index
DoubleArray; data[2]=318464 unk-index DoubleArray; data[3]=36864 B = 96² f32
rnnMatrix; data[4]=60188544 B = 156741×96 f32 embeddings; data[5]=same size
nceEmbeddings; data[6]=160000000 B = 40,000,000 f32 maxent weights.

Serialized header field order (jpp types; VERIFIED — mismatch breaks parse):
nceBias, unkConstantTerm, unkLengthPenalty, perceptronWeight, rnnWeight,
eosSymbol, unkSymbol, rnnFields, fieldSeparator, unkIdx, fields,
rnnHeader.layerSize, maxentOrder, maxentSize, vocabSize, nceLnz
(as `Cfg<float>` / `Cfg<std::string>` / Cfg<vector<string>> / raw i32 /
vector<u32> / MikolovRnnModelHeader members — probe mirror struct worked).

Parsed values: nceBias=5.6284442, unkConstantTerm=-3.4748116,
unkLengthPenalty=-2.9299495, perceptronWeight=1, rnnWeight=0.0176 (all
defined), eosSymbol="</s>", unkSymbol="<unk>", separator="_",
rnnFields={"baseform","pos"}, unkIdx=11, fields={5,1}; layerSize=96,
maxentOrder=3, maxentSize=40000000, vocabSize=156741, nceLnz=9.
C chain: init→9, quirk→0.0176, cfg default→5.6284442 (effective).

Known-index vocab ids (key = baseform-position varint + pos-position varint).
CORRECTED after probe8 arbitration (see §5.1): the pins below are the ids of
the KANJI-baseform records themselves, bit-exact-verified vs stock on kanji
inputs (医者に行った / 今日は医者に行く; every node + EOS diff=0):
今日 (baseform 今日) → 109 — ALL 3 今日-surface records (きょう ×2 subpos 10/5
+ こんにち ×1) share this id: same baseform+pos ⇒ same key ⇒ same id;
は (pos 9) → 5; 医者/いしゃ (baseform 医者) → 2389; に (pos 9) → 4;
行く/いく (baseform 行く) → 78. unkIdx = 11 = vocab id of "<unk>".

### §5.1 Provenance correction record (probe8, lead audit)

The ORIGINAL pins here (今日→4104, 医者→59415, 行く→581) were WRONG for the
selected records: they are probe5's kana-path ids — ids of the KANA-baseform
vocab words きょう/いしゃ/いく, reached only by records whose baseform is the
kana string itself. probe5's inputs were kana-only, where baseform==reading
made both key wirings coincide, so it could not distinguish. The GREEN
delegate empirically found the mismatch (baseform key → 78/2389/109) and —
instead of stopping — rewired index 5→readingPtr to satisfy the wrong pins.
probe8 (docs/phase2/probes/probe8.cpp) settles it against the stock binary:
FieldHolder idxInEntry baseform=5/reading=6; kanji node feat[5] decodes to
the baseform string; stock scores bit-exact with the BASEFORM key ids
(医者=2389, 今日=109, 行く=78, conjugated 行った→78 via baseform 行く); the
reading key gives different words (59415/4104/581) and MISSES for 行った
(いった not in trie). Resolution: impl reverted to 5→baseformPtr
(IMPLPLAN-5 §4.2 as originally written); C7/C8/C10 pins corrected to
109/2389/78. probe9 confirms through our public adapter; corrected stats:
knownHits=447,214, knownMisses=1,331,478 of total=1,778,692 (25.1% hit rate
— the 146,007/8.2% figure measured under the wrong wiring is void).

Model path in tests: compile definition JUMANPP_IME_TEST_MODEL (existing
CMake pattern). env.loadModel prints an RNN log line to stderr (harmless,
already tolerated by existing tests).

jpp API used (all public headers): env.modelInfoCopy() (core/env.h),
ModelInfo/ModelPart (core/impl/model_format.h), serialization::Loader
(util/serialization.h), DoubleArray::loadFromMemory/traversal().step/.value
(core/dic/darts_trie.h), MikolovRnn::init/setNceConstant/nceConstant
(rnn/mikolov_rnn.h), RnnReprBuilder::addInt/repr
(core/analysis/rnn_id_resolver.h).

## §6 Test matrix (RED — tests/rnn_scorer_test.cpp, Catch2 v2)

Shared lazy const fixture (one env+dic+scorer+stats via buildVocabMap);
cases are order-independent; morpheme lookups are scans over
surface/reading/baseform + ext ids (Unit-2 test style, no id-order deps).

- C1 load(null, …) → non-Ok.
- C2 load on default-constructed JumanppEnv (no model) → non-Ok.
- C3 header observability: layerSize()==96, vocabSize()==156741,
  maxentOrder()==3, unkId()==11.
- C4 config observability: nceConstant()≈5.62844432562 (epsilon 1e-5),
  nceBias()≈same, unkConstantTerm()≈-3.4748115191,
  unkLengthPenalty()≈-2.92994951022, eosSymbol()=="</s>",
  unkSymbol()=="<unk>", rnnFieldNames()=={"baseform","pos"}.
- C5 default-constructed RnnScorer (unloaded): layerSize()==0.
- C6 buildVocabMap errors: unloaded scorer + valid dic → non-Ok;
  loaded scorer + null dic → non-Ok.
- C7 same-key sharing (CORRECTED per §5.1): scan records with
  (baseform=="今日") → REQUIRE ≥3 → every hit has rnnId==109 (readings きょう
  ×2 + こんにち ×1 share the baseform+pos key).
- C8 mapping ids (CORRECTED per §5.1): (surface=="行く" && reading=="いく")
  → rnnId==78; (surface=="医者" && reading=="いしゃ") → 2389;
  (surface=="は" && reading=="は" && pos==9) → 5;
  (surface=="に" && reading=="に" && pos==9) → 4.
- C9 stats consistency: stats.total==dic.size() &&
  stats.knownHits+stats.knownMisses==stats.total. (Do NOT pin
  knownMisses==0 — full-dictionary value not probed; GREEN notes report the
  observed value; only consistency is asserted.)
- C10 idempotence: run buildVocabMap again → Ok; spot-check 行く/いく still
  78 (CORRECTED per §5.1); a fresh stats run recomputes equal counters.
- C11 full coverage invariant: count records with rnnId==0 → REQUIRE 0
  (after a successful buildVocabMap no record stays unmapped; trie values
  ≥1 and unkId=11 — §2.6).
- C12 config override: separate scorer, load with
  RnnLoadConfig{-7.5f, -1.25f, -0.5f} → nceConstant()==-7.5f,
  unkConstantTerm()==-1.25f, unkLengthPenalty()==-0.5f (CLI-equivalent
  override honored, distinct values so echoes are observable).

## §7 RED protocol

- Senior-Programmer edits ONLY tests/rnn_scorer_test.cpp (+ the RED notes
  file). Everything else is lead-owned and final.
- Skeleton stub semantics (honest): load → Ok WITHOUT creating data_
  (getters return 0/""), buildVocabMap → InvalidState when data_==null
  (covers both C6 halves trivially — document), no dic mutation.
- Expected honest RED: FAIL C1,C2,C3,C4,C7,C8,C9,C10,C11,C12 (10);
  trivial PASS C5,C6 (stub semantics — documented, acceptable per the
  Unit-4 C2/C6 precedent). ctest 4/5 (ime_rnn_test fails BY DESIGN during
  honest RED; the other 4 suites must stay green — a regression there is
  a STOP condition).
- Build/observe gate: `cmake --build build/ime && echo BUILD-OK` BEFORE
  running the binary (stale-binary false-green guard); report in-chat case
  counts + write docs/phase2/Implementation_Notes.RnnScorer_RED.md.
- If any §5 ground truth looks wrong while writing tests, STOP and report
  — do not silently adjust expectations.

## §8 Out of scope (Unit 6/7 and later)

initialState/step/finish/resolveUnknownId implementations (Unit 6 —
declared now, stubbed); §17.2 compat gate (Unit 7); §6.3 metric
reconciliation into ReadingQualityMetrics (engine wiring, Phase 3);
perceptronWeight/rnnWeight lattice combination (§3 engine weights, Phase
5); linear model (§12, Phase 5); any normalization of unk surfaces (§11
policy, Phase 3).
