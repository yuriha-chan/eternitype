# Build & Setup

## Third-party dependencies

Two vendored trees under `third_party/`:

- **utf8proc** (v2.9.0, MIT) — committed to this repository. The upstream
  CMakeLists does not configure under CMake 4.x, so the root `CMakeLists.txt`
  compiles `utf8proc.c` directly into `utf8proc_static`.
- **Juman++ v2.0.0-rc4** (ku-nlp/jumanpp) — **not** committed (302 MB tarball;
  includes the 408 MB pretrained `model/jumandic.jppmdl`). Restore it once:

  ```sh
  # 1. fetch the pinned release tarball
  #    https://github.com/ku-nlp/jumanpp/releases/download/v2.0.0-rc4/jumanpp-2.0.0-rc4.tar.xz
  tar -xJf jumanpp-2.0.0-rc4.tar.xz -C third_party
  mv third_party/jumanpp-2.0.0-rc4 third_party/jumanpp

  # 2. apply our build-system patch (add_subdirectory consumer integration)
  patch -d third_party -p1 < docs/patches/jumanpp-2.0.0-rc4-add-subdirectory.patch
  ```

  The patch is build-system-only (no C++ source changes) and a validated copy
  ships in this repository at `docs/patches/`.

## Build

CMake ≥ 3.10 and a C++17 compiler. CMake 4.x works: the root `CMakeLists.txt`
forces the policy minimum that the vendored trees need. On the reference
environment, cmake/ninja are pip `--user` installs:

```sh
export PATH="$HOME/.local/bin:$PATH"   # only for pip-installed cmake/ninja
cmake -S . -B build/eternitype -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/eternitype -j 2
```

The root CMakeLists already sets `JPP_ENABLE_TESTS=OFF`,
`JPP_USE_PROTOBUF=OFF`, and the policy minimum — no extra flags needed.

## Tests

```sh
ctest --test-dir build/eternitype --output-on-failure
```

13 targets: normalizer, morphemes, reading index, reading-index cache, RNN
scorer, RNN step/batch, score-compat (bit-exact vs the stock binary), exact
constraint, beam decoder, production adapters, unknown fallback,
ConversionEngine, CLI.

## CLI

```sh
MODEL=third_party/jumanpp/model/jumandic.jppmdl

# plain output: one surface per line
./build/eternitype/eternitype --model $MODEL "きょうはいしゃにいく"

# JSON with per-candidate scores
./build/eternitype/eternitype --model $MODEL --json きょうはいしゃにいく

# continuous stdin mode (model loaded once; --json emits compact JSONL)
printf 'はし\nとうきょうだいがく\n' | ./build/eternitype/eternitype --model $MODEL
```

First load builds the reading index in memory (~4 s); pass `--cache PATH` to
persist it across runs. Other flags: `--beam`, `--nbest`, `--unknown-penalty`,
`--rnn-weight`, `--linear-weight`, `--local-weight`.

## Performance measurement

`scripts/measure_rss.sh` — peak RSS of one single-shot CLI run
(python3 `getrusage(RUSAGE_CHILDREN)`; `/usr/bin/time` is absent on the
reference environment). Measured numbers live in
`docs/phase4/PERF_MEASUREMENT.md`.
