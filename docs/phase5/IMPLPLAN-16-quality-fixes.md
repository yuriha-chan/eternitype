# IMPLPLAN-16 — Conversion-quality fixes (no-EOS ranking, 和語動詞 stems, bad-reading exclusion)

Unit 16 of Phase 5. BINDING plan; no production/test code is written here.

Predecessors: Units 1–15 GREEN/closed. This unit is user-directed and has three
stages that must land in order:

- **Stage A** — removal of the EOS `finish` term from **conversion-end ranking**
  (`decode()` completion ranking only). The user direction is:
  「do not assume [EOS] at end; conversion segment is usually not
  sentence-splitted」. This overrides `design.md:423` and `:431` for conversion
  ranking (and is consistent with `design.md:600`: 「各変換操作の確定時に
  無条件で EOS を入力しないこと」).
- **Stage B** — penalize **和語動詞 stem readings** (`走:はし`, `貼:は`) through
  the already-generic `γ·S_local` slot. The user direction is
  「abolish or penalize 和語動詞 stem reading like 走:はし 貼:は」; the lead
  chose **penalize**.
- **Stage C** — mechanically exclude wrong-reading dictionary records from the
  reading index (frozen union predicate R1k∪R2∪R3∪F4a∪F4b per the m1465
  user confirmation; 84,727 records on the live model). The user direction
  (m1361) is 「we can just detect wrong reading
  entries mechanically like 2-3木 reading き」, plus the 2026-12-10 directives:
  exclude the decorated/auto-alphabet proper-noun class, preserve jukujikun, and
  write the exclusion procedure down. Stage C runs **after** Stage B.

`docs/phase5/INVESTIGATE-eos-stem.md` (and `docs/phase5/probes/probe_stem*`,
`probe_surface*`) is the fact base. No conclusion below contradicts it.
`docs/phase5/INVESTIGATE-badreading.md` (and `probes/probe_badreading*`) is the
Stage-C fact base; §C below is self-contained and binds Stage C.

---

## §0 Context and goal

Three quality defects are fixed:

1. **EOS is currently ranked into conversion candidates.** `runSearch()` is
   already EOS-free (`src/decoder/beam_decoder.cpp:145-159`), but the
   completion stage adds `alpha * scorer.finish(...)` to the final ranked total
   (`:182`). The completion sort (`:189-195`) therefore uses a term that does
   not belong to an input segment that is not a sentence.
2. **A verb stem entry can win a plain reading.** For input `はし`, the live
   model emits `走:はし` (verb stem, pos=動詞, conjForm=語幹) as top-1
   (`docs/phase5/probes/probe_stem_run.log`; live CLI relay in §5). Stem
   records are 20,268 verb records (13,531 kanji-surface stems, 6,737
   surface==reading stems); 8,730 adjective stems exist but are out of scope.
3. **Wrong-reading records are searchable.** `ReadingIndex::build` inserts every
   non-empty reading, so auto-harvested records whose reading is only a
   fragment/decoration-omission of the surface generate candidates (e.g.
   `２−３木:き`). Stage C excludes the 8 union-flagged records at build time.

Goals:

- Stage A: make `Candidate.score` exactly the accumulated search total
  (`α·Σrnn + β·Σlinear + γ·Σlocal − Σpenalty`), with **no EOS term**, while
  keeping the `DecoderScorer::finish` seam intact for the score-fidelity gates.
- Stage B: add a load-time-configured stem penalty to the production scorer so
  that every dictionary record with the resolved `(pos=動詞, conjForm=語幹)`
  signature carries `local_score = −stemPenalty` on both `step()` and
  `stepBatch()` paths. The decoder already accumulates `γ·local` generically;
  no decoder change.
- Stage C: exclude the 8 union-flagged raw `(surface, reading)` records at
  `ReadingIndex::build`, report `badReadingFiltered`, and version the cache
  (payload 2 / format 2 / `filterVersion` 1). No decoder, constraint, scorer or
  dictionary change.

Stage A must land first because Stage B's live engine relay and ranking
observations are defined on the EOS-free `Candidate.score`.

---

## §1 Scope and files touched

| File | Stage | Change |
|---|---|---|
| `src/decoder/beam_decoder.cpp` | A | completion `Candidate.score = hyp.total` (drop `finish`); search/sort/dedup unchanged |
| `include/eternitype/decoder.h` | A | `Candidate.score` comment only (no EOS term) |
| `tests/decoder_test.cpp` | A | rescope the 13 nonzero-finish cases to the new literals |
| `tests/exhaustive_decoder.hpp` | A | oracle accepting-state total without `finish` |
| `include/eternitype/adapters.h` | B | `StemRule`; `resolveStemRule`; ctor param; `stemPenalty()`; `localScoreFor` |
| `src/decoder/adapters.cpp` | B | implement `resolveStemRule`, `localScoreFor`; wire both step paths |
| `include/eternitype/engine.h` | B | `ModelConfig.stem_penalty`; `stemPenalty()`; members |
| `src/engine/engine.cc` | B | resolve stem ids at load; pass `StemRule` to `ProductionScorer`; echo accessor |
| `include/eternitype/cli.h` | B | `CliArgs.stem_penalty` |
| `src/cli/cli.cpp` | B | `--stem-penalty` parse branch (finite float, repeat = last-wins) |
| `src/cli/main.cpp` | B | usage line + pass `args.stem_penalty` into `ModelConfig` |
| `tests/adapters_test.cpp` | B | append A-C15..A-C17 |
| `tests/engine_test.cpp` | B | append E-Q1..E-Q2 |
| `tests/cli_test.cpp` | B | append CLI-Q1..CLI-Q3 |
| `docs/phase5/probes/probe_stemdist.cpp`, `probe_stemdist_run.log` | B | new probe (fact-finding; run before Stage-B GREEN) |
| `include/eternitype/bad_reading.h` | C | new `BadReadingFilter`; `kBadReadingFilterVersion = 1` |
| `src/dictionary/bad_reading.cpp` | C | new: frozen union predicate + R3 single-kanji pair table |
| `include/eternitype/reading_index.h` | C | `uint64_t badReadingFiltered` metric |
| `src/dictionary/reading_index.cpp` | C | exclusion after the empty-reading skip; metric; payloadVersion 2 |
| `include/eternitype/reading_index_cache.h` | C | identity `filterVersion` |
| `src/dictionary/reading_index_cache.cpp` | C | identity `==`, framing formatVersion 2, compute/parse |
| `tests/reading_index_test.cpp` | C | append R-B1..R-B4 |
| `tests/reading_index_cache_test.cpp` | C | rescope C4/C7/C9/C12; extend C1/`checkMetricsEqual`; append C13..C15 |
| `tests/score_compat_test.cpp` | C | case 1 `numReadings` pin → 1068847 |
| `CMakeLists.txt` | C | `src/dictionary/bad_reading.cpp` in the 9 targets compiling `reading_index.cpp` |

No CMake change for Stages A/B (see below). Stage C adds exactly one source
file to every target that already compiles `reading_index.cpp`:
`eternitype_reading_index_test`, `eternitype_cache_test`,
`eternitype_score_compat_test`, `eternitype_constraint_test`,
`eternitype_adapters_test`, `eternitype_unknown_test`,
`eternitype_engine_test`, `eternitype`, `eternitype_cli_test`. No new target,
include dir, or link change (`bad_reading.cpp` needs only `jpp_core`'s exported
`util/` headers, already public).

Stages A/B add no CMake change: `adapters.cpp` gains `core/dic` includes, but
every target compiling it already links `jpp_core`, whose PUBLIC `jpp_util`
include dir exports `third_party/jumanpp/src`
(`third_party/jumanpp/src/util/CMakeLists.txt:39`).

No decoder search, constraint, RNN-scorer, morpheme-dictionary, reading-index,
linear-scorer, or output-shape file is touched beyond the table.

---

## §2 Binding contracts (lead-settled)

### §2.1 Stage A — conversion ranking is EOS-free

- `BeamDecoder::decode()` **must not call** `scorer.finish()` at the completion
  stage. The end-position candidate total is exactly the accumulated
  `hyp.total`:
  ```
  Candidate.score = hyp.total
  ```
