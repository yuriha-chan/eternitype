# REPORT-D — Linear model features (§5.4)

Root `/workspace/jumanpp-ime/third_party/jumanpp` (v2.0.0-rc4). `I=src/core/impl`, `A=src/core/analysis`, `S=src/core/spec`, `J=src/jumandic/shared`, `T=src/core`.

## 1. Where computed / feature→weight mapping
- Node primitives: `I/feature_impl_prim.h:29-236`; pattern hash `I/feature_impl_pattern.h:31-38`; batch apply `:59-72`; static `T/features_api.h:96` via generated `src/core/codegen/pattern_feature_codegen.cc:166`; called `A/score_processor.cc:131`.
- Dynamic patterns populated at build: `A/analyzer_impl.cc:161` → `A/innode_features.cc:22`; stored `A/lattice_types.h:60`.
- Ngram apply: `I/feature_impl_combine.h:48-80`; batch `:145-151`; partial `I/feature_impl_ngram_partial.h:29-181`; used `A/score_processor.cc:117-155`.
- Mapping: Hasher `=FastHashRot` (`I/feature_impl_hasher.h:19`); pattern value = hash(index,#args,seed,values) (`I/feature_impl_pattern.h:33`; seeds `I/feature_impl_types.h:21-24`). Ngram template index explicit (`S/spec_compiler.cc:228`); final index = hash(#args,ngramIndex,seed,t0/t1/t2 hashes)&(size-1) (`I/feature_impl_ngram_partial.h:30,72-73`; `I/feature_impl_combine.h:50`). Weight lookup `A/perceptron.h:24`; table power-of-two (`A/perceptron.cc:19-20`). => explicit ngram IDs + u64 pattern hashes masked into float table.

## 2. Classification (`J/jumandic_spec.cc`)
(a) Own node: fields surface/baseform/pos/subpos/conjtype/conjform/reading (`:32-43`), Copy (`I/feature_impl_prim.h:72`); matches isDevoiced/nominalize/lexicalized/auxWord (`:45-59`; `I/feature_impl_prim.h:91`; compile `S/spec_compiler.cc:541`); unigrams `:102-124,190-192`. notPrefix/nonstdSurf per-node placeholders (`:53-54,72-100`; `I/feature_impl_prim.h:108`).
(b) Relations: all bigrams `:133-180,193-195`, trigrams `:182-186` (e.g. pos-pos, pos/subpos→conjtype/conjform, baseform-baseform, surface-auxWord, lexicalized×3, reading); `NgramFeatureImpl<2/3>` (`I/feature_impl_combine.h:58-80`).
(c) Raw input/position: scp1/2/3 (`:60-62`; `I/feature_impl_prim.h:180-198`); sct0/1/1n (`:63-65`; `:212-234`); surfaceLength (`:49`), compiled to SurfaceCodepointSize because surface is trie key (`:32`; `S/spec_compiler.cc:562`), reads `NodeInfo::end()-start()` (`I/feature_impl_prim.h:165`). Only unigrams (`:109-111,119,126-131`).

## 3. Raw-input warning
Confirmed: scp*/sct*/surfaceLength read `PrimitiveFeatureContext::inputCodepoints()` (`I/feature_impl_types.h:84,176`), from `AnalysisInput::codepoints()` (`A/analysis_input.cc:22`), wired `A/analyzer_impl.cc:219,273`. They index node start/end±offset (Codepoint*) or node span (SurfaceCodepointLength). Kana raw input with original-text morphemes ⇒ all scp1/2/3, sct0/1/1n, surfaceLength wrong. Related: surface/baseform/reading are node attrs (kana surfaces corrupt (a) too, but no positions); notPrefix/nonstdSurf need UNK/normalization, not recomputable from surface.

## 4. API for self-constructed sequence?
No high-level API. Closest `NgramFeaturesComputer::calculateNgramFeatures` (`I/feature_computer.h:48`; `I/feature_computer.cc:13-31`) is lattice-bound (reads `patternFeatureData`, `:16-29`); training/debug use it (`T/training/partial_trainer.cc:276`; `I/feature_debug.cc:284`). `FeaturesDebugger::fill` also lattice-bound (`I/feature_debug.h:60`).

Lattice-free public pieces:
- `PatternFeatureApply::applyBatch` (`T/features_api.h:85`); `PrimitiveFeatureData` ctor (`I/feature_impl_types.h:190`).
- `NgramFeatureApply::applyBatch` (`T/features_api.h:108`); `NgramFeatureData` ctor (`I/feature_impl_types.h:237`); `NgramDynamicFeatureApply::apply` (`I/feature_impl_combine.h:161`); partial API (`T/features_api.h:122-145`).
- `FeatureScorer::compute` (`A/score_api.h:46`; `A/perceptron.cc:16`).

Minimal adaptation: resolve surface→EntryPtr+entry row (`src/core/dic/dic_entries.h:210,181`), build `NodeInfo{EntryPtr,start,end}` (`T/core_types.h:82`), fill `PrimitiveFeatureData`, `patternDynamic->applyBatch`, `ngram->applyBatch`, `HashedFeaturePerceptron::compute`. Caveat: notPrefix/nonstdSurf are in `ExtraNodesContext` (`A/extra_nodes.h:106`; `A/output.h:199`), not dic rows; carry them. (c) needs AnalysisInput codepoints matching spans.

## 5. Weight storage
`JumanppEnv::perceptron_` (HashedFeaturePerceptron) + `scorers_` (`src/core/env.h:33-35`); loaded and `scorers_.feature=&perceptron_` (`src/core/env.cc:18-19`). `state_` holds `PerceptronState::weights_` = `FloatBufferWeights` (`A/perceptron.h:77`; `A/perceptron.cc:47`); `WeightBuffer`=`FloatBufferWeights`=`ArraySlice<float>` (`A/score_api.h:29-42`). Model part Perceprton: `PerceptronInfo{modelSizeExponent}` + float array `1<<exp` (`A/perceptron.cc:102-121`; `I/perceptron_io.h:14`).

## 6. Authoritative list
`J/jumandic_spec.cc:31-206` (used by `src/jumandic/main/bootstrap.cc:25`): fields `:32-43`, primitives `:45-65`, unigrams `:102-131,190-192`, bigrams `:133-180,193-195`, trigrams `:182-186`, training `:197-205`. Docs `docs/spec.md:87-159,255-281`; compiles to `spec::FeaturesSpec` (`S/spec_types.h:168`; `S/spec_compiler.cc:161-241,466-524`); 73 ngrams asserted `J/jumandic_spec_test.cc:16`; static codegen `src/core/codegen/feature_codegen.cc`, tool `src/core/tool/jumanpp_tool.cc:73`.

## UNKNOWN
- `design.md` §5.4 not present in `/workspace/jumanpp-ime`; warning confirmed from code.
- No existing `(surface,fields)`→features helper; §4 inferred. Checked `src/core/api/` (empty), `A/analyzer.h:39-58`, `partial_trainer.cc`, `feature_debug.cc`.
