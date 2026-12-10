# REPORT-C — RNN LM internals

Root: `/workspace/jumanpp-ime/third_party/jumanpp`; paths are relative to it.

## 1. Vocab key

Not surface/reading text: key is a **binary `StringPiece`** built in `util::CodedBuffer`, stored as the key of a `dic::DoubleArray` trie.

- `RnnReprBuilder::addInt(i32)` → `writeVarint((u32)value)` (`src/core/analysis/rnn_id_resolver.h:27`).
- `addString(StringPiece)` → raw bytes with **no length prefix**, then `writeVarint(1)` as delimiter/tag (`h:28-31`).
- A dictionary field's integer is its **position in that field's string storage**, `fld2pos[key]=sst.position()`, not the text (`src/core/analysis/rnn_id_resolver.cc:50-56,71-81`).

`RnnIdResolver::reprOf` (`h:44-46`; body `.cc:157-171`):

```cpp
for (auto fld : fields_) {
  auto feature = features.at(fld);
  if (feature >= 0) bldr->addInt(feature);
  else bldr->addString(xtra->node(eptr)->header.unk.surface);
}
```

`fields_` is `RnnInferenceConfig::rnnFields` resolved to entry-column indices (`rnn_scorer.h:27`; `.cc:34-59,145`). Key = ordered concatenation, no separator. Unknown nodes have all-negative features, so the **surface repeats once per field**.

Vocab lines are split by `fieldSeparator` (`rnn_scorer.h:28`) into `|rnnFields|` pieces; found pieces become `addInt(storage position)`, missing ones `addString(piece)` (`rnn_id_resolver.cc:61-83`). All-found lines go to `knownBuilder`, others to `unkBuilder` (`:103-114`).

## 2. Morph → vocab ID

`RnnIdResolver::resolveId` (`.cc:278-309`): build `reprOf`; dictionary entry → traverse `knownIndex_`, use `value()` on `Ok` else `unkId_` (`:290-296`); non-dictionary → `unkIndex_`, same fallback (`:297-303`); `length=numCodepoints()` (`:305`). Public: `resolveIdsAtGbeam(RnnIdContainer*,Lattice*,const ExtraNodesContext*)` (`h:49-50`; `.cc:173-196`).

No hash fallback. `unkId_` is the vocab index of `cfg.unkSymbol` `<unk>` (`.cc:98-101,151`), restorable by `setState` (`:198-205`). If absent, `unkId_=-1`; embeddings map `-1`→row 0 (`rnn_scorer_gbeam.cc:122-133,206-217`), but scoring still applies the UNK penalty.

## 3. BOS/EOS

Special: **id 0 must be `</s>`/EOS** (`.cc:148-150`). BOS reuses id 0; no separate BOS id.
- BOS state = `sigmoid(Wᵀ·0 + emb[0])` via `computeBosState(0)` (`rnn_scorer_gbeam.cc:37-46,332,464`).
- BOS node id 0 at boundary 1 (`.cc rnn_id_resolver:332-351`); `contexts.at(1)=bosState` (`rnn_scorer_gbeam.cc:95`).
- EOS node id 0 (`.cc:328-329,182-193`); the last/EOS boundary is scored (`rnn_scorer_gbeam.cc:278-283`), `p(</s>|history)`.

## 4. Hidden state

State is a **`float` row of `layerSize`**, a POD array (`src/rnn/mikolov_rnn.h:31`). `GbeamRnnState` keeps `util::Sliceable<float> contexts` per boundary + `bosState` (`rnn_scorer_gbeam.cc:77-95`), allocated. Transition = `sigmoid(Wᵀ·h_prev+emb[id])` (`:142-156`; `mikolov_rnn_impl.h:202-214`).

Copy is a **deep row copy** via `util::copy_buffer(present,ctxRow)` (`rnn_scorer_gbeam.cc:110-119,190-204`). `Sliceable` is a view, but the float payload is trivially copyable; row copy/`memcpy` is safe. `RnnNode` stores ids/history links only (`rnn_id_resolver.h:103-111`).

## 5. Step scoring; units; sign

API (`mikolov_rnn.h:108-110`):

```cpp
void MikolovRnn::apply(StepData*);
void MikolovRnn::applyParallel(ParallelStepData*) const;
void MikolovRnn::computeNewParCtx(ParallelContextData*) const;
```

Inference uses `applyParallel` + `computeNewParCtx` (`rnn_scorer_gbeam.cc:153-154,258-262`). `applyParallel` is **non-destructive**: `ParallelStepData` has `ConstSliceable<float> context`/`nceEmbeds` and only writes `scores` (`mikolov_rnn.h:59-70`). State update is a separate const call writing `newContext`. `StepData::apply` is different: it computes `beamContext=sigmoid(Wᵀ·context+leftEmbedding)` then scores `rightEmbeddings` against the **new** context (`mikolov_rnn_impl.h:139-161,188-193`); inference does not use it.

Arithmetic (`mikolov_rnn_impl.h:216-243`):