- `runSearch()`'s pruning and `tail.total` op order are unchanged
  (`:149-151`): `(((hyp.total + α·score) + β·linear) + γ·local) − penalty`.
  The search was already EOS-free and must stay so.
- The completion sort, surface dedup, nbest truncation and widening stop rule
  are unchanged (`:189-215`, `:240-262`). Only the value/order of `score`
  changes.
- `Candidate.rnn_score = hyp.rnn` (sum of per-step RNN scores) is unchanged.
  After Stage A, with the MVP's `β = 0`, zero transition penalties and the
  generic local slot:
  ```
  Candidate.score = α·rnn_score + γ·local_score
  ```
  exactly (this is the identity Unit 17's re-rank formula relies on).
- `DecoderScorer::finish` **stays** a pure virtual seam; `RnnScorer::finish`
  stays untouched. Direct calls remain the score-fidelity contract:
  `tests/score_compat_test.cpp:218-221` and
  `tests/linear_scorer_test.cpp:184-202` must stay green without edits.
- `tests/exhaustive_decoder.hpp` accepts exactly the same contract: the
  accepting-state total is the accumulated `total`, with no `alpha *
  scorer.finish(rnn)` term (`:54-56`). Its `dfs` step arithmetic, ordering,
  dedup and nbest logic are unchanged.
- `include/eternitype/decoder.h:45` comment changes from “final ranked total
  (EOS included)” to a statement that the total excludes EOS / conversion
  segments are not sentence-split. No type/layout change.
- The empty-input candidate therefore has `score == 0.0f` when the fake scorer
  supplies a nonzero finish decoy.

### §2.2 Stage B — stem signature and penalty semantics

A dictionary morpheme is a **penalized stem** iff both resolved ids match:

```
m.pos      == resolvedPosIdOf("動詞")      // programmatic, never hardcoded 2
m.conjForm == resolvedConjFormIdOf("語幹") // programmatic, never hardcoded 1
```

Per `docs/phase5/INVESTIGATE-eos-stem.md`:
- `conjForm == 1 ⇔ raw conjform string == 語幹` for all 1,778,692 records
  (`probe_stem_run.log:212-213`), so the resolved match is exact.
- `pos == 動詞` removes all 8,843 non-verb `語幹` false positives, leaving
  20,268 verb stems.
- The signature is broader than strict 和語 (it also catches the 251 サ変, 72
  ザ変 and 1 カ変 stems); the pinned rule is `pos + conjForm`, so this is
  accepted.
- The penalty applies to **all** matching verb stems, including the 6,737
  surface==reading (kana) stems, because the pinned signature is
  `pos + conjForm`, not surface≠reading.

Penalty application (both paths, no decoder change):

```
if (morpheme is synthetic)             local_score = −unknownPenalty
else if (morpheme matches stem rule)   local_score = −stemPenalty
else                                   local_score =  0.0f
```

- Synthetic ids (`>= dic.size()`) keep the existing `−unknownPenalty`
  behavior; the two branches are disjoint.
- `step()` and `stepBatch()` must have a **single shared definition** of this
  decision (`localScoreFor(MorphemeId)`), mirroring the existing single
  `prepInput()` rule. `stepBatch()` applies it in the post-pass, exactly where
  it currently applies `−unknownPenalty`.
- Only `local_score` changes; `score` (RNN), `state`, and `rnn_score` are
  untouched. The decoder's `γ·local` slot accumulates generically, so a chain
  with `k` matching stems receives `−k·stemPenalty` in `Candidate.local_score`.
- `StemRule` carries the three values:
  ```cpp
  struct StemRule {
    float penalty = 0.0f;
    uint32_t posId = 0;
    uint32_t conjFormId = 0;
    bool active() const { return posId != 0 && conjFormId != 0; }
  };
  ```
  `{}` (default) disables the feature. This keeps every existing
  `ProductionScorer(fx.scorer, fx.dict, ...)` construction source-compatible
  and behavior-identical (notably U-C10 and U-C12).
- `ProductionScorer::stemPenalty()` echoes the rule's penalty (`0.0f` for the
  default ctor), parallel to `unknownPenalty()`.

### §2.3 Stage B — where the ids are resolved (chosen)

A free production helper lives in the adapter unit:

```cpp
jumanpp::Status resolveStemRule(const jumanpp::core::JumanppEnv& env,
                                const MorphemeDictionary& dic, float penalty,
                                StemRule* result);
```

Algorithm (all programmatic; no raw/resolved id literals):

1. `env.coreHolder()->dic()`; `fieldByName("pos")`, `fieldByName("conjform")`.
   Missing either field ⇒ `Status::InvalidState`.
2. `StringStorageTraversal` over each field's `strings` to find the raw storage
   position of `"動詞"` and `"語幹"` (the `posUnknownPtr` precedent,
   `src/scorer/rnn_scorer.cpp:299-318`).
3. One pass over `MorphemeDictionary`:
   - first record with `m.posPtr == rawPos` ⇒ `posId = m.pos`;
   - first record with `m.conjFormPtr == rawStem` ⇒ `conjFormId = m.conjForm`.
4. Either id still 0 ⇒ `Status::InvalidState` (fail loud; no silently disabled
   feature).
5. Fill `result->penalty/posId/conjFormId`; `Status::Ok`.

Why here: the lookup is a production adapter concern over the live dictionary;
`ConversionEngine::load` calls it once, the probe and the adapter tests can call
the same function (no duplicated traversal), and `ProductionScorer` still
receives a **resolved** `StemRule` through its constructor as pinned. The
engine stores plain scalars (`stemPenalty_`, `stemPosId_`, `stemConjFormId_`)
rather than a `StemRule` member, so `engine.h` does not need to include
`adapters.h`.

### §2.4 Configuration and CLI plumbing

- `ModelConfig` gains `float stem_penalty = 3.0f;` appended after
  `unknown_penalty` (aggregate initialization with the existing 3 arguments
  continues to compile and picks the default).
- `ConversionEngine::load` calls `resolveStemRule` after
  `MorphemeDictionary::load` + `buildVocabMap` (the resolver needs env + dic),
  stores the resolved ids/penalty, and `convert()` passes
  `StemRule{stemPenalty_, stemPosId_, stemConjFormId_}` to `ProductionScorer`.
  A resolver failure fails the whole load (`loaded_` stays false); no silent
  degradation.
- `ConversionEngine::stemPenalty()` echoes the configured value.
- `CliArgs` gains `float stem_penalty = 3.0f;`. `parseCliArgs` accepts
  `--stem-penalty F` exactly like `--unknown-penalty`:
  finite float via `parseFiniteFloat`, missing value rejected, repeated flag
  last-wins, non-finite rejected. `main.cpp` usage line lists it and passes it
  in the `ModelConfig` aggregate.
- Default value `3.0f` is grounded in the new probe (§5). The probe is
  authoritative; if its required penalty exceeds `3.0f`, STOP and escalate
  rather than silently changing the default.

### §2.5 Preserved behavior and byte-identical existing cases

Stage A:
- `tests/decoder_test.cpp` cases **5, 6, 11, 12, 13, 14, D-C19** are left
  byte-identical (zero finish term or same-implementation comparison).
- Every other existing test file is untouched: adapters, unknown, engine, CLI,
  score-compat, linear, constraint, rnn, cache, morphemes, reading-index.
- `score_compat_test` and `linear_scorer_test` stay green because they call
  `finish` directly, never through `BeamDecoder`.

Stage B:
- No existing test case body is edited; all new cases are appended.
- Existing direct `ProductionScorer` constructions (A-C13, A-C14, U-C4,
  U-C6/U-C7/U-C9, U-C10/U-C11/U-C12) use the default disabled `StemRule` and
  remain behavior-identical. In particular U-C10 (`unknownPenalty() == 3.0f`)
  and U-C12 (dictionary-only `local_score == 0.0f`) stay green.
- Existing engine E-C1..E-C17 and CLI 1..13 are structurally written; Stage B
  reorders/penalizes candidates but does not violate their count/shape
  assertions. They remain byte-identical.

