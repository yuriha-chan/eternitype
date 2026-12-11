# SPEC-INVESTIGATE-linear-input — does the linear term's feature input explain the wrong ranking?

Read-only investigation. Do NOT modify repo sources, tests, or CMake. Your edits
outside /tmp/opencode are limited to writing ONE report file:
docs/phase5/INVESTIGATE-linear-input.md.

## Problem

At defaults (alpha 0.0176, beta 1.0, gamma 1.0) the engine converts
`いるかがおよぐきれいなうみ` to `イルカが泳ぐ切れいなう味` (top-1). Gold
`イルカが泳ぐきれいな海` is generated but ranks 10/10. Measured linear scores
(`--json`) of the top candidates:

    -0.7070 イルカが泳ぐ切れいなう味
    -0.7787 イルカが泳ぐ切れいなう見
    -1.3985 イルカが泳ぐ切れいなうみ
    -1.7078 イルカが泳ぐ着れいなう味
    -1.7795 イルカが泳ぐ着れいなう見
    -2.3029 イルカが泳ぐきれいなう味
    -2.3994 イルカが泳ぐ着れいなうみ
    -2.4858 イルカが泳ぐ着れいな海
    -2.7856 イルカが泳ぐ来れいな海
    -3.0809 イルカが泳ぐきれいな海

So the linear term prefers every fragmented variant over the gold suffix.

## Hypothesis to test

`LinearScorer::scoreSequence(surface, ids)` feeds the CANDIDATE SURFACE TEXT
(kanji rendering) to the perceptron as the analysis input, and derives node
spans from the surface byte lengths (src/scorer/linear_scorer.cpp:150-180).
Stock's perceptron is trained on the INPUT text (kana for our use case), i.e.
it scores a SEGMENTATION OF THE KANA STRING, not the naturalness of a kanji
rendering. If so, scoring the same morpheme sequences with the KANA input text
and READING-derived spans should rank the gold segmentation first.

## Deliverable

Probe at /tmp/opencode/probe_linear_input.cpp (uncommitted), plus the report.

1. Full stack: load the model, MorphemeDictionary, RnnScorer, ReadingIndex,
   LinearScorer, ConversionEngine (reuse the engine API; link the same sources
   the eternitype binary links — see CMakeLists.txt targets).
2. For inputs: `いるかがおよぐきれいなうみ`, `くけいせんたくりょういき`,
   `きょうあいなやまのしゅうらく` (or the actual docs/example inputs — read
   docs/example/input) run `convert` with DEFAULT options and nbest=10.
3. For every candidate compute:
   a. surface-based score: LinearScorer::scoreSequence(candidate.surface, ids)
      — MUST equal the candidate.linear_score from the engine (sanity gate;
      report any mismatch as a STOP).
   b. reading-based score: replicate probe_linear1's algorithm
      (docs/phase5/probes/probe_linear1.cpp) but build the AnalysisInput from
      the engine's NORMALIZED kana input and compute each node's span from the
      dictionary READING codepoint length of the id (sum to the input length;
      byte offsets follow the kana input's codepoint byte sizes). Entry rows /
      pattern rows / BOS/EOS handling stay exactly as probe_linear1.
   Print a table: candidate surface, surface-based score, reading-based score,
   and the rank ordering under each. Also print the candidate's rnn_score.
4. Bonus (same probe, cheap): run stock in-process (jumanpp::jumandic::
   JumanppExec with the shipped conf flags) on the KANA input and print its
   top-1 path's node entry pointers/surfaces with per-node scores (at(0) =
   linear, at(1) = rnn). Report whether stock's kana parse corresponds to the
   gold segmentation under canonical rendering.
5. Verdict in the report: does the reading-based variant rank gold top-1 for
   the problem input? Does it change input 1's winner? State which hypothesis
   the numbers support, and list any measurement that contradicts it. Do not
   propose implementation designs beyond a short closing paragraph.

## Environment / commands

- Repo: /workspace/eternitype. Model:
  third_party/jumanpp/model/jumandic.jppmdl.
- Standalone link recipe (post-rename, verified): see the build command used by
  docs/phase5/probes (compile with g++ -std=c++17 -O2 -ffast-math
  -Iinclude -Ithird_party/jumanpp/src -Ithird_party/utf8proc
  -Ibuild/eternitype/jpp/src/core/cfg, link the jpp .a group under
  build/eternitype/jpp/..., plus the needed eternitype src/*.cpp).
- Builds/tests are heavy; do not run ctest. The probe binary is the only thing
  you need to run. Redirect compiler output to a log and read the log; never
  judge a build through a truncated pipe.
- If a step is impossible as specified, STOP and report precisely where and
  why; do not substitute a different measurement silently.
