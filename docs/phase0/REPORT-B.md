# REPORT-B — Dictionary access (design §5.2)

Read-only source inspection of Juman++ v2.0.0-rc4; no runtime tests. Paths relative to `src/`.

## 1. Full-entry enumeration

No API walks the trie/all entries. `dic::DictionaryEntries` only has keyed access: `IndexTraversal traversal()`, `IndexedEntries entryTraversal(const DoubleArrayTraversal&)`, `impl::IntListTraversal entryAtPtr(EntryPtr)`, `bool fillBuffer(EntryPtr,DicEntryBuffer*)`, `const impl::IntStorageReader& entryData()` (core/dic/dic_entries.h:214-244). `IndexTraversal` = `step`/`entries` only (dic_entries.h:203-212); `DoubleArrayTraversal` = `step` only (core/dic/darts_trie.h:68-87; darts_trie.cc:104-117). `DoubleArray` exposes `contents()`, no key iterator (darts_trie.h:89-107).

Raw storage: `BuiltDictionary{trieContent, entryPointers, entryData, fieldData, stringStorages,...}` (core/dic/dic_builder.h:33-44); `fillEntriesHolder` loads `EntriesHolder{DoubleArray trie; i32 numFeatures; i32 numData; impl::IntStorageReader entries, entryPtrs;}` (core/dic/dictionary.cc:14-20; dic_entries.h:190-201). `entryPtrs` = delta-coded pointer lists per surface; `entries` = record payloads.

Workaround with existing API: iterate `impl::StringStorageTraversal` over `dic.fieldByName("surface")->strings`, and for each string `s` run `dic.entries().traversal().step(s)`; keep `Ok` keys and call `entries()` (dictionary.h:61-66; field_reader.h:215-239). Caveat: jumandic shares surface storage with reading/baseform (`stringStorage(surface)`, src/jumandic/shared/jumandic_spec.cc:37-38), so traversal yields surface∪baseform∪reading; `Ok` filters non-surfaces; ptr 0 is empty. Record-only enumeration needs a new API on `EntriesHolder`/`DictionaryEntries` (dic_entries.h:190,214) or manual `entryData` parsing (`DicEntryData::write`, core/dic/entry_builder.cc:157-185).

## 2. Fields per entry

Id: `EntryPtr` (core/core_types.h:21-69): `rawValue()`, `dicPtr()=value>>1`, alias bit `value&1`, `isDic()/isSpecial()`. No dense official id; it is an entryData offset shared by alias rows. Unique id = `(rawValue(), alias-data-index)`. Read: `IndexedEntries::readOnePtr()`, `currentPtr()`, `fillEntryData(DicEntryBuffer*)` (dic_entries.h:171-187); `DicEntryBuffer::features()/data()/nextData()/remaining()` (dic_entries.h:60-100).

`DictionaryField{index,idxInEntry,name,columnType,postions,strings,emptyValue,stringStorageIdx,alignPower,isSurfaceField}` (dictionary.h:19-30); `FieldsHolder::byName/at` (dictionary.h:36-52). `idxInEntry`=`FieldDescriptor.dicIndex`: positive -> `features()[idx]`, negative -> `data()[~idx]` (core/spec/spec_types.h:38-43; `NodeWalker::valueOf`, core/analysis/output.h:44-54). String values are pointers; `DictionaryField.strings.readAt(ptr,&sp)` (field_reader.h:26-31).

Jumandic fields: surface(:32), pos(:33), subpos(:34), conjform(:35), conjtype(:36), baseform(:37), reading(:38), canonic(:39), features(:43) (jumandic_spec.cc). `baseform` = visible 見出し/代表表記 (juman_format.cc:112-114); `canonic` = data field printed as 代表表記: (juman_format.cc:121-133). Current feature indexes surface=0,pos=1,subpos=2,conjform=3,conjtype=4,baseform=5,reading=6. Use `idxInEntry`; canonic/features are data (negative). No unknown/defect flag; runtime unknowns are special EntryPtrs backed by `ExtraNode` (extra_nodes.h:19-47).