---

## §3 API deltas (headers, normative shape)

`include/eternitype/adapters.h` (near `ProductionScorer`):

```cpp
struct StemRule {
  float penalty = 0.0f;
  uint32_t posId = 0;
  uint32_t conjFormId = 0;
  bool active() const { return posId != 0 && conjFormId != 0; }
};

jumanpp::Status resolveStemRule(const jumanpp::core::JumanppEnv& env,
                                const MorphemeDictionary& dic, float penalty,
                                StemRule* result);

class ProductionScorer final : public DecoderScorer {
 public:
  ProductionScorer(const RnnScorer& rnn, const MorphemeDictionary& dic,
                    const UnknownMorphemeGenerator* unknowns = nullptr,
                    float unknownPenalty = 3.0f, StemRule stemRule = {});
  ...
  float unknownPenalty() const;
  float stemPenalty() const;
 private:
  ...
  float localScoreFor(MorphemeId morpheme) const;
  ...
  StemRule stemRule_;
};
```

`include/eternitype/engine.h`:

```cpp
struct ModelConfig {
  std::string model_path;
  std::string cache_path;
  float unknown_penalty = 3.0f;
  float stem_penalty = 3.0f;  // 和語動詞 stem S_local magnitude
};

  float unknownPenalty() const;
  float stemPenalty() const;
...
  float unknownPenalty_ = 3.0f;
  float stemPenalty_ = 3.0f;
  uint32_t stemPosId_ = 0;
  uint32_t stemConjFormId_ = 0;
```

`include/eternitype/cli.h`:

```cpp
  float unknown_penalty = 3.0f;  // --unknown-penalty
  float stem_penalty = 3.0f;     // --stem-penalty
```

No other public type changes.

---

## §4 Algorithms and edit sites

### §4.1 Stage A — `src/decoder/beam_decoder.cpp:182`

Replace:

```cpp
    candidate.score = hyp.total + alpha * scorer.finish(states[hyp.rnnHandle]);
```

with:

```cpp
    // Conversion segments are not sentence-split (design §10 ranking overridden
    // for conversion): end-position ranking uses the accumulated search total.
    candidate.score = hyp.total;
```

Nothing else in `runSearch` changes. `alpha` remains used by `total`.

### §4.2 Stage A — `tests/exhaustive_decoder.hpp:49-66`

The accepting-state push drops the finish term:

```cpp
  if (constraint.accepting(state)) {
    all.push_back(RankedSequence{chain, concatSurface(surfaces, chain), total,
                                 rnnScore});
  }
```

`dfs` still takes `scorer` for `step()`; `alpha` still scales step scores;
`RankedSequence` fields and all sorting/dedup are unchanged.

### §4.3 Stage B — `src/decoder/adapters.cpp`

Includes: add `core/dic/dic_entries.h`, `core/dic/dictionary.h`,
`core/dic/field_reader.h`, `core/env.h`; add `namespace core =
jumanpp::core;` and `using jumanpp::Status;` (or fully qualify).

`resolveStemRule` — exact shape:

```cpp
Status resolveStemRule(const core::JumanppEnv& env, const MorphemeDictionary& dic,
                       float penalty, StemRule* result) {
  if (result == nullptr) {
    return Status::InvalidParameter() << "resolveStemRule: null result";
  }
  const core::CoreHolder* core = env.coreHolder();
  if (core == nullptr) {
    return Status::InvalidState() << "resolveStemRule: model not loaded";
  }
  const core::dic::DictionaryHolder& d = core->dic();
  const core::dic::DictionaryField* posField =
      d.fieldByName(StringPiece("pos"));
  const core::dic::DictionaryField* conjFormField =
      d.fieldByName(StringPiece("conjform"));
  if (posField == nullptr || conjFormField == nullptr) {
    return Status::InvalidState()
           << "resolveStemRule: pos/conjform field absent";
  }
  const auto rawPosition = [](const core::dic::DictionaryField* field,
                              StringPiece value) -> int32_t {
    core::dic::impl::StringStorageTraversal trav{field->strings};
    StringPiece sp;
    while (trav.next(&sp)) {
      if (sp == value) return trav.position();
    }
    return -1;
  };
  const int32_t rawPos = rawPosition(posField, StringPiece("動詞"));
  const int32_t rawStem = rawPosition(conjFormField, StringPiece("語幹"));
  if (rawPos < 0 || rawStem < 0) {
    return Status::InvalidState()
           << "resolveStemRule: 動詞/語幹 not in dictionary storage";
  }
  uint32_t posId = 0;
  uint32_t conjFormId = 0;
  for (size_t i = 0; i < dic.size(); ++i) {
    const Morpheme& m = dic.at(i);
    if (posId == 0 && m.posPtr == rawPos) posId = m.pos;
    if (conjFormId == 0 && m.conjFormPtr == rawStem) conjFormId = m.conjForm;
    if (posId != 0 && conjFormId != 0) break;
  }
  if (posId == 0 || conjFormId == 0) {
    return Status::InvalidState()
           << "resolveStemRule: resolved id not found";
  }
  result->penalty = penalty;
  result->posId = posId;
  result->conjFormId = conjFormId;
  return Status::Ok();
}
```

Single local-score definition and both paths:

```cpp
float ProductionScorer::localScoreFor(MorphemeId morpheme) const {
  if (morpheme >= dic_->size()) {
    return -unknownPenalty_;
  }
  if (stemRule_.active()) {
    const Morpheme& m = dic_->at(morpheme);
    if (m.pos == stemRule_.posId && m.conjForm == stemRule_.conjFormId) {
      return -stemRule_.penalty;
    }
  }
  return 0.0f;
}

RnnStepResult ProductionScorer::step(const RnnState& from,
                                     MorphemeId morpheme) const {
  RnnStepResult result = rnn_->step(from, prepInput(morpheme));
  result.local_score = localScoreFor(morpheme);
  return result;
}
```

`stepBatch` post-pass becomes:

```cpp
  for (size_t i = 0; i < results.size(); ++i) {
    results[i].local_score = localScoreFor(requests[i].morpheme);
  }
```

Accessor:

```cpp
float ProductionScorer::stemPenalty() const { return stemRule_.penalty; }
```

Ctor stores `stemRule_(stemRule)`.

### §4.4 Stage B — `src/engine/engine.cc` load / convert / accessor

Load order becomes (insert after `buildVocabMap`; the index identity does not
depend on this step):

```
JumanppEnv::loadModel
  → MorphemeDictionary::load
  → RnnScorer::load + buildVocabMap
  → resolveStemRule(*env_, *dic_, config.stem_penalty, &rule)   [new]
  → computeReadingIndexIdentity → ReadingIndex cache load/build
  → unknownPenalty_, stemPenalty_, loaded_ = true
```

```cpp
  JPP_RETURN_IF_ERROR(result->rnn_->buildVocabMap(result->dic_.get(), nullptr));
  StemRule stemRule;
  JPP_RETURN_IF_ERROR(resolveStemRule(*result->env_, *result->dic_,
                                      config.stem_penalty, &stemRule));
  result->stemPenalty_ = stemRule.penalty;
  result->stemPosId_ = stemRule.posId;
  result->stemConjFormId_ = stemRule.conjFormId;
```

`convert()` scorer construction:

```cpp
  ProductionScorer scorer{*rnn_, *dic_, &gen, unknownPenalty_,
                          StemRule{stemPenalty_, stemPosId_, stemConjFormId_}};
```

Accessor:

```cpp
float ConversionEngine::stemPenalty() const { return stemPenalty_; }
```

### §4.5 Stage B — CLI (`src/cli/cli.cpp`, `src/cli/main.cpp`)

- Add `token == "--stem-penalty"` to the value-flag test and branch:
  ```cpp
  } else if (token == "--stem-penalty") {
    Status status = parseFiniteFloat(token, value, &args->stem_penalty);
    if (!status.isOk()) return status;
  }
  ```
- `main.cpp` usage line gains `[--stem-penalty F]`; the load aggregate becomes
  `ModelConfig{args.model_path, args.cache_path, args.unknown_penalty,
  args.stem_penalty}`.

