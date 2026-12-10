# IMPLPLAN-15 — LinearScorer adapter (§12 Phase A)

Unit 15 of Phase 5. Binding plan for the linear (perceptron) re-scoring
adapter over FIXED morpheme sequences. Engine wiring (re-rank) is Unit 16;
the §18 A/B/C harness is Unit 17. Both are OUT OF SCOPE here.

Design refs: §12 Phase A verbatim contract 「通常の Juman++ に表層文字列を再入
力し、別の形態素列に対する最良スコアを取得する方法で代用してはならない」
(never re-feed surface to stock jumanpp); §3 S_linear; §22 deliverable
「既存モデルを再利用する線形モデル統合」.

Feasibility + algorithm provenance: `docs/phase5/probes/probe_linear1.cpp`
(+ run log, GATE-PASS exit 0) — pattern rows bit-exact vs stock on 3 kanji
inputs, connection scores |diff| ≤ 2.4e-7, gate tolerance 1e-4
(score_compat standard).

---

## §0 Context and goal

Stock scores each lattice connection as
`perceptronWeight · linear + rnnWeight · rnn` with {1.0, 0.0176}
(conf.in). The linear part (`scores()->forPtr(c).at(0)`) is the
perceptron raw score of one (prev-patterns, node-patterns, entry) triple.
Phase A needs that value for OUR generated sequences, computed from our
Morpheme records + the candidate surface string, WITHOUT a lattice and
WITHOUT re-feeding anything to the stock analyzer.

Goal of this unit: `LinearScorer` — load from a live env, then
`scoreSequence(surface, ids)` reproducing stock's per-connection linear
scores for the same morpheme sequence within 1e-4, proven live against
the stock analyzer (§17.2-style gate), with all position/entry data
constructed from OUR records.

## §1 Prerequisite edit (lead-authored, like setRnnId)

`Morpheme` gains one field; `MorphemeDictionary::load` captures it:

```cpp
// morphemes.h, inside struct Morpheme (after conjFormPtr):
  // Raw EntryPtr value of the dictionary record (positive; special
  // ptrs are skipped at enumeration). Phase-5 input: the linear
  // kernels address entries via core::EntryPtr{raw}, and the §17.2-style
  // linear gate matches stock lattice nodes by this exact value.
  int32_t entryPtrRaw;
```

Capture in `morphemes.cpp` load loop (after the `isSpecial` guard):

```cpp
m.entryPtrRaw = entries.currentPtr().rawValue();
```

