# REPORT-A — Model loading + build integration
Root `/workspace/jumanpp-ime/third_party/jumanpp`; paths relative.

## 1. Loader / wire format
Entry `JumanppEnv::loadModel` (`src/core/env.cc:11-35`): `FilesystemModel::open/load` (`src/core/impl/model_io.cc:105-163`), `BuiltDictionary::restoreDictionary` (`src/core/dic/dic_builder.cc:185-227`), `DictionaryHolder::load` (`src/core/dic/dictionary.cc:42-46`), then perceptron/RNN loaders (`src/core/analysis/perceptron.cc:64-124`; `src/core/analysis/rnn_scorer_gbeam.cc:426-470`).

Custom binary, **not protobuf/compressed**: magic `jp2Mdl!\0` (`model_io.cc:23`); first 4096 B = magic + varint header size + varint `ModelInfoRaw`; blobs at 4096-aligned offsets (`model_io.cc:52-70,86-93,114-137`). `ModelInfoRaw` = vector of `{kind,comment,blocks,start,end}` (`src/core/impl/model_format.h:15-60`, `model_format_ser.h:15-35`).

Parsed `model/jumandic.jppmdl` (407.2 MiB), 3 parts: **Dictionary** kind0, comment `20210915-2a1662a`, 121.8 MiB, 12 blobs (spec, DAT trie 33.5 MiB, entry data, 8 storages), 10 fields; **Perceptron** kind1, comment `K:20210809-0011280 L:20210116-10aab9fb F:20171214-9d125cb`, 16.78 MB (info + 2^22 floats, `perceptron.cc:85-121`); **RNN** kind2, empty comment, 282.57 MB, 7 blobs: config, 2 ID DATs, 96×96 matrix, embeddings 57.4 MiB, NCE 57.4, maxent 152.6 (`rnn_scorer_gbeam.cc:348-398,444-463`).

## 2. Memory: mmap, no decompression
`FilesystemModel::open` maps the **whole file** read-only (`model_io.cc:111-116`), `PROT_READ|MAP_PRIVATE` (`src/util/mmap_impl_unix.h:122-132`), tries `MAP_HUGETLB` ≥2 MB then falls back (`:154-174`). `load()` makes `StringPiece` views, no copy (`model_io.cc:149-158`).

Dictionary zero-copy: DAT wraps memory (`src/core/dic/darts_trie.cc:73-82`); readers wrap `StringPiece` (`src/core/dic/field_reader.h:16-23,156-161`); only spec/field metadata is heap-deserialized (`dic_builder.cc:185-227`).

Perceptron is the only large copy: normally wraps mmap, but `supportHugePages()` is true on Linux (`src/util/memory.cpp:155-161`), so `load` memcpys 16 MiB to a pool (`perceptron.cc:104-121,55-60`).

RNN zero-copy: wraps `data[3..6]` via `arr1d`/`arr2d` (`rnn_scorer_gbeam.cc:426-470,401-424`); resolver indexes wrap mmap (`src/core/analysis/rnn_id_resolver.cc:198-205`). `.jppmdl` uses `load` (`env.cc:24-30`), not `.nnet` `make()` (`src/rnn/mikolov_rnn.cc:186-209`).

After load: ~408 MiB virtual + ~16 MiB anonymous + small heap; immediate RSS ~16-20 MiB, payload demand-faulted. Full-analysis worst ≈408 MiB file-backed+16 MiB; fits 1.7 GB free.

## 3. Object graph
`JumanppEnv` (`src/core/env.h:23-35`) owns:
- `model::FilesystemModel modelFile_` (`model_io.h:31`) → `ModelFile` (`model_io.cc:25-30`).
- `model::ModelInfo modelInfo_` (`model_format.h:23`): vector<ModelPart> with mmap views; `dic::BuiltDictionary dicBldr_` (`src/core/dic/dic_builder.h:33-44`): data/storages + `spec::AnalysisSpec`.
- `dic::DictionaryHolder dicHolder_` (`dictionary.h:56-69`) = `dic::EntriesHolder` (`dic_entries.h:190-201`: `DoubleArray trie; IntStorageReader entries,entryPtrs`) + `FieldsHolder`.
- `analysis::HashedFeaturePerceptron perceptron_` (`perceptron.h:76-94`) → `PerceptronState{memory::Manager;PoolAlloc;FloatBufferWeights weights_}` (`perceptron.cc:43-62`).
- `analysis::RnnScorerGbeamFactory rnnHolder_` (`rnn_scorer_gbeam.h:25-38`) → `GbeamRnnFactoryState{RnnIdResolver; MikolovRnn; ConstSliceable<float> embeddings,nceEmbeddings; MikolovModelReader; CodedBuffer}` (`rnn_scorer_gbeam.cc:15-65`); resolver holds two `dic::DoubleArray` (`rnn_id_resolver.h:37-41`).
- `unique_ptr<core::CoreHolder> core_` (`src/core/core.h:21-44`): refs spec+dic; owns UnkMakers/FeatureHolder/LatticeConfig.
- `analysis::ScorerDef scorers_` (`score_api.h:66-72`): feature=`&perceptron_`, others=`{&rnnHolder_}`.