### §4.6 Stage B — probe `docs/phase5/probes/probe_stemdist.cpp`

Standalone fact-finding probe (build recipe below), run after the Stage-B
skeleton exists (it uses `resolveStemRule`) and before Stage-B GREEN. It must
not contain assertions and must not become a test.

Method (mirrors `probe_unkdist`):

1. Load env + `MorphemeDictionary` + `RnnScorer` + `buildVocabMap` +
   `ReadingIndex`.
2. `resolveStemRule(env, dic, 0.0f, &rule)`; print the resolved ids and a count
   of dictionary records matching the rule.
3. Resolve the `名詞` pos id programmatically with the same
   `StringStorageTraversal` + first-record scan (probe-local helper; no id
   literals).
4. Build `UnknownMorphemeGenerator` + `ExactReadingWithFallbackConstraint` +
   `ProductionScorer(scorer, dic, &gen, 3.0f, rule-with-penalty-0)` +
   `BeamDecoder`; decode each input in the sweep list
   {`はし`, `おも`, `み`, `ね`, `き`, `い`} (lead amendment: one input cannot
   ground a default) with `ConversionOptions{512, 1000, 1.0f, 0.0f, 1.0f}`
   (EOS-free after Stage A; penalty 0 in the probe).
5. Per input, classify every candidate and print one line per candidate:
   `input`, `surface`, `morphemes`, `score`, `rnn_score`, `local_score`, and
   class `stem` (contains ≥1 rule record), `noun` (all morphemes have `pos ==
   名詞Id`), or `other`.
6. Also print direct `RnnScorer::step(bos, {rnnId, len})` scores for the
   `走:はし` stem record and the single-record noun parses `橋/箸/端`
   (records selected by surface **for display only**; no ids pinned).
7. Per input `i`: `stemTotals_i` = totals of all stem-class candidates;
   `nounTotals_i` = totals of all noun-class candidates;
   `requiredPenalty_i = max(0, max(stemTotals_i) − min(nounTotals_i))`
   (an input with no noun-class candidate contributes 0 — nothing to rank
   below);
   `requiredPenalty = max over the sweep`; recommended default =
   `ceil(requiredPenalty * 2) / 2` (0.5 grid).
   Print the per-input table plus the primary comparison (`走:はし` vs
   `橋/箸/端`) separately.

