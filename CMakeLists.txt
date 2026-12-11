cmake_minimum_required(VERSION 3.16)
project(eternitype CXX)

enable_language(C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Juman++ v2.0.0-rc4 as a subdirectory (requires the integration patch in
# docs/patches/jumanpp-2.0.0-rc4-add-subdirectory.patch, already applied to
# third_party/jumanpp). Tests and codegen stay out of our default build.
# pathie-cpp (vendored in jpp/libs) declares cmake_minimum_required < 3.5,
# which cmake 4.x refuses without this policy override.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)
set(JPP_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(JPP_USE_PROTOBUF OFF CACHE BOOL "" FORCE)

# Performance: relaxed FP semantics for all targets, including the vendored
# jumanpp subdirectory (the Eigen RNN transition kernels are the hot path).
add_compile_options(-ffast-math)
add_subdirectory(third_party/jumanpp ${CMAKE_BINARY_DIR}/jpp)

add_library(utf8proc_static STATIC
  third_party/utf8proc/utf8proc.c
)

target_include_directories(utf8proc_static PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/utf8proc
)

enable_testing()

add_executable(eternitype_normalize_test
  tests/test_main.cpp
  tests/normalize_test.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitype_normalize_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitype_normalize_test PRIVATE utf8proc_static)

add_test(NAME eternitype_normalize_test COMMAND eternitype_normalize_test)

# Unit 2: dictionary enumeration (§6.1). Links the real jumanpp core.
add_executable(eternitype_morphemes_test
  tests/test_main.cpp
  tests/morphemes_test.cpp
  src/dictionary/morphemes.cpp
)

target_include_directories(eternitype_morphemes_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitype_morphemes_test PRIVATE jpp_core jpp_jumandic)

target_compile_definitions(eternitype_morphemes_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitype_morphemes_test COMMAND eternitype_morphemes_test)

# Unit 3: reading index trie (§6.2, §6.3). Reuses morphemes + normalize.
add_executable(eternitype_reading_index_test
  tests/test_main.cpp
  tests/reading_index_test.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/bad_reading.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitype_reading_index_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitype_reading_index_test PRIVATE
  jpp_core jpp_jumandic utf8proc_static
)

target_compile_definitions(eternitype_reading_index_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitype_reading_index_test COMMAND eternitype_reading_index_test)

# Unit 4: reading index cache — serialization + identity (§6.2 last ¶).
add_executable(eternitype_cache_test
  tests/test_main.cpp
  tests/reading_index_cache_test.cpp
  src/dictionary/reading_index_cache.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/bad_reading.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitype_cache_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitype_cache_test PRIVATE
  jpp_core jpp_jumandic utf8proc_static
)

target_compile_definitions(eternitype_cache_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitype_cache_test COMMAND eternitype_cache_test)

# Unit 5 (Phase 2): RNN adapter — load + vocab map (design §9 data
# foundation, §6.1 rnn_id). utf8proc not needed (no normalization here).
add_executable(eternitype_rnn_test
  tests/test_main.cpp
  tests/rnn_scorer_test.cpp
  src/scorer/rnn_scorer.cpp
  src/dictionary/morphemes.cpp
)

target_include_directories(eternitype_rnn_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitype_rnn_test PRIVATE jpp_core jpp_jumandic jpp_rnn)

target_compile_definitions(eternitype_rnn_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitype_rnn_test COMMAND eternitype_rnn_test)

# Unit 6 (Phase 2): RnnScorer step / finish / resolveUnknownId (§9 mechanics,
# §11 runtime unknowns). Same sources as Unit 5's target; NO utf8proc.
add_executable(eternitype_rnn_step_test
  tests/test_main.cpp
  tests/rnn_step_test.cpp
  src/scorer/rnn_scorer.cpp
  src/dictionary/morphemes.cpp
)

target_include_directories(eternitype_rnn_step_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitype_rnn_step_test PRIVATE jpp_core jpp_jumandic jpp_rnn)

target_compile_definitions(eternitype_rnn_step_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitype_rnn_step_test COMMAND eternitype_rnn_step_test)

# Unit 7 (Phase 2): §17.2 score-compat gate — our public adapter chain vs the
# stock analyzer's top-1 (JumanppExec). Uses every Phase-1/2 component.
add_executable(eternitype_score_compat_test
  tests/test_main.cpp
  tests/score_compat_test.cpp
  src/scorer/rnn_scorer.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/bad_reading.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitype_score_compat_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitype_score_compat_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

target_compile_definitions(eternitype_score_compat_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitype_score_compat_test COMMAND eternitype_score_compat_test)

# Unit 8 (Phase 3): §8 ExactReadingConstraint — pure dictionary transitions
# over the Unit-3 reading index (no RNN dependency).
add_executable(eternitype_constraint_test
  tests/test_main.cpp
  tests/constraint_test.cpp
  src/constraint/constraint.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/bad_reading.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitype_constraint_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitype_constraint_test PRIVATE
  jpp_core jpp_jumandic utf8proc_static
)

target_compile_definitions(eternitype_constraint_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitype_constraint_test COMMAND eternitype_constraint_test)

# Unit 9 (Phase 3): §10.2 beam decoder over input positions — ALL-FAKE
# target (§17.3 artificial dictionary + artificial LM; no model, no jpp
# symbols referenced; Constraint virtuals are inline/pure so no
# constraint.cpp is needed).
add_executable(eternitype_decoder_test
  tests/test_main.cpp
  tests/decoder_test.cpp
  src/decoder/beam_decoder.cpp
  src/dictionary/form_legality.cpp
  src/dictionary/form_table_data.cpp
)

target_include_directories(eternitype_decoder_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/src
)

add_test(NAME eternitype_decoder_test COMMAND eternitype_decoder_test)

# Unit 10 (Phase 3): production adapters (RnnScorer+MorphemeDictionary ->
# DecoderScorer/SurfaceLookup) + live-model structural smoke. Full live
# chain minus JumanppExec (no stock comparison; values §17.2-gated).
add_executable(eternitype_adapters_test
  tests/test_main.cpp
  tests/adapters_test.cpp
  src/decoder/adapters.cpp
  src/decoder/beam_decoder.cpp
  src/dictionary/form_legality.cpp
  src/dictionary/form_table_data.cpp
  src/constraint/constraint.cpp
  src/scorer/rnn_scorer.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/bad_reading.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitype_adapters_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitype_adapters_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

target_compile_definitions(eternitype_adapters_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

target_sources(eternitype_adapters_test PRIVATE src/constraint/unknown.cpp)

add_test(NAME eternitype_adapters_test COMMAND eternitype_adapters_test)

# Unit 11 (Phase 3): §11 unknown-word fallback — composite constraint +
# generator + adapter unknown path + decoder local-slot wiring. Live model;
# values are §17.2-gated, structure only (IMPLPLAN-11 §6).
add_executable(eternitype_unknown_test
  tests/test_main.cpp
  tests/unknown_test.cpp
  src/constraint/unknown.cpp
  src/constraint/constraint.cpp
  src/decoder/adapters.cpp
  src/decoder/beam_decoder.cpp
  src/dictionary/form_legality.cpp
  src/dictionary/form_table_data.cpp
  src/scorer/rnn_scorer.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/bad_reading.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitype_unknown_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitype_unknown_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

target_compile_definitions(eternitype_unknown_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitype_unknown_test COMMAND eternitype_unknown_test)

# Unit 13 (Phase 4): ConversionEngine public API (§13) + §17.4 conversion
# tests. Full stack; values are §17.2-gated, structure + auto-check only.
add_executable(eternitype_engine_test
  tests/test_main.cpp
  tests/engine_test.cpp
  src/engine/engine.cc
  src/decoder/adapters.cpp
  src/decoder/beam_decoder.cpp
  src/dictionary/form_legality.cpp
  src/dictionary/form_table_data.cpp
  src/constraint/constraint.cpp
  src/constraint/unknown.cpp
  src/scorer/rnn_scorer.cpp
  src/scorer/linear_scorer.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/bad_reading.cpp
  src/dictionary/reading_index_cache.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitype_engine_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/src
)

target_link_libraries(eternitype_engine_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

target_compile_definitions(eternitype_engine_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitype_engine_test COMMAND eternitype_engine_test)

# Unit 14 (Phase 4): CLI eternitype (design §14) + cli tests. Thin main
# over the FINAL engine API; eternitype_cli_test drives parseCliArgs/runCli with
# a fixture engine (structure only — no ranking pins per §14).
add_executable(eternitype
  src/cli/main.cpp
  src/cli/cli.cpp
  src/engine/engine.cc
  src/decoder/adapters.cpp
  src/decoder/beam_decoder.cpp
  src/dictionary/form_legality.cpp
  src/dictionary/form_table_data.cpp
  src/constraint/constraint.cpp
  src/constraint/unknown.cpp
  src/scorer/rnn_scorer.cpp
  src/scorer/linear_scorer.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/bad_reading.cpp
  src/dictionary/reading_index_cache.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitype PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/src
)

target_link_libraries(eternitype PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

add_executable(eternitype_cli_test
  tests/test_main.cpp
  tests/cli_test.cpp
  src/cli/cli.cpp
  src/engine/engine.cc
  src/decoder/adapters.cpp
  src/decoder/beam_decoder.cpp
  src/dictionary/form_legality.cpp
  src/dictionary/form_table_data.cpp
  src/constraint/constraint.cpp
  src/constraint/unknown.cpp
  src/scorer/rnn_scorer.cpp
  src/scorer/linear_scorer.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/bad_reading.cpp
  src/dictionary/reading_index_cache.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitype_cli_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/src
)

target_link_libraries(eternitype_cli_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

target_compile_definitions(eternitype_cli_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitype_cli_test COMMAND eternitype_cli_test)

# Unit 21 (Phase 6): closed-set form-legality table (IMPLPLAN-21 §4.8) —
# pure lookup, no jpp libraries and no model define.
add_executable(eternitype_form_legality_test
  tests/test_main.cpp
  tests/form_legality_test.cpp
  src/dictionary/form_legality.cpp
  src/dictionary/form_table_data.cpp
)

target_include_directories(eternitype_form_legality_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

add_test(NAME eternitype_form_legality_test
         COMMAND eternitype_form_legality_test)

# Unit 15 (Phase 5): LinearScorer adapter (§12 Phase A) — manual
# perceptron re-scoring of FIXED morpheme sequences + §17.2-style live
# gate vs the stock analyzer's per-connection linear scores. No
# normalize/index/decoder dependencies (entryPtrRaw node matching).
add_executable(eternitype_linear_test
  tests/test_main.cpp
  tests/linear_scorer_test.cpp
  src/scorer/linear_scorer.cpp
  src/dictionary/morphemes.cpp
)

target_include_directories(eternitype_linear_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/src
)

target_link_libraries(eternitype_linear_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn
)

target_compile_definitions(eternitype_linear_test PRIVATE
  ETERNITYPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitype_linear_test COMMAND eternitype_linear_test)