`core::EntryPtr` has a public `constexpr explicit EntryPtr(i32)` ctor
(core_types.h:25) and positive raw values are dictionary ptrs
(isSpecial() ⇔ value < 0, core_types.h:28) — so every stored record has
entryPtrRaw > 0. Memory cost ≈ 7 MB for 1.78 M records. No existing
test/morphemes_test change (additive field; behavioral coverage IS the
gate's node-matching step below).

## §2 Public contracts (FINAL)

Header home: `include/eternitype/linear_scorer.h`; implementation
`src/scorer/linear_scorer.cpp` (scoring component, §23; sits beside
rnn_scorer.cpp). Types follow project conventions (`MorphemeId` =
uint32_t, alias home reading_index.h:27).

```cpp
namespace eternitype {

// §12 Phase A result: per-connection linear scores of one FIXED
// morpheme sequence. steps has k+1 entries: [morpheme 1 .. morpheme k,
// EOS]. total = left-to-right sum of steps (the S_linear(M) of design
// §3 for this sequence).
struct LinearScores {
  std::vector<float> steps;
  float total = 0.0f;
};

class LinearScorer {
 public:
  // Per-sequence capacity (buffer rows allocated at load: k+1 nodes).
  static constexpr size_t kMaxMorphemes = 4096;

  // env must have loadModel()'d the jumandic model; dic must be loaded
  // from the SAME env. Calls env->initFeatures(jumandicStaticFeatures())
  // iff static features are not yet initialized (patternStatic == null;
  // engine load order viability — the engine never runs JumanppExec).
  // In-place load into *result (RnnScorer pattern; non-movable class).
  static jumanpp::Status load(jumanpp::core::JumanppEnv* env,
                              const MorphemeDictionary* dic,
                              LinearScorer* result);

  // Scores one FIXED dictionary-morpheme sequence against its surface
  // string (== concatenation of the morphemes' surfaces — engine
  // invariant, §17.4 auto-check property; a misaligned surface is
  // REJECTED, see guard 5). BOS enters only through the per-row state
  // constants; EOS is appended as the (k+1)-th node. Returns false —
  // leaving *out untouched — when:
  //   1. not loaded;
  //   2. morphemes.size() > kMaxMorphemes;
  //   3. any id >= dic->size() (synthetic unknown: Phase-A limitation,
  //      §12 — stock unk-node linear scoring needs unk-creator content
  //      replication, deferred; the ENGINE treats un-scorable as
  //      linear 0, Unit 16's business);
  //   4. the surface is not valid UTF-8 / exceeds the jpp input bounds
  //      (AnalysisInput::reset fails; > 65535 codepoints rejected by
  //      LatticePosition = u16, lattice_config.h:18);
  //   5. the byte-walk over the codepoint array proves the surface is
  //      NOT the concatenation of the morphemes' surfaces.
  // Guard order is NOT test-pinned: L-C9/L-C10 REQUIRE_FALSE under
  // EITHER order. The listed order is kept for fail-fast economics
  // (capacity rejected before the O(L) reset/walk) and documented
  // semantics (§9 correction record). Re-entrant; `surface` need not
  // outlive the call.
  bool scoreSequence(jumanpp::StringPiece surface,
                     const std::vector<MorphemeId>& morphemes,
                     LinearScores* out) const;

  LinearScorer() = default;
  ~LinearScorer();
  LinearScorer(const LinearScorer&) = delete;
  LinearScorer& operator=(const LinearScorer&) = delete;
};

}  // namespace eternitype
```

`load` failure leaves the instance inert (every scoreSequence → false),
matching the engine's failed-load convention.

## §3 Header text (linear_scorer.h, complete)

Apache-2.0 header (13 comment lines + blank, same as rnn_scorer.h:1-14),
then:

```cpp
// Unit 15 (Phase 5): linear (perceptron) re-scoring of FIXED morpheme
// sequences — IMPLPLAN-15 §2. Design refs: §12 Phase A (never re-feed
// surface to stock jumanpp), §3 S_linear, §17.2-style live gate.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "util/status.hpp"
#include "util/string_piece.h"

#include "eternitype/morphemes.h"
#include "eternitype/reading_index.h"  // MorphemeId

namespace jumanpp {
namespace core {
class JumanppEnv;
namespace analysis {
class ExtraNodesContext;
}  // namespace analysis
namespace features {
struct FeatureBuffer;
}  // namespace features
}  // namespace core
namespace util {
namespace memory {
class Manager;
}  // namespace memory
}  // namespace util
}  // namespace jumanpp
```

(Value-type members are held via pointers/unique_ptr with fwd-declared
jpp types — no jpp implementation headers in OUR public header, same
policy as engine.h. The exact member list is §4-internal; the RED suite
compiles against §2's API only.)

## §4 Implementation algorithm (src/scorer/linear_scorer.cpp)

### §4.1 Members (post-load state)

- `jumanpp::core::JumanppEnv* env_` (non-owning; may be null = inert)
- `const jumanpp::core::CoreHolder* core_`
- `const jumanpp::core::analysis::FeatureScorer* scorerBase_` — from
  `env->featureScorer()`; kernels need non-const
  `core::analysis::FeatureScorer*` (probe line 170 const_cast).
- `const jumanpp::core::features::GeneratedPatternFeatureApply* pat_`
  (= `core_->features().patternStatic.get()`), `const
  jumanpp::core::features::PartialNgramFeatureApply* ngram_` (=
  `features().ngramPartial`)
- `const jumanpp::core::dic::FieldsHolder* fields_`,
  `const jumanpp::core::dic::DictionaryEntries entries_` (value struct,
  from `core_->dic().entries()`), `const MorphemeDictionary* dic_`
- `jumanpp::u32 numPatterns_` (= spec.features.pattern.size() −
  numUniOnlyPats = **14** live), `numFeatures_` (= entries.numFeatures()
  = **8** live), `bosRow_` (= `(u64)(u32)EntryPtr::BOS().rawValue()`)
- Buffers, load-time allocated ONCE (reuse across calls is the
  production shape; the probe allocated per call):
  `std::unique_ptr<jumanpp::util::memory::Manager> mgr_` (pool owner,
  ≥ 4 MB), `jumanpp::core::features::FeatureBuffer fbuf_` (filled by
  ngram_->allocateBuffers(&fbuf_, {kMaxMorphemes+1, kMaxMorphemes+1},
  pool)), `std::unique_ptr<ExtraNodesContext> emptyCtx_` (ctor
  `{pool, (i32)entries.numFeatures(), (i32)spec.features.numPlaceholders}`).
- `bool loaded_`

Member destruction order must free pool LAST (declare mgr_ before
fbuf_/emptyCtx_ is irrelevant for POD slices — but keep mgr_ first by
convention). The user-declared dtor (out-of-line in the .cpp, where the
jpp types are complete) suppresses implicit moves — RnnScorer precedent.

### §4.2 load()

1. Null/env-model checks like RnnScorer::load (env null →
   InvalidParameter; `env->coreHolder() == nullptr` → InvalidState).
2. If `core->features().patternStatic == nullptr`:
   `JPP_RETURN_IF_ERROR(env->initFeatures(jumandic::jumandicStaticFeatures()));`
   — `jumandic::jumandicStaticFeatures()` (jumandic_env.cc:228); declare
   `using jumanpp::Status;` at TU top (JPP macro expands unqualified
   `Status` — standing rename hazard class, 2-TU pattern).
   If patternStatic was already non-null, SKIP (idempotent; the gate
   fixture's raw env has null features, exercising the init path; a
   hypothetical second load after JumanppExec skips it).
3. Capture §4.1 members. `numPatterns_`:
   ```cpp
   const auto& fspec = core->spec().features;
   numPatterns_ = (u32)(fspec.pattern.size() - (size_t)fspec.numUniOnlyPats);
   ```
4. Allocate: `mgr_.reset(new Manager{1 << 22}); auto* pool =
   mgr_->core().get();` then `ngram_->allocateBuffers(&fbuf_, {kMax+1,
   kMax+1}, pool)` (gen allocateBuffers:556-566 allocates t1 = 37·rows,
   t2 ×2 = 4·rows, valBuf1/2 = max(32,37,4)=37 slots, scoreBuf; sets
   `fbuf_.currentElems = ~0u` — always set currentElems before kernel
   use). Then `emptyCtx_.reset(new ExtraNodesContext{pool, (i32)numFeatures_, (i32)core->spec().features.numPlaceholders});`
5. `loaded_ = true` LAST (commit flag).

### §4.3 scoreSequence(surface, morphemes, out)

Guards in contract order: (1) `!loaded_ || out == nullptr` → false;
(2) `morphemes.size() > kMaxMorphemes` → false; (3) any
`morphemes[i] >= dic_->size()` → false.

4. `out` is NOT touched until success (contract: false leaves *out
   untouched) — accumulate into locals, write at the end.

5. Node batch (N = k+1 ≤ 4097):
   - `jumanpp::core::analysis::AnalysisInput input{surface.size() + 1};`
     (right-sized: ctor reserves maxSize; default 8 KiB would reject
     long candidates), `if (!input.reset(surface).isOk()) return false;`
     — reset = preprocessRawData (characters.cc:259-276: pure UTF-8
     split + class, NO NFC; InvalidParameter on bad UTF-8;
     InvalidState at > 65535 cps via LatticePosition=u16) and rejects
     byte size > maxSize.
   - NodeInfo construction: walk `input.codepoints()` ONCE with a byte
     cursor; for morpheme j advance the cursor across
     `dic_->surface(id_j)` bytes (each InputCodepoint.bytes is its
     UTF-8 byte range):
     ```cpp
     u32 cpPos = 0; size_t bytePos = 0;
     for j: start_j = cpPos;
            size_t byteEnd = bytePos + (size_t)dic_->surface(id_j).size();
            while (bytePos < byteEnd) { bytePos += cps[cpPos].bytes.size(); ++cpPos; }
            end_j = cpPos;
     ```
     Then the alignment guard: `if (cpPos != cps.size()) return false;`
     (byte-walk landed exactly at the codepoint-array end ⇔ surface is
     the concat of the surfaces; subsumes the Σ-cp check; overshoot
     would have thrown/rejected inside the loop bounds — use
     `cps[cpPos]` guarded by cpPos < cps.size(), mismatch → false).
     Node j = `core::NodeInfo{core::EntryPtr{dic_->at(id_j).entryPtrRaw},
     (u16)start_j, (u16)end_j}`; EOS node =
     `{core::EntryPtr::EOS(), (u16)L, (u16)L}` with L = cps.size()
     (probe line 188-189 shape; EOS entry row auto-fills from the
     special ptr, feature_impl_types.h:121-131).
6. Kernel invocation (probe manualRescore verbatim, ONE batch):
   ```cpp
   std::vector<core::NodeInfo> nodeInfos;        // [m1..mk, EOS]
   std::vector<jumanpp::i32> entryStore(N * numFeatures_);
   util::Sliceable<i32> entryRows{MutableArraySlice<...>, numFeatures_, N};
   std::vector<jumanpp::u64> patStore(N * numPatterns_);
   util::Sliceable<u64> patternMatrix{MutableArraySlice<...>, numPatterns_, N};
   std::vector<float> t0(N, 0.f);
   jumanpp::core::features::FeatureBuffer fb = fbuf_;   // LOCAL copy:
     slice mutation (per-row re-pointing) never touches fbuf_'s
     originals; the underlying pool memory is shared.
   util::fill(fb.valueBuffer1, 0u);   // LOAD-BEARING per call: item 0
     of the batch reads the ORIGINAL valueBuffer1 slots as weight
     indices (gen:943 buf1.swap(buf2), gen:952 weights.at(buf2.at(0)));
     probe validated the zero-fill; stale reuse residues would poison
     item 0 — hence fill at EVERY call start. The original valueBuffer2
     is never read (item 0 only writes buf1; item i reads item i−1's
     writes) — no fill needed.
   core::features::impl::PrimitiveFeatureContext pfc{
       emptyCtx_.get(), *fields_, entries_, input.codepoints()};
   fb.currentElems = (u32)N;
   pat_->patternsAndUnigramsApply(&pfc, ArraySlice<core::NodeInfo>{nodeInfos},
       entryRows, &fb, patternMatrix, scorerMut, MutableArraySlice<float>{t0});
   ```
   Sliceable ctor asserts data.size == rowSize·numRows (probe trap):
   size stores EXACTLY N·numFeatures_ / N·numPatterns_.
7. Per-connection steps (probe lines 214-255 verbatim):
   save `t1Orig/t21Orig/t22Orig = fb.t1Buffer/t2Buffer1/t2Buffer2`;
   `numBigrams = ngram_->numBigrams()` (37), `numTrigrams` (4);
   for i in [0, N): p1row = fill(bosRow_) then memcpy patStore row i−1
   (i ≥ 1); p2row likewise from i−2 (i ≥ 2); `fb.currentElems = 1`;
   re-point `fb.t1Buffer/t2Buffer1/t2Buffer2` to offset i·num with
   remaining-length tails (probe slice forms); `res[0] = t0[i]`;
   `ngram_->applyBiStep2(&fb, {p1row}, scorerMut, res)`;
   `ngram_->applyTriStep2(&fb, {p1row})`;
   `ngram_->applyTriStep3(&fb, {p2row}, scorerMut, res)`;
   `steps[i] = res[0]`.
   BOS row constant = `bosRow_` (LatticeConstructionContext::addBos
   semantics, probe line 214).
8. `out->steps = std::move(steps); out->total = Σ steps (left-to-right,
   float)`; return true.

### §4.4 GATE semantics (what makes this stock-faithful)

Per-connection linear score of node i == stock
`boundary(b_i)->scores()->forPtr(c_i).at(0)` where the stock path node
and our Morpheme are the SAME record (entryPtrRaw equality). Total =
stock's Σ at(0) + EOS at(0) within accumulated float drift (per-step
1e-4 gate is the binding one, probe: |diff| ≤ 2.4e-7 observed; the
≤2.4e-7 residuals are documented -ffast-math reassociation variance
between the two gen publish sites — do NOT chase further, b29).

## §5 Ground truth / provenance pins

- probe_linear1_run.log: GATE-PASS on 今日は医者に行く (5 nodes + EOS),
  本を読んだ (3 nodes + EOS — the original draft's "(4 + EOS)" was the
  k+1 STEP count transcribed as a node count; §9 D2), 東京大学
  (2 + EOS); pattern rows bit-exact,
  scores |diff| ≤ 2.4e-7. Pinned values (display-only, NEVER test pins):
  今日 2.032341, は 0.443283, 医者 0.037668, に −0.305298, 行く
  0.186155, EOS 0.513118; 本 0.159547, を −0.139700, 読んだ 0.087600,
  EOS 0.384160; 東京 1.390001, 大学 0.760874, EOS 0.372125.
- Stored pattern-row width = 14 (NOT spec 38): analyzer_impl.cc:333-348
  default setStoreAllPatterns(false); uniOnly slots never stored/read.
  entries().numFeatures() = 8 = LatticeConfig entrySize.
- valueBuffer1 zero-fill reason: gen jpp_jumandic_cg.cc:943/952 (see
  §4.3 step 6). allocateBuffers: gen:556-566; `currentElems = ~0u` at
  gen:559 — always set currentElems before kernels.
- ExtraNodesContext never dereferenced for dic/BOS/EOS sequences:
  providedFeature early-returns (feature_impl_types.h:108-112 —
  non-special, EOS, BOS all return 0 before touching extraCtx_);
  empty-ctx construction validated by the probe passing the analyzer's
  own ctx — production passes an EMPTY one (b29 decision).
- EntryPtr: explicit ctor from i32 (core_types.h:25); positive = dic
  ptr (isSpecial ⇔ < 0, :28); BOS/EOS/Invalid raw constants :46-59.
- NodeInfo start/end = CODEPOINT positions (core_types.h:86
  numCodepoints() = end − start); LatticePosition = u16
  (lattice_config.h:18); AnalysisInput::reset rejects > 65535 cps
  (analysis_input.cc:24-29) and invalid UTF-8 (characters.cc:267-268).
- preprocessRawData = pure UTF-8 split + char class, NO NFC
  normalization (characters.cc:259-276).
- initFeatures: env.cc:48 → core_->initialize; jumandic factory
  jumandic_env.cc:228; JumanppExec::init calls it (jumandic_env.cc:53)
  — the ENGINE never runs JumanppExec, hence §4.2 step 2.
- Per-boundary batch replication is a KNOWN TRAP (deferred bi/tri
  across batches reads stale t1/t2 state) — the SINGLE [path+EOS]
  batch is the validated shape; do not deviate (b29).
- score_compat_test.cpp:46 `kScoreTol = 1e-4f`; SharedFixture +
  JumanppExec pattern (:52-98) is the gate fixture idiom to mirror.

## §6 Test matrix (tests/linear_scorer_test.cpp, target
eternitype_linear_test) + predicted honest RED