The plan's default `3.0f` is accepted iff the printed `requiredPenalty <=
3.0f`. If not, STOP and escalate (Lead decides whether to change
`ModelConfig::stem_penalty`).

Build recipe (same standalone pattern as `probe_stem.cpp`): compile
`probe_stemdist.cpp` with the adapter-test source set —
`src/decoder/adapters.cpp`, `src/decoder/beam_decoder.cpp`,
`src/constraint/constraint.cpp`, `src/constraint/unknown.cpp`,
`src/scorer/rnn_scorer.cpp`, `src/dictionary/reading_index.cpp`,
`src/dictionary/morphemes.cpp`, `src/util/normalize.cpp` — plus
`-Iinclude -Ithird_party/jumanpp/libs` and the `jpp_core jpp_jumandic jpp_rnn
utf8proc_static` link group. Log to `probe_stemdist_run.log`.

---

## §5 Provenance / ground truth

| Fact | Evidence |
|---|---|
| `decode()` adds `α·finish` only to `Candidate.score`, not to search/pruning or `rnn_score` | `src/decoder/beam_decoder.cpp:145-159`, `:182-183` |
| Completion sort is score desc, then `morphemes <`; dedup by surface; nbest truncation | `beam_decoder.cpp:189-213` |
| `finish` seam: `ProductionScorer::finish` delegates to `RnnScorer::finish` | `src/decoder/adapters.cpp:80-82`, `src/scorer/rnn_scorer.cpp:448-455` |
| Score-fidelity gates call `finish` directly, no `BeamDecoder` | `tests/score_compat_test.cpp:218-221`; `tests/linear_scorer_test.cpp:184-202` |
| Oracle currently adds `α·finish` at accepting states only | `tests/exhaustive_decoder.hpp:54-56` |
| Nonzero-finish decoder cases and line anchors | `tests/decoder_test.cpp` case 1 `:186,:204`; 2 `:220,:241-243`; 3 `:257-258,:276,:279`; 4 `:292,:316-318,:326-328,:330-332`; 7 `:404-432`; 8 `:445,:466-467`; 9 `:481,:500-503`; 10 `:516,:537,:545`; D-C15 `:757,:783-787`; D-C16 `:802,:828-829`; D-C17 `:843,:869-870`; D-C18 `:888,:909-910`; D-C20 `:964,:990-991,:994-995` |
| Zero-finish cases stay numerically EOS-blind | case 5 `:363-364`; 6 `:398,:401`; 12/13 FakeScorer finish empty `:75-78`; 14 `:740-743` |
| design clauses overridden for conversion ranking | `/workspace/design.md:423` (`hyp.total_score += finish_score(hyp)`), `:431` (rank with EOS); `:600` already says conversion-end ≠ sentence-end / no unconditional EOS |
| Stem signature: raw `語幹` = resolved conjForm 1 (29,111), resolved pos 2 = 20,268; adjective stems 8,730; no noun stems | `docs/phase5/probes/probe_stem_run.log:206-326`; `INVESTIGATE-eos-stem.md` §1 |
| Raw ids are model-specific; `Morpheme` exposes resolved ids | `src/dictionary/morphemes.cpp:109-117`; `include/eternitype/morphemes.h:59-62` |
| `posUnknownPtr` precedent: StringStorageTraversal over the pos column, then store the position | `src/scorer/rnn_scorer.cpp:299-318` |
| `conjForm == 1 ⇔ raw string 語幹` across all records | `probe_stem_run.log:212-213` |
| Live はし relay (current binary, pre-Stage-A; `score` still includes EOS, so use `rnn_score`): `走` −7.27379, `箸` −8.24789, `橋` −7.48027, `端` −8.18395 | `build/eternitype/eternitype --model third_party/jumanpp/model/jumandic.jppmdl --nbest 10 --json はし` (provisional; re-observed by the new probe after Stage A) |
| Provisional threshold: to put `走` below the lowest noun (`箸`, −8.24789) needs `P > 0.974`; the chosen default `3.0` leaves ≈2.0 margin | arithmetic from the row above; **display/provisional only, never a test pin** |
| Engine/CLI/unknown tests are structural, not EOS/ranking pins | `tests/engine_test.cpp:22-23,:84-89,:168-206,:332-357`; `tests/unknown_test.cpp:167-169,:379-389`; `tests/cli_test.cpp:267`; `INVESTIGATE-eos-stem.md` §2(b) |
| Build/test command | `export PATH="$HOME/.local/bin:$PATH"; cmake --build build/eternitype -j 2; ctest --test-dir build/eternitype --output-on-failure` |

No real-model ranking, surface, or score magnitude is used as a test
expectation (§14). The Stage-A decoder literals are arithmetic from the fake
universes, evaluated in the fixed §2.3 op order.

---

## §6 Per-stage test matrix and predicted honest RED

General RED gate: every prediction below assumes **BUILD-OK** — the target
compiles and Catch2 runs. A compile/link failure, or a fixture load failure
caused by skeleton code, is not an honest RED; STOP and escalate. Catch2 v2's
process exit code is the number of failed assertions.

### §6.1 Stage A — decoder tests (`tests/decoder_test.cpp` + oracle)

The RED delegate edits only the two test files. Production still adds
`finish`, so every rescoped nonzero-finish case fails on its score literal;
the zero-finish cases stay green. All finish decoys are **retained** so the
tests remain discriminating after Stage-A GREEN.

| Case | New expected total (exact expression) |
|---|---|
| Unit9 1 | `CHECK(result[0].score == 0.0f);` (`finishScore[0] = 0.75f` stays as decoy) |
| Unit9 2 | `(((0.0f + 1.0f * 1.5f) + 1.0f * (-0.25f)) + 1.0f * 2.0f)` = 3.25; `rnn_score` unchanged |
| Unit9 3 | `result[0]` (`mB`) `(0.0f + 1.0f * 1.5f)`; `result[1]` (`mA`) `(0.0f + 1.0f * 0.5f)`; order unchanged |
| Unit9 4 | narrow `AE` `((0.0f + 1.0f * 5.0f) + 1.0f * 0.2f)`; wide `BE` `((0.0f + 1.0f * 1.0f) + 1.0f * 9.0f)`; wide `AE` same as narrow |
| Unit9 7 | both `(0.0f + 1.0f * 1.0f)`; tie-break `morphemes <` keeps `mA` (7) before `mB` (8); title becomes “equal totals fall back to the morpheme-chain tie-break” |
| Unit9 8 | `((3.0f * 1.5f + 3.0f * (-0.25f)) + 3.0f * 2.0f)` = 9.75 |
| Unit9 9 | `((((0.0f + 1.0f * 1.5f) + 1.0f * (-0.25f)) - 2.5f) + 1.0f * 2.0f)` = 0.75 |
| Unit9 10 | `expectedScore = expectedRnn` (`= ((((0.1+0.1)+0.1)+0.1)+0.1)+0.1` = 0.6) |
| D-C15 | `((((((0.0f + 1.0f * 1.5f) + 2.0f * 1.0f) + 1.0f * (-0.25f)) + 2.0f * 1.0f) + 1.0f * 2.0f) + 2.0f * 1.0f)` = 9.25 |
| D-C16 | `(((0.0f + 1.0f * 1.5f) + 1.0f * (-0.25f)) + 1.0f * 2.0f)` = 3.25 |
| D-C17 | `(((0.0f + 1.0f * 1.5f) + 1.0f * (-0.25f)) + 1.0f * 2.0f)` = 3.25 |
| D-C18 | same as D-C17 = 3.25 |
| D-C20 | `BE` `((0.0f + 1.0f * 1.5f) + 1.0f * 0.2f)` = 1.7; `AE` `((0.0f + 1.0f * 0.5f) + 1.0f * 0.2f)` = 0.7; `expandCalls` unchanged |

Unchanged (byte-identical): Unit9 cases 5, 6, 11, 12, 13, 14 and D-C19.
`tests/exhaustive_decoder.hpp` drops only the accepting-state finish term;
cases 12/13 still pass at RED because their FakeScorer finish map is empty.

Predicted Stage-A RED:

- `eternitype_decoder_test`: **20 cases | 7 passed | 13 failed | exit 18**
  (failed assertions: case1 1, case2 1, case3 2, case4 3, case7 2, case8 1,
  case9 1, case10 1, D-C15 1, D-C16 1, D-C17 1, D-C18 1, D-C20 2).
- `ctest`: **13/14 targets green**; only `eternitype_decoder_test` red.
- All other targets (including score-compat and linear) green.

### §6.2 Stage B — new cases

Test helpers use live data only:
- `resolveStemRule(fx.env, fx.dict, penalty, &rule)` (production helper).
- first record with `m.pos == rule.posId && m.conjForm == rule.conjFormId`
  (verb stem).
- first record with `m.pos == rule.posId && m.conjForm != rule.conjFormId`
  (verb non-stem).
- a non-verb stem: resolve the `形容詞` pos id with the same
  `StringStorageTraversal`/first-record pattern, then first record with that
  pos and `m.conjForm == rule.conjFormId` (the 8,730 adjective stems; must not
  be penalized).
No dictionary/pos/conjForm id or score value is pinned.

`tests/adapters_test.cpp` (append):

| Case | Action | Assertions |
|---|---|---|
| A-C15 | `StemRule{2.5f, posId, conjFormId}`; `ProductionScorer(fx.scorer, fx.dict, nullptr, 3.0f, rule)`; step a verb stem, a verb non-stem, and the default-constructed adapter | stem `local_score == -2.5f`; RNN `score`/state equal direct `RnnScorer::step`; non-stem `local_score == 0.0f`; default adapter `stemPenalty() == 0.0f` and stem `local_score == 0.0f` |
| A-C16 | same rule; step the adjective-stem record and a verb non-stem | both `local_score == 0.0f` (pos discriminator; adjective stems out of scope) |
| A-C17 | mixed `stepBatch` from BOS: verb stem, verb non-stem, adjective stem, one synthetic id (live generator) | every `batch[i]` equals `ProductionScorer::step` for score/local/state; stem local `-2.5f`; non-stem/adjective `0.0f`; synthetic `-3.0f` |

`tests/engine_test.cpp` (append; `E-Q` namespace avoids the Unit-17
`E-C18..E-C25` numbers):

| Case | Action | Assertions |
|---|---|---|
| E-Q1 | shared live fixture | `stemPenalty() == 3.0f`; existing `unknownPenalty() == 3.0f` unchanged |
| E-Q2 | `convert("はし", nbest=1000)` | at least one **all-dictionary** candidate has `local_score == -stemPenalty()` (the synthetic branch is excluded by `allDictionaryIds`, so unknown penalty cannot satisfy it); all candidates have `local_score <= 0.0f` |

`tests/cli_test.cpp` (append):

| Case | Action | Assertions |
|---|---|---|
| CLI-Q1 | `parseArgs(--model M --stem-penalty 2.5 READING)` | Ok; `args.stem_penalty == 2.5f` |
| CLI-Q2 | defaults; then repeated `--stem-penalty 1.0 --stem-penalty 2.0` | default `3.0f`; last wins `2.0f` |
| CLI-Q3 | `--stem-penalty nan` | rejected (non-finite) |

Predicted Stage-B RED (skeleton in §7 B1: API surfaces and
`resolveStemRule` exist; scoring, engine passing and CLI parsing are not yet
implemented):

- `eternitype_adapters_test`: **17 cases | 15 passed | 2 failed | exit 2**
  (A-C15 1 failed assertion, A-C17 1; A-C16 passes as the pos-gate guard).
- `eternitype_engine_test`: **19 cases | 18 passed | 1 failed | exit 1**
  (E-Q2; E-Q1 passes on the echo).
- `eternitype_cli_test`: **16 cases | 14 passed | 2 failed | exit 2**
  (CLI-Q1 and CLI-Q2 fail because `--stem-penalty` is not yet recognized;
  CLI-Q3 passes vacuously, rejected as an unknown flag).
- Unchanged targets: `eternitype_decoder_test` 20/20, `eternitype_unknown_test`
  12/12, and all component targets green.
- `ctest`: **11/14 targets green**; adapters, engine and CLI red by design.
- Total failed cases 5; total failed assertions 5 (per-binary exits as above).

### §6.3 Notes on RED discrimination

- Stage A keeps nonzero `finishScore` decoys in every rescoped case; otherwise
  a removed EOS term would be numerically invisible in some cases.
- Stage A case 7's order assertion alone is **not** discriminating (the tie
  order is the same before and after); its two score checks are the RED
  signal.
- Stage B E-Q2 deliberately requires an **all-dictionary** candidate, because
  synthetic candidates already carry `−unknownPenalty` and could otherwise
  masquerade as a penalized stem.
- Stage B CLI-Q3 is a post-GREEN guard, not a RED discriminator (it passes at
  RED for the wrong reason: unknown flag rejection).
- No GREEN counts are inferred from the RED counts; GREEN acceptance is
  “every case in the affected targets passes”.

---

## §7 Process (three staged TDD cycles)

### Stage A

1. **A-RED** (fresh Senior-Programmer): edit only `tests/decoder_test.cpp` and
   `tests/exhaustive_decoder.hpp` per §6.1; run the build and observe the
   predicted RED. Report `docs/phase5/Implementation_Notes.QualityA_RED.md`.
   STOP on any deviation (including any other target failing).
2. **Lead audit** of the RED suite; fix themselves, never re-delegate.
3. **A-GREEN** (fresh, writer ≠ implementer): edit only
   `src/decoder/beam_decoder.cpp:182` and the `decoder.h:45` comment per §4.1.
   All decoder cases green; full ctest green. Report
   `…QualityA_GREEN.md`.
4. **Lead** REFACTOR + full regression.

### Stage B

1. **B-SKELETON** (Lead): add `StemRule`, `resolveStemRule`,
   `ProductionScorer` ctor/accessor/`localScoreFor` declaration (scoring paths
   unchanged), `ModelConfig.stem_penalty`, engine members/echo, `CliArgs`
   field. `resolveStemRule` is real (the probe and tests need it); the engine
   does **not** call it yet and `convert()` does not pass a rule; the CLI does
   **not** yet parse the flag. Gate: BUILD-OK and all existing targets green
   (the new API is unused by existing call sites).
2. **B-PROBE + B-RED** (fresh Senior-Programmer): write
   `docs/phase5/probes/probe_stemdist.cpp` + run log per §4.6; run it and
   confirm `requiredPenalty <= 3.0f` (otherwise STOP/escalate). Then append
   A-C15..A-C17, E-Q1..E-Q2, CLI-Q1..CLI-Q3 per §6.2 and observe the predicted
   RED. Report `…QualityB_RED.md`. STOP on any skeleton/fixture failure or
   count deviation.
3. **Lead audit** of the probe log and RED suite.
4. **B-GREEN** (fresh, writer ≠ implementer): implement `localScoreFor` and
   wire `step()`/`stepBatch()`; insert `resolveStemRule` into `load()` and pass
   `StemRule` in `convert()`; add the CLI parse branch and `main.cpp` plumb.
   All affected targets green; full ctest green. Report `…QualityB_GREEN.md`.
5. **Lead** REFACTOR + full regression + `WALKTHROUGH.md` Unit-16 entry +
   TASKS.md line.

### Stage C

Runs only after Stage B is GREEN. Contracts, edit sites and the test matrix are
in §C; the cycle repeats the same gates:

1. **C-SKELETON** (Lead): `bad_reading.h` + `bad_reading.cpp` with a
   `return false;` stub, the metric field, the identity field (default 0), and
   the nine CMake source additions. Gate: BUILD-OK, all 14 targets green.
2. **C-RED** (fresh Senior-Programmer): edit the three test files per §C.6 and
   observe §C.6's predicted RED. Report `…QualityC_RED.md`. STOP on any count
   deviation or on any other target failing.
3. **Lead audit** of the RED suite.
4. **C-GREEN** (fresh, writer ≠ implementer): transcribe the §C.4 predicate,
   wire `ReadingIndex::build`, bump payload/format version and `filterVersion`.
   All affected targets green; full ctest green. Report `…QualityC_GREEN.md`.
5. **Lead** REFACTOR + full regression + notes.

Rollback boundary: Stage A is independently revertible (decoder/tests only);
Stage B is independently revertible (adapters/engine/CLI/tests/probe only);
Stage C is independently revertible (`bad_reading.*`, index/cache, three test
files, one CMake source list).

---

## §8 Out of scope

- **`２−３木:き`** (`きしゃのきしゃ` 10th candidate, `INVESTIGATE-eos-stem.md`
  Problem 3): a genuine auto-harvested Wikipedia jumandic record (surface
  `２−３木`, reading `き`, pos 名詞 普通名詞, features `自動獲得:Wikipedia
  Wikipedia上位語:木構造`), verified byte-identical in the raw model trie and
  surface storage. This is dictionary data noise, not a binding/enumeration
  defect; no mechanism is added in Stages A/B of this unit. SUPERSEDED IN PART
  by the user (m1361): "we can just detect wrong reading entries mechanically
  like 2-3木 reading き" — mechanical detection is specified as **Stage C**
  (§C: frozen union R1k∪R2∪R3, exclusion at index build).
- **形容詞 stems** (8,730) and 助動詞 (22) / 接尾辞 (91) stems: the user
  direction says 動詞 only. The `StemRule (penalty, posId, conjFormId)`
  signature generalizes to a set/list of signatures if a future user
  direction covers them, but this unit applies exactly one `pos=動詞,
  conjForm=語幹` rule.
- Phase B (search-time/incremental linear features).
- §18 A/B/C/D harness (Unit 18).
- `IMPLPLAN-17` engine re-rank (executes after this unit).
- Real-model ranking/surface/score pins (§14); no stock comparison.
- `ConversionSession` (§15, Phase 6).
- Thread-safety changes; `convert` remains re-entrant because all new state is
  load-time and read-only.
- Any CMake change beyond adding `src/dictionary/bad_reading.cpp` to the nine
  targets that compile `reading_index.cpp` (§1, §C.1). No new target.
- Editing `/workspace/design.md`; the override is recorded here and in §9.
- CLI output shape: no new JSON fields; `--stem-penalty` only affects scoring.

---

## §9 Decisions beyond the pinned list, and corrections placeholder

Decisions (none change the pinned behavior):

- **D-a — lookup location.** `resolveStemRule` is a free production helper in
  `adapters.h/.cpp`, called by `ConversionEngine::load` and reused by the probe
  and adapter tests. `ProductionScorer` receives a resolved `StemRule`, as
  pinned; the engine stores three scalars so `engine.h` does not depend on
  `adapters.h`.
- **D-b — default `stem_penalty = 3.0f`.** Provisional value grounded by the
  live はし relay (§5: required `P > 0.974`) and the new probe's 0.5-grid
  recommendation; it leaves ≈2.0 margin below the noun band. The probe is
  authoritative; `requiredPenalty > 3.0` triggers STOP/escalate rather than a
  silent retune. This is a config default, not a model-value test pin.
- **D-c — case namespace.** Unit 16's engine cases are `E-Q1..E-Q2` to avoid
  colliding with `IMPLPLAN-17`'s already-written `E-C18..E-C25`.
  `IMPLPLAN-17` executes after this unit and must (i) re-derive its §6.2 RED
  predictions because `decode()` no longer adds the EOS term, and (ii) note
  that `E-C18+` numbering was pre-allocated while `E-Q*` now exists. This plan
  does not edit IMPLPLAN-17.
- **D-d — Stage-A case 7.** The removed EOS term used to decide the tie; the
  test now pins the `morphemes <` fallback. No decoder code is added for it.
- **D-e — finish decoys.** All nonzero `finishScore` entries stay in
  `FakeScorer`/`BatchFakeScorer`; Stage-A tests are negative tests for the
  removed term, not just arithmetic rewrites.
- **D-f — resolver failure is loud.** Absent `pos`/`conjform` fields, absent
  `動詞`/`語幹` storage strings, or unresolved ids fail `ConversionEngine::load`
  with `InvalidState`; `loaded_` stays false.
- **D-g — kana stems are penalized.** The pinned signature is
  `pos=動詞, conjForm=語幹`, so the 6,737 surface==reading verb stems are also
  penalized. No surface≠reading condition is added.
- **D-h — synthetic ids are exempt by construction.** The synthetic branch is
  tested first, so a missing/zero `StemRule` cannot alter unknown-word
  behavior; the default ctor keeps U-C10/U-C12 byte-identical.

Corrections / observations to append after each stage:

- Lead plan audit (pre-Stage-A): §4.6 probe broadened from the single input
  `はし` to a 6-input sweep (a default grounded on one input is insufficient);
  per-input `requiredPenalty_i` with no-noun inputs contributing 0. §8
  `２−３木` entry annotated with the user's Stage-C supersession (m1361).
  §6.1 literal table ACCEPTED: the per-case failed-assertion arithmetic sums
  to the predicted exit 18.
- Stage-A RED: target counts, exit code, any audit fix. Placeholder.
- Stage-A GREEN: target counts, exit code, any audit fix. Placeholder.
- Stage-B probe: `requiredPenalty`, recommended default, whether `3.0f` is
  confirmed. Placeholder.
- Stage-B RED: target counts, exit codes (per binary), any audit fix.
  Placeholder.
- Stage-B GREEN: target counts, exit code, any audit fix. Placeholder.

Stage-C additions (same rule: append the observed numbers after the stage; see
§C for the predicted values):

- Stage-C plan audit: predicate transcription fidelity (probe vs §C.4 helpers),
  metrics-serialization finding (already serialized at payloadVersion 1; adding
  `badReadingFiltered` forces payloadVersion 2), framing bump decision.
  Placeholder.
- Stage-C RED: target counts, exit codes (reading_index / cache /
  score_compat), any audit fix. Placeholder.
- Stage-C GREEN: target counts, exit codes, `badReadingFiltered == 8`,
  `distinctReadings == 1,151,410`, any audit fix. Placeholder.
- Stage-C regressions: confirm `reading_index_test` case 2 (`totalEntries ==
  1,778,692`), score_compat gate cases 2–13, and the other 11 targets stayed
  green. Placeholder.

---

## §C Stage C — mechanical bad-reading record exclusion

### §C.0 Goal and user-directive provenance

A record whose raw reading is a fragment/decoration-omission of the raw surface
must never enter the trie. Provenance: m1361 「we can just detect wrong reading
entries mechanically like 2-3木 reading き」 plus the 2026-12-10 directives:
exclude the decorated/auto-alphabet proper-noun class (`凛！`, `操−ｍｉｓａｏ`,
`Ｚ薬`, `輝−Ａｋｉｒａ−`, `桜（もも）ｍｉｎｔ’ｓ`), preserve jukujikun, write the
procedure down. Fact base: `INVESTIGATE-badreading.md`; predicate source:
`probes/probe_badreading2.cpp`. Stage C runs after Stage B.

Latin refinement (m1424 + m1459 verdicts, confirmed m1465): blanket
"all-Latin-surface" exclusion is replaced by **R-F4a ∪ R-F4b** — keep
hand-entered Latin with kana readings (ASEAN/NAFTA/ｋＨｚ), exclude
single-letter shorthands (S:しょうわ) and auto-harvested Latin surfaces
(ＥＬＬＥ:エル, ＡＫＩＲＡ/Ａｋｉｒａ:あきら). Fact base:
`INVESTIGATE-f4-refine.md`; predicate source: `probes/probe_f4refine.cpp`.
The operative separator is provenance (hand entry vs `自動獲得`), not
"the reading has a katakana record" (NAFTA kept with no ナフタ; ELLE excluded
despite エル existing — refine report §6).

### §C.1 Files touched

The Stage-C rows of §1; no new target and no other file.

### §C.2 Contracts (lead-pinned)

- Predicate = union **R1k∪R2∪R3∪F4a∪F4b** exactly as `probe_f4refine.cpp`
  (which contains the base helpers of `probe_badreading2.cpp` plus the Latin
  rules): R1k/R2/R3 on RAW `MorphemeDictionary::surface(i)` + `reading(i)`
  (no normalization); `F4a` = Latin-only surface with exactly 1 codepoint AND
  kana-like reading; `F4b` = Latin-only surface AND `Morpheme::autogenMarker`;
  public for unit tests.
- `ReadingIndex::build`: after the empty-reading skip, flagged records are not
  inserted and increment `uint64_t metrics.badReadingFiltered`. They stay in
  `MorphemeDictionary`, so `totalEntries == dic.size()`; they just never enter
  the trie. `distinctReadings` 1,151,411 → **1,068,848** (refine report §6;
  blanket F4 gave 1,068,690 — the 254 hand-curated Latin records stay). An
  empty+flagged record counts only as `emptyReading` (F4 empty-reading count
  is 0; base-8 readings are all nonempty). Full-union counts (post-RED
  correction, see §C.9): **84,735 flags**, distinctReadings
  1,151,411 → **1,068,847** — the F4-only numbers (84,727 / 1,068,848) are
  probe provenance only (the refine report's mask-3 sum omitted the base
  component; `ももミンツ` is the one sole-record reading among the base 8).
- Marker access (F4b only): `Morpheme` gains `bool autogenMarker` captured at
  `MorphemeDictionary::load` from the record's `features` StringKVList
  (field `features`, negative `idxInEntry` → data index, kv-list traversal,
  key constant `kAutogenMarkerKey = "自動獲得"` — probe_f4refine
  `readFeatures` mechanics verbatim). The R1k/R2/R3 kanji rules remain
  marker-independent (no feature access). `MorphemeDictionary` gains a marker
  accessor used by the filter; the filter's `build(dic, out)` signature is
  preserved.
- Cache: metrics **are** already serialized (`reading_index.cpp:300-306`,
  payloadVersion 1), but the new `u64` changes that block → payloadVersion 2.
  The identity gains `filterVersion = kBadReadingFilterVersion` (initial 1);
  the framed identity layout changes → framing `formatVersion` 2. Any v1 cache
  or filterVersion mismatch fails load and is rebuilt.
- Union frozen: no tuning, no `S_local`, no R4b/R5, no R-F4c (⊆ F4b on this
  model) or R-F4d (rejected: fails NAFTA/ELLE/akira verdicts).

### §C.3 API deltas (normative)

```cpp
// include/eternitype/bad_reading.h (new)
namespace eternitype {
class MorphemeDictionary;
constexpr uint32_t kBadReadingFilterVersion = 1;
class BadReadingFilter {
 public:
  static jumanpp::Status build(const MorphemeDictionary& dic, BadReadingFilter* out);
  // `autogenMarker` = MorphemeDictionary::autogenMarkerOf(id) — consumed ONLY
  // by F4b; R1k/R2/R3 are surface/reading-only.
  bool isBad(jumanpp::StringPiece surface, jumanpp::StringPiece reading,
             bool autogenMarker) const;
 private:
  std::set<std::pair<char32_t, std::string>> singleKanjiReading_;
};
}  // namespace eternitype