## 4. Model identity
`ModelInfo modelInfoCopy() const` (`env.h:62`) exposes kind/comment/data sizes; `fillVersion(VersionInfo*) const` (`env.h:70`, `env.cc:115-133`) sets binary=`JPP_VERSION_STRING` (`core_version.h.in:10`) and dictionary/model/rnn comments. `renderInfo()` prints offsets/sizes (`model_io.cc:264-306`).

**No checksum/hash** in `ModelInfo`/`ModelPartRaw` (`model_format.h:15-60`); no checksum/md5/crc/sha found in `src/core`. Only `ModelMagic` (`model_io.cc:23`) and `SpecMagic=0xfeed0000`/`SpecFormatVersion=3` (`src/core/spec/spec_types.h:24-25`). `BuiltDictionary` stores `i64 timestamp` (`dic_builder.h:42`, `dic_builder.cc:84`) but no accessor. Use file size+mtime + Dictionary/Perceptron comments + `JPP_VERSION_STRING`; comments are readable via `FilesystemModel::open/load` alone (`model_io.h:38-39`).

## 5. Build integration
Libs: `jpp_util`, `jpp_rnn`+`jumanpp_rnn_legacy`, `jpp_core`, `jpp_core_codegen`, `jpp_core_train`, `jpp_jumandic_spec`/`jpp_jumandic`, `pathie` (`src/util/CMakeLists.txt:33`; `src/rnn/CMakeLists.txt:5-6`; `src/core/CMakeLists.txt:65`; `src/core/codegen/CMakeLists.txt:31`; `src/core/training/CMakeLists.txt:41`; `src/jumandic/CMakeLists.txt:16,44`). Exes: `jumanpp_v2` family (`src/jumandic/CMakeLists.txt:60-63`), `jumanpp_tool` (`src/core/tool/CMakeLists.txt:14`).

Deps: REQUIRED only C++14+threads (`CMakeLists.txt:17-19,57`). Vendored: pathie, Eigen3, pegtl, Catch, darts-clone (`libs/CMakeLists.txt:38,7-36,2-3`; `src/core/dic/darts.h`). Optional: backward (`libs:42-72`), Protobuf (default ON, auto-off if missing/<3.1; `CMakeLists.txt:51,58-72`; no protoc here). `JPP_MAX_DIC_FIELDS=16` (`CMakeLists.txt:37-45`) ≥ model's 10.

C++14, extensions off (`CMakeLists.txt:17-19`); `-Wall -Wextra` only pathie (`pathie-cpp/CMakeLists.txt:63-65`). Min CMake 3.10 (`CMakeLists.txt:1`); pathie 3.1 (`pathie-cpp/CMakeLists.txt:29`), so CMake 4.5.1 needs `-DCMAKE_POLICY_VERSION_MINIMUM=3.5`.

`add_subdirectory` **not clean**:
- policy flag for pathie.
- `CMAKE_SOURCE_DIR` hard-coded (`CMakeLists.txt:7,35`) points at consumer root; libs rescued by `JPP_LIBS_DIR` PUBLIC (`src/util/CMakeLists.txt:37`), module path latent bug — patch to `CMAKE_CURRENT_SOURCE_DIR`.
- `add_subdirectory(test)` unconditional (`CMakeLists.txt:75`); `test/CMakeLists.txt:3-6` downloads `testlm`/`testlm.nnet` when absent. Both exist with matching MD5 here; clean tree needs network/guard.
- test exes always created regardless `JPP_ENABLE_TESTS` (`src/CMakeLists.txt:27-32`); use `EXCLUDE_FROM_ALL` + `-DJPP_ENABLE_TESTS=OFF`.
- codegen builds+runs an exe (`src/CMakeLists.txt:34-67`; `jumandic/CMakeLists.txt:19-26`) → `jpp_jumandic_cg.{h,cc}`; native build required.
- install rules (`model/CMakeLists.txt:3-8`, `jumandic/CMakeLists.txt:74`) pollute consumer prefix.
- `-DJPP_USE_PROTOBUF=OFF` avoids protoc.

## Modification scope
**Yes**, no source patch: `#include "core/env.h"`, link `jpp_core jpp_rnn jpp_util pathie`, call `jumanpp::core::JumanppEnv env; env.loadModel(path)`. Full analysis adds `initFeatures(jumandicStaticFeatures())` (`jumandic/shared/jumandic_env.h:80`) + `jpp_jumandic`/generated `jpp_jumandic_cg.h`; inspection does not.
