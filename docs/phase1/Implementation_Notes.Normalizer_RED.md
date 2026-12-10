# Implementation Notes — Phase 1 Unit 1 Normalizer (TDD RED)

Scope: RED phase only. `src/util/normalize.cpp` contains stub definitions returning empty results; no normalization logic implemented.

## Framework

- Vendored Catch2 is v2.13.10 (`CATCH_VERSION_MAJOR 2`, `CATCH_VERSION_MINOR 13`). Used v2 syntax (`#include <catch.hpp>`, `TEST_CASE`, `REQUIRE`, `STATIC_REQUIRE`).
- Test TU uses `tests/test_main.cpp` with `CATCH_CONFIG_MAIN`.
- Test file extension is `.cpp` (task deliverable), although the Implementation Plan writes `normalize_test.cc`.

## utf8proc build: fallback required

- `add_subdirectory(third_party/utf8proc)` fails under the installed CMake 4.5.1: utf8proc's `cmake_minimum_required(VERSION 3.0.0)` is rejected ("Compatibility with CMake < 3.5 has been removed from CMake").
- Per the Implementation Plan fallback, the root `CMakeLists.txt` instead defines `utf8proc_static` (STATIC) compiling `third_party/utf8proc/utf8proc.c` with PUBLIC include dir `third_party/utf8proc/`, and links it into `ime_normalize_test`.
- Because the fallback compiles a C source, `enable_language(C)` is required after `project(jumanpp_ime CXX)`. `project()`'s language list is otherwise unchanged.
- `utf8proc.c` includes `utf8proc_data.c` from its own directory, so no extra source entry is needed.

## Design conflict: う + U+3099 (flagged for Lead)

- The Implementation Plan's edge-case note says う+U+3099 has "no precomposed hiragana form" and should pass through unchanged.
- This is factually incorrect. U+3094 (ゔ, HIRAGANA LETTER VU) has canonical decomposition `<U+3046 U+3099>`. An empirical probe against the vendored utf8proc 2.9.0 (`utf8proc_normalize_utf32(..., UTF8PROC_COMPOSE)`) returns a single codepoint U+3094 for input `{U+3046, U+3099}`.
- Design §7 (the named authority) mandates Unicode NFC, and the Plan's own pipeline step 2 mandates NFC via utf8proc. Both imply composition to U+3094. Preventing that would require a special case that violates NFC.
- The RED test therefore asserts `normalize("う\u3099") == U"\u3094"` (length 1) and that it is not じ/ぢ/ず/づ. If the intended behavior really is passthrough, the Program's NFC step must be revised; that is a design decision, not a test-authoring one.

## API header

- The Plan's skeleton omits `<cstdint>` but declares `uint32_t`; added `#include <cstdint>` as required by the declarations. All other declarations, comments, namespaces, and `kNormalizationVersion = 1` match the Plan verbatim.

## Expected RED

- Stub `normalize` returns `{}` and stub `toUtf8` returns `{}`.
- Two test cases pass accidentally: empty input (stub empty result matches) and the version constant (header-only constexpr).
- 12 test cases fail, covering the 12 Plan matrix cases plus the two edge cases as 14 total test cases.