## 3. Same surface, multiple entries

Trie key is surface only (`indexColumn`, spec_compiler.cc:72-74; jumandic `trieIndex`, jumandic_spec.cc:32). Its value offsets `entryPtrs`; `IndexTraversal::step(s)`+`entries()`+`while(readOnePtr())` yields each `EntryPtr` (dic_entries.h:207-212,171-187; usage dictionary_node_creator.cc:22-30, charlattice.cc:401-410). Prefix lookup needs repeated `step` on one traversal (node_pos_ persists, key_pos_ resets; darts_trie.cc:104-117); exact surface = one `step`.

## 4. Aggregation and distinct readings (critical)

Trie nodes aggregate same-surface entries. Build dedup groups rows by surface and a dedup key: `DicEntryBag::add` keys by surface and `gather(features)`; equal keys become several `DicEntryData` rows under ONE alias-bit record (core/dic/entry_builder.h:89-95,49-62; entry_builder.cc:96-144,157-185). Dedup key = `spec.dictionary.aliasingSet`, for jumandic built from training fields with weight != 0: surface, reading, baseform, pos, subpos, conjtype, conjform (jumandic_spec.cc:197-205; spec_compiler.cc:686-716), mapped to dicIndex by `initGroupingFields` (dic_build_detail.cc:181-192), used as `dedupIdxes_` (entry_builder.h:89-95).

Reading IS in the dedup key: same surface + different reading -> different record/`EntryPtr`. Read `buf.features()[readingField->idxInEntry]`, then `readingField->strings.readAt(ptr,&sp)`. Alias records share identical features/reading; their rows differ only in ImportAsData columns. Iterate with `nextData()`, calling `next()` before reading (dic_entries.h:73-85; output.cc:105-109).

Reading storage: not the trie key, not inside a feature string. jumandic declares a separate String column sharing surface storage: `bldr.field(10,"reading").strings().stringStorage(surface)` (jumandic_spec.cc:38). It is `ImportAsFeature` (used in unigrams, :190; rule spec_compiler.cc:244-251), stored as a 32-bit string-storage pointer varint in entryData (`ImportFieldDicFeatureImpl::apply`, core/dic/dic_feature_impl.h:72-76; write entry_builder.cc:157-163), read via `DictionaryField.strings`. A reading index can thus be built from loaded records; no reading text exists in the trie.

## 5. Special/unusual items to exclude

BOS/EOS/Invalid are compile-time `EntryPtr` constants (core_types.h:46-59), never records; `isSpecial()`=negative (core_types.h:28-30). Runtime Unknown/Alias/Special nodes are `ExtraNode` (extra_nodes.h:19-47), not dictionary data. Unk: `AnalysisSpec::unkCreators` (`UnkProcessorDescriptor{patternRow,patternPtr,...}`, spec_types.h:98-109). Their CSV pattern rows are `ignoredRows` (entry_builder.h:65-68), written to entryData and recorded as patternPtr, but never added to the trie (entry_builder.cc:98-105; dic_build_detail.cc:58-63). Surface+trie enumeration excludes them; a raw entryData scan must exclude every `unkCreators[i].patternPtr`. "黙単語": UNKNOWN — not found in src/**, model strings, or phase-0 docs.

## 6. RNN vocabulary readings

No surface→reading map. RNN keys come from the model file (`rnnReader.words()`, core/analysis/rnn_scorer_gbeam.cc:316-323). On load, `rnnFields` resolve to entry feature indexes and each field's storage becomes a string→pointer map (rnn_id_resolver.cc:34-59); vocab words are split by `fieldSeparator`, encoded as field IDs or literal strings (rnn_id_resolver.cc:61-115). At analysis `reprOf` builds the key from entry feature values, not reading (rnn_id_resolver.cc:157-171). Shipped jumandic model: rnnFields={baseform,pos}, separator '_' (model/jumandic.jppmdl: "</s>","<unk>","baseform","pos","_"); vocab keys are baseform_POS, not readings. No existing reading map; reuse `StringStorageTraversal` (jumandic_id_resolver.cc:11-20) plus §4.