```cpp
scores = Σ_d nceEmbed[word][d] * context[d];
scores += maxentHashScores(contextIds, word);
scores -= rnn.rnnNceConstant;  // C
```

MaxEnt sums up to 4 hash weights (`:31-96,121-130`) over the last `maxentOrder-1` ids (`:98-119`). `C=header.nceLnz` initially (`mikolov_rnn.cc:83-98`); `setConfig` replaces it by `nceBias` only if explicitly defined (`rnn_scorer_gbeam.cc:340-346`).

**Meaning:** legacy computes `exp(rnn_score+direct_score-nce_lnz)` then `log10` for log-prob (`src/rnn/legacy/rnnlmlib_static.cpp:688-703,743-747`). Thus the raw value is **ln of the NCE-estimated probability of the word given RNN/maxent history**; higher is better; no negation.

Total: RNN is component 1, perceptron component 0 (`analyzer_impl.cc:286-293`; `rnn_scorer_gbeam.cc:226-245`). `total=Σ_i scores[i]*scoreWeights[i]` = `perceptronWeight*linear + rnnWeight*rnnScore`, added to predecessor cumulative score (`score_processor.cc:521-548,551-575`). Defaults 1.0 (`rnn_scorer.h:23-24`; `env.cc:92-95`). No length normalization/sign flip here.

**UNK exception:** if id equals `resolver.unkId()`, the RNN value is discarded and replaced by `unkConstantTerm + unkLengthPenalty*length` (`rnn_scorer_gbeam.cc:236-242`), defaults `-6.0 + (-1.5)*numCodepoints` (`rnn_scorer.h:21-22`).

**Embedded-model caveat:** `make()` uses `header.nceLnz` or `nceBias`. Production `load()` does `if (config().rnnWeight.defined()) setNceConstant(config().rnnWeight)` (`rnn_scorer_gbeam.cc:463-467`), using *rnnWeight* as `C`. Likely bug; use `C=rnnWeight` when defined else `header.nceLnz`.

## 6. Batch/multi-candidate

**No dense full-vocab layer**; NCE scores only explicitly supplied words.
- `applyParallel` batches arbitrary `(state,word)` rows: `context`, `nceEmbeds`, one score each (`mikolov_rnn_impl.h:216-223`). Repeat a state row to score many next morphemes.
- `StepData::apply`: `beam` old contexts × one left embedding per beam → new contexts, then scores all `rightEmbeddings` (`mikolov_rnn.h:38-51`; `mikolov_rnn_impl.h:139-173`).
- Beam uses `applyParallel` per score edge (`rnn_scorer_gbeam.cc:249-267`). Identical RNN-history+token coordinates collapse into one `RnnNode` (`rnn_id_resolver.cc:207-245`), but scores are published per lattice connection (`:268-276`), so duplicate `(state,word)` pairs may be evaluated more than once.

## 7. Minimal standalone set; coupling

1. `MikolovModelReader::open(prefix)` + `parse()` (`mikolov_rnn.cc:131-215`): vocab `prefix` (`:163-173`) and `prefix+".nnet"` (`:131-142`); header/words/matrices/embeddings (`mikolov_rnn.h:77-91`). Then `MikolovRnn::init` (`mikolov_rnn.cc:83-98`).
2. Mapping: `RnnIdResolver::build(dic,cfg,words)` (`rnn_id_resolver.cc:138-155`) needs `DictionaryHolder`, or `setState(fields,knownBlob,unkBlob,unkId)` (`:198-205`). Our morphemes must build the same binary key via `RnnReprBuilder`/field storage ids and traverse `DoubleArray`.
3. State: allocate `1×layerSize`; BOS as `rnn_scorer_gbeam.cc:37-46`; per token `applyParallel(context=oldState,nceEmbeds=nceEmb[row(id)])`, then `computeNewParCtx(context=oldState,leftEmbeds=emb[row(id)])` (`:142-156,249-267`). Finish by scoring id 0.

Coupling needing adapter/patch:
- `RnnScorerGbeam::scoreLattice(Lattice*,ExtraNodesContext*,u32)` (`rnn_scorer_gbeam.h:44`; `.cc:290-293`); `ScoreComputer` is lattice-only (`score_api.h:54-59`).
- `resolveIdsAtGbeam` needs `Lattice*`, `ExtraNodesContext*`, `ConnectionPtr`, `LatticeNodePtr`, global beam (`rnn_id_resolver.h:49-50`; `.cc:173-196`; `h:136-149`).
- `reprOf` needs `EntryPtr`/feature row and, for negative features, `ExtraNodesContext` unknown surface (`rnn_id_resolver.cc:157-171`).
- `GbeamRnnState` is lattice-bound (`lat`,`xtra`, boundary/beam sizes, connection score writes) (`rnn_scorer_gbeam.cc:67-96,226-285`).
- `make` needs `DictionaryHolder` (`:312-323`); `load` does not, but still needs serialized double-array blobs and field-id mapping.

`MikolovRnn` itself has no lattice coupling; keep the key/trie logic and replace only lattice-facing container/scoring edges.
