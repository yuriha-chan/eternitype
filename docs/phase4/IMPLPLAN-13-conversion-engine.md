# IMPLPLAN-13 — ConversionEngine public API (design §13) + §17.4 engine-level conversion tests

Unit 13 of Phase 4. Predecessors: Units 1–12 (all GREEN/closed). This unit adds the
outermost public API — the façade assembling every existing component — plus the
§17.4 conversion tests with the design-mandated readings auto-check.

Live pre-validation: `docs/phase4/probes/probe_engine.cpp` + `probe_engine_run.log`
(written BEFORE this plan's delegation; the convert() algorithm below is the
probe's `EngineStack::convert` verbatim). All pins cited below are observed there.

## §1 Objective and scope

- `include/jumanpp_ime/engine.h` (FINAL public header) + `src/engine/engine.cpp`.
- `tests/engine_test.cpp` — live-gated §17.4 conversion tests (RED target).
- CMake target `ime_engine_test` (full stack).
- NOT in scope: CLI executable (§14, Unit 14), ConversionSession (§15, Phase 6),
  linear scorer (§12, Phase 5), engine-only RSS measurement (Unit 14), any new
  decoder/constraint behavior.

## §2 Design decisions (with rationale)

### §2.1 API adaptation: `load` returns `Status` + out-param

Design §13 sketches `static ConversionEngine load(const ModelConfig&)` but notes
(line 527): 「上記の API は提案する公開インターフェースであり、Juman++ の既存 API
名を示すものではない」. We use `static Status load(const ModelConfig&,
ConversionEngine*)` — the error-reporting convention of this codebase and of jpp
(`RnnScorer::load`, `MorphemeDictionary::load`; no exceptions anywhere). Failure
modes (bad path, corrupt model, unwritable cache dir) must reach the CLI user as
a message, not an exception.

### §2.2 `ModelConfig` fields

The design names the type but not its fields. Chosen:

- `model_path` (REQUIRED): jumandic `.jppmdl`. Empty → `InvalidParameter`.
- `cache_path` (optional, default `""`): ReadingIndex cache file. `""` = build
  the index in memory, never touch disk (`loadOrBuildReadingIndex` already
  defines empty-path = memory-only). Identity is synthesized inside `load` from
  the model parts + `stat` of `model_path` (Unit 4), so the SAME cache file
  works across invocations and across different path spellings of the model.
- `unknown_penalty` (default `3.0f`): §11 S_local magnitude → `ProductionScorer`
  ctor arg. A scoring parameter lives in load-time config, NOT in
  per-conversion `ConversionOptions` (§13 keeps the design-verbatim option
  struct; C-4 ruling put the knob in the scoring component's configuration).

### §2.3 `convert()` normalizes internally and always enables §11 fallback

The engine is the OUTERMOST caller of the §7 one-normalizer rule: internal
components (constraint, decoder) take normalized input and never re-normalize;
the engine owns normalization so CLI/library users pass raw text (katakana
`コンピューター` works — probe: norm こんぴゅーたー, single-record top-1).
Every `convert` constructs the §11 composite (dictionary ∪ fallback), so ANY
nonempty input yields ≥1 candidate (probe: no-match U+0660×3 → 1 all-synthetic
candidate; invalid UTF-8 `\xff\xfe\x80` → total-function, 1 candidate).

Defensive contracts (public boundary): `options.beam_width == 0` or
`options.nbest == 0` → `{}`; engine not successfully loaded → `{}`.

### §2.4 Id-resolution helpers (CLI JSON + §17.4 auto-check support)

§13's `Candidate.morphemes` stays design-verbatim (raw ids). Callers need
id → string resolution; the synthetic-id contract (unknown.h: id space
`[dic.size(), dic.size()+inputLen)`, fragment p = input[p]) is engine-level
public knowledge now. Exposed:

- `std::string surfaceOf(std::string_view rawReading, MorphemeId id) const`
- `std::u32string readingOf(std::string_view rawReading, MorphemeId id) const`
- `size_t dictionarySize() const`, `float unknownPenalty() const`

`readingOf` dictionary path = `normalize(dic.reading(id))` (the same
normalization the index used); synthetic path = the 1-cp fragment of the
normalized input. Out-of-contract ids (`id >= dictionarySize() + norm.size()`)
return `""`/`{}` defensively. `rawReading` matters only for synthetic ids.
These helpers keep the CLI thin (no duplicated id logic) and make the §17.4
auto-check expressible purely through the public API.

## §3 Public API (engine.h — FINAL, transcribe verbatim)

```cpp
// Unit 13 (Phase 4): ConversionEngine public API (design §13).
// Façade over JumanppEnv + MorphemeDictionary + RnnScorer + ReadingIndex
// (§23: components stay separate; this class only assembles them).
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "util/status.hpp"

#include "jumanpp_ime/decoder.h"      // ConversionOptions, Candidate
#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/reading_index.h"
#include "jumanpp_ime/rnn_scorer.h"

namespace jumanpp {
namespace core {
class JumanppEnv;
}  // namespace core

namespace ime {

// §13 load-time configuration (fields per IMPLPLAN-13 §2.2).
struct ModelConfig {
  std::string model_path;         // jumandic .jppmdl (REQUIRED)
  std::string cache_path;         // ReadingIndex cache; "" = memory-only
  float unknown_penalty = 3.0f;   // §11 S_local magnitude
};

class ConversionEngine {
 public:
  // Loads the model and builds (or cache-loads) every component. On non-Ok,
  // `*result` must be discarded (convert() defensively returns {}).
  static Status load(const ModelConfig& config, ConversionEngine* result);

  // §13 conversion. `reading` = RAW UTF-8 (normalized internally, §2.3).
  // Approximate n-best (§10). Any nonempty input yields >= 1 candidate
  // (§11 fallback). beam_width==0 or nbest==0 -> {}.
  std::vector<Candidate> convert(
      std::string_view reading, const ConversionOptions& options) const;

  // ---- id resolution for candidates' morphemes (§2.4) ----
  // `rawReading` MUST be the same input passed to convert(); it is used
  // only for synthetic ids (id >= dictionarySize()): the fragment is
  // normalized input[id - dictionarySize()]. Out-of-contract ids give
  // ""/{} defensively.
  std::string surfaceOf(std::string_view rawReading, MorphemeId id) const;
  std::u32string readingOf(std::string_view rawReading, MorphemeId id) const;

  size_t dictionarySize() const;   // 0 when not loaded
  float unknownPenalty() const;    // ModelConfig echo

  ConversionEngine();
  ~ConversionEngine();
  ConversionEngine(const ConversionEngine&) = delete;
  ConversionEngine& operator=(const ConversionEngine&) = delete;

 private:
  // In-place construction (RnnScorer is non-movable); see IMPLPLAN-13 §4.1.
  std::unique_ptr<core::JumanppEnv> env_;
  std::unique_ptr<MorphemeDictionary> dic_;
  std::unique_ptr<RnnScorer> rnn_;
  std::unique_ptr<ReadingIndex> index_;
  float unknownPenalty_ = 3.0f;
  bool loaded_ = false;
};

}  // namespace ime
}  // namespace jumanpp
```

## §4 Implementation (engine.cc)

### §4.1 `load` — in-place, commit-flag at end

```cpp
Status ConversionEngine::load(const ModelConfig& config,
                               ConversionEngine* result) {
  if (result == nullptr) {
    return Status::InvalidParameter() << "result must not be null";
  }
  if (config.model_path.empty()) {
    return Status::InvalidParameter() << "model_path must not be empty";
  }
  result->env_ = std::make_unique<core::JumanppEnv>();
  JPP_RETURN_IF_ERROR(result->env_->loadModel(
      StringPiece{config.model_path.data(), config.model_path.size()}));
  result->dic_ = std::make_unique<MorphemeDictionary>();
  JPP_RETURN_IF_ERROR(
      MorphemeDictionary::load(result->env_.get(), result->dic_.get()));
  result->rnn_ = std::make_unique<RnnScorer>();
  // RnnLoadConfig defaults == jumandic.conf.in (shipped invocation).
  JPP_RETURN_IF_ERROR(
      RnnScorer::load(result->env_.get(), result->rnn_.get()));
  JPP_RETURN_IF_ERROR(result->rnn_->buildVocabMap(result->dic_.get(), nullptr));
  ReadingIndexIdentity identity;
  JPP_RETURN_IF_ERROR(computeReadingIndexIdentity(
      *result->env_, config.model_path, &identity));
  result->index_ = std::make_unique<ReadingIndex>();
  JPP_RETURN_IF_ERROR(loadOrBuildReadingIndex(
      config.cache_path, identity, *result->dic_, result->index_.get()));
  result->unknownPenalty_ = config.unknown_penalty;
  result->loaded_ = true;
  return Status::Ok();
}
```

Notes:
- Components load IN PLACE through the engine's own unique_ptrs: `RnnScorer`
  is non-movable (user-declared destructor suppresses implicit moves), so
  load-into-local-then-move is impossible. A failed `load` leaves `*result`
  partially filled but `loaded_ == false` → every public method is safely
  inert; the out-param convention still says discard it.
- Order matters: `buildVocabMap` must run AFTER `MorphemeDictionary::load`
  and BEFORE nothing in particular (the index depends only on readings);
  identity needs the loaded env + the model path for `stat`.
- `loadModel(StringPiece)`: pass `(config.model_path.data(), size())`.
- Include `"jumanpp_ime/reading_index_cache.h"` in engine.cc (identity +
  loadOrBuild are not on engine.h by design — cache framing is not public API).

### §4.2 `convert` — the probe algorithm verbatim

```cpp
std::vector<Candidate> ConversionEngine::convert(
    std::string_view reading, const ConversionOptions& options) const {
  if (!loaded_) return {};
  if (options.beam_width == 0 || options.nbest == 0) return {};
  std::u32string norm = normalize(reading);
  UnknownMorphemeGenerator gen{norm, static_cast<MorphemeId>(dic_->size())};
  ExactReadingWithFallbackConstraint constraint{*index_, norm, gen};
  ProductionScorer scorer{*rnn_, *dic_, &gen, unknownPenalty_};
  DictionarySurfaces surfaces{*dic_, &gen};
  BeamDecoder decoder{scorer, surfaces};
  return decoder.decode(constraint, options);
}
```

All per-call objects are stack-local; nothing mutates engine state →
`convert` is re-entrant and repeatable (E-C14). Constructor argument types
per adapters.h/unknown.h/constraint.h/decoder.h.

### §4.3 `surfaceOf` / `readingOf` / accessors

```cpp
std::string ConversionEngine::surfaceOf(std::string_view rawReading,
                                        MorphemeId id) const {
  if (!loaded_) return {};
  if (id < dic_->size()) {
    auto sp = dic_->surface(id);
    return std::string(sp.data(), sp.size());
  }
  std::u32string norm = normalize(rawReading);
  size_t p = static_cast<size_t>(id) - dic_->size();
  if (p >= norm.size()) return {};
  return toUtf8(norm.substr(p, 1));
}

std::u32string ConversionEngine::readingOf(std::string_view rawReading,
                                            MorphemeId id) const {
  if (!loaded_) return {};
  if (id < dic_->size()) {
    auto sp = dic_->reading(id);
    return normalize(std::string_view(sp.data(), sp.size()));
  }
  std::u32string norm = normalize(rawReading);
  size_t p = static_cast<size_t>(id) - dic_->size();
  if (p >= norm.size()) return {};
  return norm.substr(p, 1);
}
```

`dictionarySize()`/`unknownPenalty()` = `loaded_ ? dic_->size() : 0` /
`unknownPenalty_` echo. StringPiece→string_view conversion is explicit
(`(sp.data(), sp.size())`); `normalize`/`toUtf8` from normalize.h.

### §4.4 CMake (root CMakeLists.txt, appended)

```cmake
# Unit 13 (Phase 4): ConversionEngine public API (§13) + §17.4 conversion
# tests. Full stack; values are §17.2-gated, structure + auto-check only.
add_executable(ime_engine_test
  tests/test_main.cpp
  tests/engine_test.cpp
  src/engine/engine.cc
  src/decoder/adapters.cpp
  src/decoder/beam_decoder.cpp
  src/constraint/constraint.cpp
  src/constraint/unknown.cpp
  src/scorer/rnn_scorer.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/reading_index_cache.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(ime_engine_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(ime_engine_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

target_compile_definitions(ime_engine_test PRIVATE
  JUMANPP_IME_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME ime_engine_test COMMAND ime_engine_test)
```

## §5 Ground truth (all live-observed; probe_engine_run.log lines cited)

| Fact | Value | Provenance |
|---|---|---|
| Dictionary size | 1,778,692 | probe [load] total=…; Unit-2 |
| きょうはいしゃにいく | 10 candidates, ALL all-dictionary (0 synthetic anywhere) | probe SUMMARY |
| コンピューター | top-1 single record id 1370238, all-dic; norm こんぴゅーたー | probe |
| てすとようみとうろくご | 10 candidates, ALL all-dictionary — テスト(てすと)・用・未・登録・後 chain; NO synthetic ids appear | probe |
| All §17.4 coverable inputs | cands=10 (== nbest), autocheck=1 for every candidate | probe |
| No-match (U+0660×3) | exactly 1 candidate, ids 1778692..94 (synthetic), surface == toUtf8(norm), local=−9.0 (=3×−3.0), rnn=−19.214 (=3×1-cp unk exception −6.4047) | probe |
| Empty input | exactly 1 candidate, 0 morphemes, EOS-only score | probe |
| Invalid UTF-8 `\xff\xfe\x80` | total function, 1 all-synthetic candidate, autocheck=1 | probe |
| Stock dictionary coverage | コンピューター record; て|す|とよ|うみ|とうろく|ご all-dic parse | phase0 stock-outputs 06/07 |
| Full engine-stack load + 10 converts | ≈5.8 s wall (index build ≈4 s of it) | probe run |

Design §14's example first surface 今日は医者に行く == probe top-1 for
きょうはいしゃにいく (NOT a test pin — §14: never pin rankings; recorded as
sanity only).

## §6 Test matrix (tests/engine_test.cpp; live-gated like score_compat)

Shared fixture: lazy singleton (Catch2 v2 sequential) loading ONE engine with
`ModelConfig{JUMANPP_IME_TEST_MODEL, /*cache_path=*/"", /*unknown_penalty=*/3.0f}`.
Cases REQUIRE `fx.loaded` FIRST (precondition pattern; per-case diagnostics).
The §17.4 auto-check helper (design line 698 — 完全一致モードの自動検証):

```cpp
void checkCandidates(const ConversionEngine& eng, std::string_view raw,
                     const std::vector<Candidate>& cands) {
  const auto norm = normalize(raw);
  for (const auto& c : cands) {
    std::u32string readings;
    std::string surfaces;
    for (MorphemeId id : c.morphemes) {
      REQUIRE(id < eng.dictionarySize() + norm.size());  // id-space contract
      readings += eng.readingOf(raw, id);
      surfaces += eng.surfaceOf(raw, id);
    }
    REQUIRE(readings == norm);   // §17.4: readings-concat == normalized input
    REQUIRE(surfaces == c.surface);
  }
}
```

| Case | Input / action | Assertions |
|---|---|---|
| E-C1 | fixture load | `loaded`; `dictionarySize() == 1'778'692`; `unknownPenalty() == 3.0f` |
| E-C2 | `load(ModelConfig{"/nonexistent.jppmdl"})` | non-Ok Status |
| E-C3 | `load(ModelConfig{""})` | non-Ok (InvalidParameter contract) |
| E-C4 | cache round-trip: path `/tmp/opencode/jppime_engine_test_cache.ridx`, `std::filesystem::remove` first; engine A (that cfg) then engine B (same cfg) | A Ok + cache file EXISTS; B Ok; mtime(B-load) == mtime(before B) (HIT — no rewrite); `convert(きょうはいしゃにいく)` outputs of A and B are identical (surface+score vectors); `B.unknownPenalty() == 3.0f` (default plumb) |
| E-C5 | はし | ≥1; ≤nbest; auto-check; surfaces pairwise unique |
| E-C6 | きょうはいしゃにいく | ≥1; auto-check; ≥1 candidate with all ids < dictionarySize() (probe: all 10) |
| E-C7 | ほんをよんだ | ≥1; auto-check |
| E-C8 | にわにはにわにわとりがいる | ≥1; ≤nbest; auto-check |
| E-C9 | とうきょうだいがく | ≥1; auto-check |
| E-C10 | コンピューター | ≥1; auto-check; ≥1 all-dictionary candidate (probe: top-1 single record); norm check via engine readingOf == normalize("コンピューター") |
| E-C11 | てすとようみとうろくご | ≥1; auto-check (probe: fully dictionary-covered — do NOT require synthetic ids here) |
| E-C12 | U+0660×3 raw UTF-8 | exactly 1 candidate; all ids synthetic (≥ dictionarySize); `surface == toUtf8(normalize(input))`; `local_score == -9.0f` (3 fragments × default penalty — structural, not a score pin: it is the §11 penalty contract at default) |
| E-C13 | empty input | exactly 1 candidate; empty surface; 0 morphemes |
| E-C14 | independence | convert(きょう…) twice with convert(はし) between → the two きょう… results identical (surfaces + scores + ids) |
| E-C15 | options | `nbest=3` → ≥1 and ≤3; `nbest=1, beam_width=1` → exactly 1; `nbest=0` → {}; `beam_width=0` → {} |
| E-C16 | invalid UTF-8 `\xff\xfe\x80` | total function: 1 candidate; auto-check holds (byte-codepoint fragments) |
| E-C17 | helper defensive contract | `surfaceOf(raw, dictionarySize()+norm.size()) == ""` and `readingOf(...) == {}` for a live input (just past end); `surfaceOf("", 0)` nonempty when loaded (dictionary ids ignore rawReading) |

NEVER pin: rankings, exact surfaces of §17.4 inputs, score magnitudes (except
E-C12's penalty-contract −9.0 = 3 × default penalty, a §11 wiring fact, and
E-C1's size/echo constants).

### §6.1 Predicted honest RED (skeleton per §7: load(valid) → InvalidState stub, convert → {})

- FAIL (15): E-C1, E-C4–E-C17 (every gated case aborts at `REQUIRE(fx.loaded)`
  / `REQUIRE(loadOk)`; E-C2/E-C3-style contracts excepted below).
- PASS (2): E-C2, E-C3 (stub returns non-Ok for any load → these hold
  vacuously at RED; they become regression-bearing after GREEN).
- Exit code = failed-ASSERTION count (Catch2 v2), ≈15 if each gated case
  fails at its first REQUIRE. E-C15/E-C17 sub-assertions after the gate are
  unreached (REQUIRE aborts the case).
- `ctest` at RED: 12/13 targets green, `ime_engine_test` red — by design.

## §7 Process

1. Lead writes skeleton: engine.h (§3 verbatim), engine.cc honest stubs
   (`load` valid-path → `Status::InvalidState() << "ConversionEngine::load
   not implemented (Unit 13 GREEN pending)"`; the two InvalidParameter
   contracts of §4.1 ARE skeleton code — declared one-line contracts;
   `convert` → `{}`; helpers → `""`/`{}`; accessors → 0/3.0f), CMake per
   §4.4, placeholder tests/engine_test.cpp (compiles, "No tests ran" OK).
   Gate: BUILD-OK + ctest all green (12/13 → 13 targets; the new target
   passes with 0 assertions only at this stage — consistent with Unit 11).
2. RED delegation (fresh Senior-Programmer): writes tests/engine_test.cpp
   ONLY (cases E-C1..E-C17 + fixture + auto-check helper per §6), observes
   honest RED per §6.1, reports docs/phase4/Implementation_Notes.Engine_RED.md.
   STOP rule: if a live observation contradicts §5/§6 expectations, STOP and
   escalate — never rewire expectations.
3. Lead semantic audit of the RED suite (TestCodeReviewer.md; fix myself).
4. GREEN delegation (fresh Senior-Programmer, writer ≠ implementer):
   implements src/engine/engine.cpp ONLY per §4; all 17 green; ctest 13/13.
5. Lead REFACTOR + full regression + WALKTHROUGH.md phase-4 update + lean
   TASKS.md line.

## §8 Out of scope / deferred (with rationale)

- Non-default `unknown_penalty` end-to-end test: one extra full engine load
  (~5 s) for a 1-line member plumb covered by GREEN-audit transcription +
  the default-echo pin in E-C1/E-C4; §18 evaluation exercises the knob.
- Engine load-time reporting (stats/duration to stderr): CLI-unit concern.
- `dictionary()` full exposure: not needed by any consumer (§2.4 helpers
  + `dictionarySize()` cover CLI and tests).
- Thread-safety documentation beyond "convert is re-entrant": single-threaded
  CLI is the MVP; §18 latency work decides parallelism later.

## §9 Correction records

- **Target-count slips (2026-12-10, observed at RED and confirmed at GREEN).**
  §6.1's "`ctest` at RED: 12/13 targets green" and §7 step 4's "ctest
  13/13" both predicted 13 total targets; the configure registers **12**
  (the 11 pre-existing targets + `ime_engine_test` as #12). Correct
  statements: RED = 11/12 green (engine red by design), GREEN = 12/12.
  Outcome unaffected — all targets green after GREEN. Recorded by the RED
  delegate (Implementation_Notes.Engine_RED.md §2), confirmed by the GREEN
  delegate (Implementation_Notes.Engine_GREEN.md §2.3) and the Lead's
  own regression run.
- **GREEN observations (2026-12-10).** 17 cases / 663 assertions, exit=0,
  wall ≈16.7 s (inside the §4 budget); three RNN-model load headers =
  fixture + E-C4's A and B; no OOM with two engines alive; A/B candidate
  vectors identical (cache HIT path proven). Lead REFACTOR = no edit:
  the only duplication (synthetic-fragment prefix in surfaceOf/readingOf)
  is shallow and type-divergent; extracting a helper would add indirection
  across two return types for zero behavioral gain. The GREEN delegate's
  removal of stale stub-state comments is upheld (skeleton rationale lives
  in this plan).