// include/eternitype/morphemes.h: Morpheme gains
bool autogenMarker = false;  // Stage C F4b: features kv-list has 自動獲得
// and MorphemeDictionary gains
bool autogenMarkerOf(MorphemeId id) const;
// reading_index.h: ReadingQualityMetrics gains
uint64_t badReadingFiltered = 0;  // Stage C: union R1k|R2|R3|F4a|F4b
// reading_index_cache.h: ReadingIndexIdentity gains
uint32_t filterVersion = 0;  // kBadReadingFilterVersion; Stage C
```

### §C.4 Edit sites

**`src/dictionary/morphemes.cpp`** — during `load()`, for each record, read the
`features` field (by NAME; negative `idxInEntry` → data index; kv-list
traversal; key comparison against `kAutogenMarkerKey = "自動獲得"`, a named
constant) and set `Morpheme::autogenMarker`. Mechanics verbatim from
`probe_f4refine.cpp` (`readFeatures`/`featuresOf`: `fillBuffer(entryPtrRaw)` →
kv-list → key match). Failure policy: a record whose features field cannot be
read simply leaves the flag false (the probe's `FeatureView{}` default) — the
filter is best-effort per record, never load-failing.

**`src/dictionary/bad_reading.cpp`** — transcribe the refined predicate
verbatim from `probe_f4refine.cpp` (base helpers `sp2s`, `cps`, `isKanji`,
`isKanaLike`, `isFigureOrSymbol`, `isAlpha`, `isLatinOnly`, `scriptRuns` into
an anonymous namespace; `chars::getCodeType` only, no id literals; explicit
Latin ranges `0x41-0x5A,0x61-0x7A,0xFF21-0xFF3A,0xFF41-0xFF5A`). Decision body:

```cpp
bool BadReadingFilter::isBad(StringPiece surface, StringPiece reading,
                             bool autogenMarker) const {
  // ... v = cps(surface); scp, rcp, kanji as below ...
  bool base = f1 || f2 || f3;                        // R1k | R2 | R3
  bool latin = isLatinOnly(v);
  bool f4a = latin && scp == 1 && isKanaLike(cps(read)[0]);
  bool f4b = latin && autogenMarker;
  return base || f4a || f4b;
}
```

`build` = the probe's pass 1 (single-kanji surface → `singleKanjiReading_[{v[0], sp2s(dic.reading(i))}]++`); null `out` → `InvalidParameter`.

**`src/dictionary/reading_index.cpp:103-110`** — include the header, build one
filter before the loop, apply after the empty skip:

```cpp
  BadReadingFilter badReadings;
  JPP_RETURN_IF_ERROR(BadReadingFilter::build(dic, &badReadings));
  ...
    if (norm.empty()) { ++metrics.emptyReading; continue; }
    if (badReadings.isBad(dic.surface(i), sp, dic.autogenMarkerOf(i))) {
      ++metrics.badReadingFiltered; continue;
    }
