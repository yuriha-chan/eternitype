# eternitype

Kana–kanji conversion as **constrained generation** over the stock Juman++ v2
pretrained RNN language model — no retraining, no model modification, no
Juman++ C++ source changes.

```console
$ ./build/eternitype/eternitype --model third_party/jumanpp/model/jumandic.jppmdl "きょうはいしゃにいく"
今日は医者に行く
今日歯医者に行く
今日は医者に逝く
今日歯医者に逝く
… (10 candidates total)
```

Input a Japanese reading in kana; get ranked candidate sentences in kanji.
The reading selects which dictionary morphemes may appear (a reading index +
a generation constraint), and the pretrained Juman++ RNN scores each candidate
morpheme sequence. Any nonempty input yields at least one candidate —
characters outside dictionary coverage fall back to unknown-word handling with
a configurable penalty. Results are approximate n-best, ranked by LM score.

Stock Juman++ *analyzes* existing text; an IME must *generate* text from a
reading. Reusing the stock model unmodified keeps the entire pretrained LM and
dictionary, and keeps this engine's per-morpheme RNN scores bit-exactly
compatible with the stock binary — enforced by a regression test that compares
live against Juman++'s own analysis path in-process.

## Documentation map

| You want… | Go to |
| --- | --- |
| **Tutorial** — run your first conversion | demo above; full build steps in [docs/SETUP.md](docs/SETUP.md) |
| **How-to** — build, run the test suite, stdin/JSON modes, measure memory | [docs/SETUP.md](docs/SETUP.md) |
| **Reference** — CLI options, library API, measured performance | sections below |
| **Explanation** — design rationale, model internals, engineering records | [How it works](#how-it-works) below; [docs/PHASE0_REPORT.md](docs/PHASE0_REPORT.md); per-phase [docs/phase4/WALKTHROUGH.md](docs/phase4/WALKTHROUGH.md) (each `docs/phaseN/` has one) |

## Build and first run

Prerequisite (one-time, ~302 MB download): the Juman++ v2.0.0-rc4 release
tarball, which is **not** part of this repository — see
[docs/SETUP.md](docs/SETUP.md) for the exact commands (extract, rename to
`third_party/jumanpp`, apply our build-system patch
[docs/patches/jumanpp-2.0.0-rc4-add-subdirectory.patch](docs/patches/jumanpp-2.0.0-rc4-add-subdirectory.patch)).

```sh
cmake -S . -B build/eternitype -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/eternitype -j 2
./build/eternitype/eternitype --model third_party/jumanpp/model/jumandic.jppmdl "きょうはいしゃにいく"
```

The first invocation builds the reading index in memory (~6 s cold start on
the reference machine, 2-core CPU); pass `--cache PATH` to persist it across
runs.

## CLI reference

```text
eternitype --model PATH [--beam N] [--nbest N] [--json]
                     [--cache PATH] [--unknown-penalty F]
                     [--rnn-weight F] [--linear-weight F] [--local-weight F]
                     [READING]
```

| Option | Default | Meaning |
| --- | --- | --- |
| `--model PATH` | required | path to the jumandic `.jppmdl` (not in this repo — see [docs/SETUP.md](docs/SETUP.md)) |
| `--beam N` | 64 | beam width per input position |
| `--nbest N` | 10 | maximum candidates returned |
| `--json` | off | output scores too; single-shot = pretty JSON, stdin mode = one JSON object per line (JSONL) |
| `--cache PATH` | memory-only | persist the reading index across runs |
| `--unknown-penalty F` | 3.0 | score penalty per unknown (input-fragment) morpheme |
| `--rnn-weight F` | 0.0176 | α — RNN LM weight (the model's own calibration; the measured-best default) |
| `--linear-weight F` | 1.0 | β — linear model weight (post-generation re-rank; `--linear-weight 0` skips it) |
| `--local-weight F` | 1.0 | γ — local-score weight (the unknown penalty term) |
| *positional* | — | single-shot input; if absent, read lines from stdin (one conversion per line, model loaded once) |

Exit codes: `0` success, `1` usage error, `2` model load failure. Repeated
flags: last occurrence wins. Empty stdin lines convert to the empty candidate
(the pipeline is a total function over raw bytes, including invalid UTF-8).

## Library API

```cpp
#include "eternitype/engine.h"

eternitype::ModelConfig cfg;
cfg.model_path = "third_party/jumanpp/model/jumandic.jppmdl";  // required
// cfg.cache_path = "index.cache";      // optional: persist reading index
eternitype::ConversionEngine engine;
auto st = eternitype::ConversionEngine::load(cfg, &engine);
if (st.isOk()) {
  // Options default to beam_width=64, nbest=10,
  // rnn/linear/local weights = 1.0/0.0/1.0.
  auto cands = engine.convert("きょうはいしゃにいく", {});
  for (const auto& c : cands) {
    // c.surface      — concatenated morpheme surfaces (UTF-8)
    // c.score        — final ranked total (EOS included)
    // c.rnn_score    — summed RNN LM score
    // c.morphemes    — morpheme ids; engine.surfaceOf(reading, id)
    //                  resolves each to its surface string
  }
}
```

`convert()` normalizes raw UTF-8 internally (NFC, katakana→hiragana,
half-width→full-width) and always applies the unknown fallback. Full contract:
[include/eternitype/engine.h](include/eternitype/engine.h).

## How it works

1. **Reading index.** At load, all ≈1.78 M dictionary records are enumerated
   and their ≈1.15 M normalized readings inserted into a trie. Lookup is
   common-prefix search per input position.
2. **Constraint.** The exact-reading constraint's states are input positions;
   a transition consumes one morpheme reading; only full consumption of the
   input is accepting. Future input modes (prefix, fuzzy) are new constraint
   classes — the LM scorer is untouched by design.
3. **Scoring.** The stock Juman++ RNN (an NCE-trained Mikolov-style LM over a
   baseform+POS vocabulary) scores morpheme transitions. The adapter
   reproduces the stock binary's per-node scores bit-exactly; unknown words
   use the stock model's unknown-word scoring plus the configurable penalty.
4. **Search.** Beam search over input positions (not morpheme counts) with
   backpointers, surface dedup, and starvation-triggered widening. Scoring is
   batched per position; the batched path is verified bit-exact against the
   scalar path.

## Status and limitations

Phases 0–4 of the design are complete: model-internals investigation,
reading index (+ on-disk cache), RNN adapter with the bit-exact compatibility
gate, constrained beam search with unknown fallback, engine API, and CLI.

Not yet implemented (planned): linear-model integration (β), multi-turn
session state for context-dependent ranking (e.g. はし → 橋/端/箸), prediction,
error correction.

Honest limits:

- N-best is approximate (beam pruning); there is no exact-N-best guarantee.
- Warm short-input latency is 1.4–36 ms on the reference machine, but some
  longer inputs exceed the design's draft targets —
  [docs/phase4/PERF_MEASUREMENT.md](docs/phase4/PERF_MEASUREMENT.md) has the
  full distribution.
- Peak RSS is ~545 MB (resident full dictionary + reading trie; the model file
  itself is memory-mapped).

The project was built against a Japanese-language design specification (v0.1)
that is not part of this repository.

## Development records

Development is test-first (RED–GREEN–REFACTOR, one unit at a time). Each
phase's cycle records live in `docs/phaseN/WALKTHROUGH.md`;
[docs/TASKS.md](docs/TASKS.md) is the task ledger and
[docs/CONSULTATION.md](docs/CONSULTATION.md) the decision log (e.g. the ruling
that unknown fallback is a composite constraint class). The Juman++ patch is
build-system-only and validated against the release tarball;
[docs/PHASE0_REPORT.md](docs/PHASE0_REPORT.md) documents the reverse-engineered
model format and internals.

## License

eternitype's own code is licensed under the **Apache License, Version 2.0**
(see [LICENSE](LICENSE)); every source file carries the standard header, and
[NOTICE](NOTICE) records third-party attributions. Vendored
[third_party/utf8proc](third_party/utf8proc) keeps its own MIT `LICENSE.md`.
Juman++ v2.0.0-rc4 **code** is Apache-2.0 per the upstream repository's
LICENSE (<https://github.com/ku-nlp/jumanpp>; the release tarball omits the
file); its pretrained model weights are a separate distribution not covered
by that code license.
