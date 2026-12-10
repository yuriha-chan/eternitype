cmake_minimum_required(VERSION 3.16)
project(eternitpe CXX)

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
add_subdirectory(third_party/jumanpp ${CMAKE_BINARY_DIR}/jpp)

add_library(utf8proc_static STATIC
  third_party/utf8proc/utf8proc.c
)

target_include_directories(utf8proc_static PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/utf8proc
)

enable_testing()

add_executable(eternitpe_normalize_test
  tests/test_main.cpp
  tests/normalize_test.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitpe_normalize_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_normalize_test PRIVATE utf8proc_static)

add_test(NAME eternitpe_normalize_test COMMAND eternitpe_normalize_test)

# Unit 2: dictionary enumeration (§6.1). Links the real jumanpp core.
add_executable(eternitpe_morphemes_test
  tests/test_main.cpp
  tests/morphemes_test.cpp
  src/dictionary/morphemes.cpp
)

target_include_directories(eternitpe_morphemes_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_morphemes_test PRIVATE jpp_core jpp_jumandic)

target_compile_definitions(eternitpe_morphemes_test PRIVATE
  ETERNITPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitpe_morphemes_test COMMAND eternitpe_morphemes_test)

# Unit 3: reading index trie (§6.2, §6.3). Reuses morphemes + normalize.
add_executable(eternitpe_reading_index_test
  tests/test_main.cpp
  tests/reading_index_test.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitpe_reading_index_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_reading_index_test PRIVATE
  jpp_core jpp_jumandic utf8proc_static
)

target_compile_definitions(eternitpe_reading_index_test PRIVATE
  ETERNITPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitpe_reading_index_test COMMAND eternitpe_reading_index_test)

# Unit 4: reading index cache — serialization + identity (§6.2 last ¶).
add_executable(eternitpe_cache_test
  tests/test_main.cpp
  tests/reading_index_cache_test.cpp
  src/dictionary/reading_index_cache.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitpe_cache_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_cache_test PRIVATE
  jpp_core jpp_jumandic utf8proc_static
)

target_compile_definitions(eternitpe_cache_test PRIVATE
  ETERNITPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitpe_cache_test COMMAND eternitpe_cache_test)

# Unit 5 (Phase 2): RNN adapter — load + vocab map (design §9 data
# foundation, §6.1 rnn_id). utf8proc not needed (no normalization here).
add_executable(eternitpe_rnn_test
  tests/test_main.cpp
  tests/rnn_scorer_test.cpp
  src/scorer/rnn_scorer.cpp
  src/dictionary/morphemes.cpp
)

target_include_directories(eternitpe_rnn_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_rnn_test PRIVATE jpp_core jpp_jumandic jpp_rnn)

target_compile_definitions(eternitpe_rnn_test PRIVATE
  ETERNITPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitpe_rnn_test COMMAND eternitpe_rnn_test)

# Unit 6 (Phase 2): RnnScorer step / finish / resolveUnknownId (§9 mechanics,
# §11 runtime unknowns). Same sources as Unit 5's target; NO utf8proc.
add_executable(eternitpe_rnn_step_test
  tests/test_main.cpp
  tests/rnn_step_test.cpp
  src/scorer/rnn_scorer.cpp
  src/dictionary/morphemes.cpp
)

target_include_directories(eternitpe_rnn_step_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_rnn_step_test PRIVATE jpp_core jpp_jumandic jpp_rnn)

target_compile_definitions(eternitpe_rnn_step_test PRIVATE
  ETERNITPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitpe_rnn_step_test COMMAND eternitpe_rnn_step_test)