```

`serializeTo`/`deserializeFrom`: payloadVersion 2; append
`putU64`/`reader.u64` for `badReadingFiltered` after `distinctReadings`.

**`src/dictionary/reading_index_cache.cpp`** — `operator==` compares
`filterVersion`; `computeReadingIndexIdentity` sets
`identity.filterVersion = kBadReadingFilterVersion`; `save` writes framing `2`
then `putU32(&blob, identity.filterVersion)` after `normalizationVersion`;
`load` rejects `formatVersion != 2` and parses the same `u32`.

**Tests** — §C.6; `checkMetricsEqual` gains the field. **`CMakeLists.txt`** —
`bad_reading.cpp` in the nine §1 targets; nothing else.

### §C.5 Provenance

`probe_badreading2_run.log`: base union = exactly 8 flags / 1,778,692 records
— `257808 豆油:ご`, `1253998 凛！:りん`, `1286181 目翳:ひ`, `1296876 ２−３木:き`,
`1307278 桜（もも）ｍｉｎｔ’ｓ:ももミンツ`, `1367890 操−ｍｉｓａｏ:みさお`,
`1388246 Ｚ薬:やく`, `1395292 輝−Ａｋｉｒａ−:アキラ`; 0 legitimate false
positives; `山毛欅:ぶな`/`飯匙倩:はぶ`/`蝦虎魚:はぜ`/`胡頽子:ぐみ` unflagged;
must-survive classes 0 hits; all 11 gate inputs `node_flag=0`.

`probe_f4refine_run.log`: refined union = F4 component **84,727 flags**,
distinctReadings 1,068,848 (F4-only mask); full predicate (base ∪ F4,
disjoint) = **84,735 flags / 1,068,847** (C-GREEN derivation,
QualityC_GREEN notes). R-F4a = 27 single-letter kana-reading records
(`S:しょうわ`, `Ｒ:れいわ`, `H:へいせい` class); R-F4b keeps the user's
KEEP records (ASEAN:あせあん, NAFTA:なふた, ｋＨｚ:きろへるつ —
hand-entered, no marker) and excludes the autogen class (ＥＬＬＥ:エル;
akira verdict via near-misses ＡＫＩＲＡ id 1345162 / Ａｋｉｒａ id 1396000,
both 人名 autogen — the verbatim `ａｋｉｒａ:あきら` record does not exist
in this model); 37 gate nodes 0 hits; must-survive classes and jukujikun
0 hits; R-F4c ⊆ R-F4b; R-F4d rejected (fails NAFTA/ELLE/akira verdicts).

### §C.6 Test matrix and predicted honest RED

RED assumes BUILD-OK with the §7 skeleton (stub `isBad` → false; no filtering).

| Target | Existing cases changed | New cases → RED |
|---|---|---|
| `reading_index_test` 12→16 | none; case 2 `totalEntries==1778692` and case 10 stay green (records remain in the dictionary) | **R-B1** flagged pairs → true (the 8 base records + `ＥＬＬＥ:エル` + `Ｓ:しょうわ`-class + akira-class near-miss `ＡＫＩＲＡ:あきら` + autogen Latin `Ｐｉ:ぴ` — 12 pairs; m1424 names Ｐｉ verbatim as remove; lead-applied move, §C.9); **R-B2** → false for the 4 jukujikun, `木:き`, `東京大学:とうきょうだいがく`, `ASEAN:あせあん`, `NAFTA:なふた`, `ｋＨｚ:きろへるつ`, `Ｔｈｅ．．．:ザ` (10 pairs; Ｔｈｅ is NOT Latin-only — U+FF0E — so the predicate keeps it); **R-B3** `badReadingFiltered==84735`, `distinctReadings==1068847`, `totalEntries==1778692`; **R-B4** enumerated flagged ids absent from `exactSearch(normalize(reading))`. RED observed (after lead fixes): 3 failed cases / 22 assertions (R-B2 vacuous; see §C.9) |
| `cache_test` 12→15 | C4/C7/C9 (two pins)/C12 `numReadings`→1068847; C1 + `filterVersion==1`; `checkMetricsEqual` + field | **C13** filterVersion mismatch fails/rebuilds; **C14** round-trip `badReadingFiltered==84735`; **C15** patch framing filterVersion u32 must fail. RED: 8 failed cases / 9 assertions / exit 9 (C1,C4,C7,C9×2,C12,C13,C14,C15) |
| `score_compat_test` 13 | case 1 `numReadings`→1068847 | cases 2–13 green (`node_flag=0`). RED: 1 failed case / 1 assertion / exit 1 |

Other 11 targets: no count/identity pin; `eternitype_engine_test` case 4 (cache
round-trip) stays green (save/load share the identity). Predicted total:
**11/14 targets green**, 12 failed cases, 28 failed assertions.

### §C.7 Process

§7 “Stage C”: C-SKELETON (Lead) → C-RED (fresh) → Lead audit → C-GREEN
(fresh, writer ≠ implementer) → Lead REFACTOR. GREEN = affected targets + full
ctest green; no GREEN count is inferred from RED.

### §C.8 Out of scope

`S_local` as an alternative (rejected: exclusion is the decisive root fix);
predicate tuning beyond the frozen union (R1/R2b/R4a,b,c/R5, R-F4c/R-F4d);
changing the R1k/R2/R3 rules to use features (they stay marker-independent);
the bracket-decoration class (INVESTIGATE §6 Q3; absent here); the RF4a/RF4b
collateral classes documented in refine report §7.4–§7.5 (unit suffixes and
autogen Latin entries beyond the cited verdicts — user may revisit with
data); new metrics consumers, CLI/JSON output, new test executables, any
CMake edit beyond §C.1; retuning gates beyond the six live-count pins.

### §C.9 Correction placeholders

Lead correction (2026-12-10, pre-skeleton): the Stage-C draft froze the union
at R1k∪R2∪R3 with "features never read". Superseded by the m1424 Latin
directive + m1459 verdicts + m1465 confirmation (R-F4a ∪ R-F4b; marker access
via a `Morpheme::autogenMarker` loader extension). Counts updated per
`probe_f4refine_run.log`: 84,727 flags, distinctReadings 1,068,848.

Lead correction (2026-12-10, post-RED audit): (a) §C.6's "18 assertions" for
reading_index_test counted R-B1 as the base-8 only — the suite's 21 (R-B1 11
incl. the Latin classes + R-B3 2 + R-B4 8) is correct. (b) The pre-refinement
accepted-miss pair `Ｐｉ:ぴ` (id 1284563) is an autogen Latin-only record →
flagged by R-F4b; moved from R-B2 to R-B1 per m1424 (named verbatim as
remove) and the m1459 verdict logic. NO production consequence: it was
already inside the pinned union count. Correction to this correction
(C-GREEN STOP, 2026-12-10): `Ｔｈｅ．．．:ザ` is NOT flagged — its surface
contains U+FF0E (fullwidth full stop), so it is not Latin-only and the
predicate correctly keeps it; it stays in R-B2. The lead applied the
R-B1/R-B2 pair moves directly (tests/reading_index_test.cpp), per the
fix-on-own rule.

Lead correction (2026-12-10, second C-GREEN STOP): the §C pins
84,727 / 1,068,848 were the refine probe's F4-ONLY mask numbers; the full
predicate (base ∪ F4, disjoint — all 8 base records contain kanji or
decoration) is **84,735 flags / 1,068,847 distinct readings** (`ももミンツ`
is the one sole-record reading among the base 8, adding one trie-terminal
removal). Derivation verified live by the C-GREEN delegate
(QualityC_GREEN notes). The lead corrected the test pins directly
(reading_index_test R-B3; cache_test numReadings ×5 + C14; score_compat
case 1) and re-observed the same honest-RED shape. F4-only numbers remain
probe provenance only.

Recorded in §9 “Stage-C additions”: plan-audit finding (metrics already
serialized → payloadVersion 2), C-RED counts/exits, C-GREEN counts plus the two
live numbers, and the no-other-regression check. Placeholders.