Shared lazy fixture (Catch2 sequential; score_compat precedent):
- raw `JumanppEnv env` + `loadModel` (NO JumanppExec on this env →
  LinearScorer::load MUST self-initFeatures — this fixture shape makes
  the engine load order the ONLY tested path);
- `MorphemeDictionary dict` + `LinearScorer scorer` (load(env, &dict,
  &scorer));
- stock side: `JumanppExec exec` (separate env, conf.in flags verbatim,
  score_compat fixture lines 84-91);
- `(entryPtrRaw → MorphemeId)` index: sorted
  `std::vector<std::pair<jumanpp::i32, MorphemeId>>` built once from
  dict (1.78 M, ~14 MB) — binary search; uniqueness is guaranteed
  (raw ptr is per-record).
- `ok()` aggregates env/dict/scorer/exec flags; every live case starts
  `REQUIRE(fixture.ok())`.

Gate helper (mirrors score_compat's collect-and-compare): analyze
(kanji input) → fillTop1 path walk (ConnectionPtr; node =
`lat->boundary(c.boundary)->starts()->nodeInfo().at(c.right)`;
`linear = bnd->scores()->forPtr(c).at(0)`; EOS from
`boundary(nbnd−1)->starts()->beamData().at(0).ptr`, guard nbnd > 3) →
match each path node via entryPtrRaw index (REQUIRE matched & unique
ids) → `scoreSequence(inputString, matchedIds)` → per-step compare
|diff| < 1e-4 (score_compat's kScoreTol idiom) + EOS step + total vs
stock Σ (margin 1e-3).

Cases:
- L-C1 gate 今日は医者に行く (5 nodes + EOS): per-step 1e-4, total
  1e-3; WITNESS CHECKs: concat of matched dic surfaces == input string
  (the §2 concat-contract precondition, once); every matched
  entryPtrRaw > 0.
- L-C2 gate 本を読んだ (3 nodes + EOS — §9 D2; conjugated 読んだ
  record — entry-row fill for conjugations).
- L-C3 gate 東京大学 (2 + EOS).
- L-C4 gate コンピューター (1 + EOS; katakana script-class coverage
  for codepoint prim features).
- L-C5 reuse determinism: scoreSequence(A=本を読んだ ids) → r1;
  (B=東京大学 ids) → rB; (A) → r2; REQUIRE r1.steps == r2.steps
  bitwise (float ==) && r1.total == r2.total. Proves the buffer-reuse
  contract incl. the per-call valueBuffer1 zero-fill.
- L-C6 synthetic id → false: ids = {0, dict.size()}; REQUIRE_FALSE;
  *out untouched (use a sentinel-filled LinearScores, REQUIRE steps
  unchanged... simpler: REQUIRE_FALSE only — the untouched contract is
  documented, not tested).
- L-C7 not-loaded → false: locally default-constructed LinearScorer
  (no fixture use), scoreSequence("あ", {0}) → REQUIRE_FALSE. The ONLY
  case not gating on the fixture.
- L-C8 empty sequence contract: scoreSequence("", {}) → REQUIRE true;
  steps.size() == 1; total == steps[0]; std::isfinite both. (BOS→EOS
  only; stock-unverifiable — nbnd==3 gotcha — documented as such.)
- L-C9 capacity guard: ids = 4097 × {id of 今日}; surface = 今日's
  surface. Guard 2 fires BEFORE guard 5 (surface is NOT the concat) →
  REQUIRE_FALSE. Pins guard ORDER.
- L-C10 misalignment: ids = {今日, は}, surface = 今日は医者に行く
  (byte-walk overshoots the array → cpPos mismatch... note: overshoot
  means byteEnd beyond array → detect via cpPos == cps.size() while
  bytePos < byteEnd → false). REQUIRE_FALSE.

Predicted honest RED (honest stubs: load → Status::InvalidState "not
implemented"; scoreSequence → false):
- L-C1..L-C6, L-C8, L-C9, L-C10 fail at their fixture REQUIRE (9
  cases; L-C9/L-C10's REQUIRE_FALSE parts never reached — the load
  gate fails first);
- L-C7 passes vacuously (1 case).
→ 10 cases | 1 passed | 9 failed | exit 9; ctest 13/14 (only
eternitype_linear_test red). If observation differs, STOP and re-derive
before GREEN.

CMake (lead, at skeleton): target eternitype_linear_test =
tests/test_main.cpp + tests/linear_scorer_test.cpp +
src/scorer/linear_scorer.cpp + src/dictionary/morphemes.cpp; link
jpp_core jpp_jumandic jpp_rnn (jpp_rnn mirrors score_compat's full-stack
link set; harmless) + utf8proc_static NOT needed (no normalize in this
unit — morphemes.cpp doesn't use it)... include dirs =
include + third_party/jumanpp/libs (+ src for
feature_impl_types? score_compat needed only libs/; the linear test
includes core/impl/feature_impl_types.h — probe did with plain -I
jpp/src → include third_party/jumanpp/src as well, decoder_test
precedent CMakeLists:227). ETERNITYPE_TEST_MODEL define like all live
targets.

## §7 Process (TDD cycle)

1. Lead: §1 prereq edit + skeleton (header per §3, honest stubs, CMake
   target + placeholder tests/linear_scorer_test.cpp) → BUILD-OK +
   ctest 14/14 (placeholder passes 0 assertions).
2. RED delegate (fresh Senior-Programmer): write
   tests/linear_scorer_test.cpp per §6 ONLY (+ RED report
   docs/phase5/Implementation_Notes.Linear_RED.md); observe behind the
   BUILD-OK gate; STOP on deviation from the §6 prediction.
3. Lead RED audit (TestCodeReviewer.md; fix myself, never re-delegate).
4. GREEN delegate (fresh Senior-Programmer; writer ≠ implementer):
   edit ONLY src/scorer/linear_scorer.cpp per §4; expect 10/10 +
   ctest 14/14. Deviations from §4 → report, do not silently adopt.
5. Lead REFACTOR + full regression + WALKTHROUGH.md Phase-5 Unit-15
   entry + TASKS.md close line (lean ledger: one line).

## §8 Out of scope / judgment latitude

- Unk-node linear scoring (synthetic ids): false by contract; stock
  unk-node replication (unkCreators content) deferred — document in
  engine wiring (Unit 16: un-scorable ⇒ linear 0 contribution).
- Phase B incremental search-time features (§12): measurement-gated,
  Unit 17+ decision (design line 490).
- BOS as a batch node: NEVER (probe-validated shape has no BOS node;
  BOS enters only via row constants).
- entryStore/patStore member reuse across calls: GREEN may keep them
  per-call locals (probe-verbatim) or hoist to members — judgment
  call, report either way; L-C5 must stay green.
- scoreBuffer: allocated by allocateBuffers, never used by the partial
  step kernels — leave untouched.
- Test-side stock plumbing duplicated from score_compat_test (~50
  lines): leave INLINE per project precedent (fake families inline in
  decoder_test; extraction only at a third consumer — note in
  REFACTOR rationale if unchanged).
- No ranking pins (§14), no hardcoded score values in tests (§17.2
  style: live relay only). The §5 pinned numbers are display-only
  provenance.

## §9 Corrections and audit record (2026-12-10)

Binding corrections applied at the RED stage; the RED suite
(L-C1..L-C10) and the official RED observation reflect them.

- **D1 — lead authoring defect, FIXED:** §2's sketch
  `LinearScorer() = default;` inline in the header cannot compile with
  the pimpl `unique_ptr<Impl>` — the defaulted ctor's cleanup path
  instantiates `~unique_ptr<Impl>` while `Impl` is incomplete at the
  class-definition site. Fix (RnnScorer pattern, rnn_scorer.h:133 /
  rnn_scorer.cpp:204): the header declares `LinearScorer();` +
  `~LinearScorer();`, the .cpp defines BOTH out-of-line (`= default`
  at the skeleton; the GREEN implementation keeps this shape with the
  real Impl).
- **D2 — plan defect, resolved by the RED delegate, upheld at audit:**
  §5/§6 said 本を読んだ "(4 + EOS)". The live stock path is **3 nodes +
  EOS** (本/を/読んだ; probe log nodes = 3; score_compat case 10 asserts
  the same 3-node path; the delegate's own stock probe). "4" was the
  k+1 STEP count including EOS, transcribed as a node count. §5/§6 text
  amended above; the suite pins the live 3.
- **Guard-order claim corrected:** §2 originally said "Guard order is
  contract (tests L-C9/L-C10 depend on 2 firing before 5)". That claim
  was WRONG as stated — L-C9 and L-C10 are REQUIRE_FALSE cases that
  pass under EITHER order (a false result cannot distinguish which
  guard fired), so the tests do not pin the order. The listed order is
  kept for its real grounds: fail-fast economics (capacity is rejected
  before the O(L) buffer reset / byte-walk) and documented semantics
  (guard 5 as the last line of defense). Header doc comment aligned.
  No behavioral change.
- **Official RED (after D1, observed firsthand behind the BUILD-OK
  gate):** 10 cases | 1 passed (L-C7, vacuous — locally constructed
  scorer, no fixture) | 9 failed — every one at `REQUIRE(fx.ok())` |
  binary exit 9; ctest: only eternityype_linear_test red, all other
  targets green. Matches §6's prediction exactly. RED report:
  docs/phase5/Implementation_Notes.Linear_RED.md — exemplary STOP-rule
  behavior (halted on D1 before authoring tests), out-of-repo
  diagnostics clearly labeled, and a live raw-match probe verifying
  all 4 gate inputs match by entryPtrRaw with concat == input.
- **Lead audit verdict: suite ACCEPTED, zero repairs.** Judgment calls
  upheld: L-C8 `steps.size()==1` promoted to REQUIRE (guards the
  steps[0] index); L-C5 non-vacuity sizes (`steps.size() ==
  ids.size()+1`); L-C9 uses surface = 今日's own surface (NOT the
  concat) so guard 5 would fire too — honest given the corrected
  order claim; L-C10 ids from live `collect`. Suite shape:
  SharedFixture = raw JumanppEnv (NO JumanppExec on it, so
  LinearScorer::load's self-initFeatures is the only exercised load
  path = engine order) + dict + scorer + a SEPARATE stock exec (conf.in
  verbatim: nceBias 5.62844432562, unkConstantTerm −3.4748115191,
  unkLengthPenalty −2.92994951022, perceptronWeight 1.0,
  rnnWeight 0.0176); rawIndex = sorted (entryPtrRaw, id) pairs +
  binary search (raw is per-record unique); checkGate = per-step
  |diff| < 1e-4f + total |diff| < 1e-3f, live relay only, no pins.