# Unit 7 (Phase 2): §17.2 score-compat gate — our public adapter chain vs the
# stock analyzer's top-1 (JumanppExec). Uses every Phase-1/2 component.
add_executable(eternitpe_score_compat_test
  tests/test_main.cpp
  tests/score_compat_test.cpp
  src/scorer/rnn_scorer.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitpe_score_compat_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_score_compat_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

target_compile_definitions(eternitpe_score_compat_test PRIVATE
  ETERNITPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitpe_score_compat_test COMMAND eternitpe_score_compat_test)

# Unit 8 (Phase 3): §8 ExactReadingConstraint — pure dictionary transitions
# over the Unit-3 reading index (no RNN dependency).
add_executable(eternitpe_constraint_test
  tests/test_main.cpp
  tests/constraint_test.cpp
  src/constraint/constraint.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitpe_constraint_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_constraint_test PRIVATE
  jpp_core jpp_jumandic utf8proc_static
)

target_compile_definitions(eternitpe_constraint_test PRIVATE
  ETERNITPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitpe_constraint_test COMMAND eternitpe_constraint_test)

# Unit 9 (Phase 3): §10.2 beam decoder over input positions — ALL-FAKE
# target (§17.3 artificial dictionary + artificial LM; no model, no jpp
# symbols referenced; Constraint virtuals are inline/pure so no
# constraint.cpp is needed).
add_executable(eternitpe_decoder_test
  tests/test_main.cpp
  tests/decoder_test.cpp
  src/decoder/beam_decoder.cpp
)

target_include_directories(eternitpe_decoder_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/src
)

add_test(NAME eternitpe_decoder_test COMMAND eternitpe_decoder_test)

# Unit 10 (Phase 3): production adapters (RnnScorer+MorphemeDictionary ->
# DecoderScorer/SurfaceLookup) + live-model structural smoke. Full live
# chain minus JumanppExec (no stock comparison; values §17.2-gated).
add_executable(eternitpe_adapters_test
  tests/test_main.cpp
  tests/adapters_test.cpp
  src/decoder/adapters.cpp
  src/decoder/beam_decoder.cpp
  src/constraint/constraint.cpp
  src/scorer/rnn_scorer.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitpe_adapters_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_adapters_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

target_compile_definitions(eternitpe_adapters_test PRIVATE
  ETERNITPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

target_sources(eternitpe_adapters_test PRIVATE src/constraint/unknown.cpp)

add_test(NAME eternitpe_adapters_test COMMAND eternitpe_adapters_test)

# Unit 11 (Phase 3): §11 unknown-word fallback — composite constraint +
# generator + adapter unknown path + decoder local-slot wiring. Live model;
# values are §17.2-gated, structure only (IMPLPLAN-11 §6).
add_executable(eternitpe_unknown_test
  tests/test_main.cpp
  tests/unknown_test.cpp
  src/constraint/unknown.cpp
  src/constraint/constraint.cpp
  src/decoder/adapters.cpp
  src/decoder/beam_decoder.cpp
  src/scorer/rnn_scorer.cpp
  src/dictionary/reading_index.cpp
  src/dictionary/morphemes.cpp
  src/util/normalize.cpp
)

target_include_directories(eternitpe_unknown_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_unknown_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

target_compile_definitions(eternitpe_unknown_test PRIVATE
  ETERNITPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitpe_unknown_test COMMAND eternitpe_unknown_test)

# Unit 13 (Phase 4): ConversionEngine public API (§13) + §17.4 conversion
# tests. Full stack; values are §17.2-gated, structure + auto-check only.
add_executable(eternitpe_engine_test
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

target_include_directories(eternitpe_engine_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_engine_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

target_compile_definitions(eternitpe_engine_test PRIVATE
  ETERNITPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitpe_engine_test COMMAND eternitpe_engine_test)

# Unit 14 (Phase 4): CLI eternitpe (design §14) + cli tests. Thin main
# over the FINAL engine API; eternitpe_cli_test drives parseCliArgs/runCli with
# a fixture engine (structure only — no ranking pins per §14).
add_executable(eternitpe
  src/cli/main.cpp
  src/cli/cli.cpp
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

target_include_directories(eternitpe PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(eternitpe PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

add_executable(eternitpe_cli_test
  tests/test_main.cpp
  tests/cli_test.cpp
  src/cli/cli.cpp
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

target_include_directories(eternitpe_cli_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

target_link_libraries(eternitpe_cli_test PRIVATE
  jpp_core jpp_jumandic jpp_rnn utf8proc_static
)

target_compile_definitions(eternitpe_cli_test PRIVATE
  ETERNITPE_TEST_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/model/jumandic.jppmdl"
)

add_test(NAME eternitpe_cli_test COMMAND eternitpe_cli_test)
