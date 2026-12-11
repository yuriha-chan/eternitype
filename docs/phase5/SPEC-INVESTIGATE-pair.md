# SPEC-INVESTIGATE-pair — why is the pair 切れ+い not penalized enough?

Read-only investigation. Do NOT modify repo sources, tests, or CMake. Your only repo
write is ONE report file: docs/phase5/INVESTIGATE-pair.md. Probe source, logs, and
binaries go to /tmp/opencode.

## User's question (verbatim intent)

"連用形(動詞)-連用形(動詞) is legal for 複合動詞 (断ち切れない, 遊び尽くせる,
感じ入る) but there's no 着れい or 感じい. I think it should be penalized by RNN or
linear because it is a strange pair. why isn't it penalized enough?"

## Established facts you must start from (do not re-derive)

- Input `いるかがおよぐきれいなうみ`, defaults (alpha 0.0176, beta 1.0, gamma 1.0),
  beam 64, nbest 10. Top-1 = `イルカが泳ぐ切れいなう味`, gold `イルカが泳ぐきれいな海`
  ranks 10. Linear terms (CLI JSON): -0.707 vs -3.081. RNN sums: -19.968 vs -19.837.
- The engine's per-step RNN scores are bit-exact with stock (§17.2 gate), and
  LinearScorer's connection scores are bit-exact with stock's perceptron path on
  stock's own node sequences (probe_linear1 gate). So this is a property of the
  model's learned weights, not a kernel bug.
- Candidate morphemes are dictionary records; each has pos/subpos/conjType/conjForm
  (jumandic ids) and rnnId (see include/eternitype/morphemes.h).

## What to measure and report (this is the deliverable's core)

Probe /tmp/opencode/probe_pair.cpp (full stack: env, MorphemeDictionary, RnnScorer,
ReadingIndex, LinearScorer, ConversionEngine; link the eternitype sources the CLI
links).

1. Get the top-10 candidates for the input via engine.convert with default options.
   Pick (a) the top candidate and (b) the gold candidate (surface
   `イルカが泳ぐきれいな海`). For each morpheme of both chains print: id, surface,
   reading, baseform, pos / subpos / conjType / conjForm (resolve the names if cheap;
   numeric ids are acceptable), rnnId, isUnknown.
2. Per-step RNN scores along both chains (RnnScorer::step from the BOS initial state),
   including the exact pair of consecutive ids at the 切れ -> い boundary.
3. Per-connection LINEAR decomposition along both chains: for each connection i print
   t0[i] (unigram/pattern part), then the bigram increment (after applyBiStep2) and the
   trigram increments (after applyTriStep3), so the accumulation is auditable. Use the
   probe_linear1 algorithm (docs/phase5/probes/probe_linear1.cpp) unchanged except for
   the added prints.
4. The decisive comparison for the user's question:
   a. What does the model pay for the specific pair 切れ(きれ) -> い(い) (bigram +
      trigram contributions)?
   b. What does it pay for a GENUINE 連用形->連用形 compound pair? Any dictionary
      record pair works as long as both nodes exist, e.g. score the sequence for
      `たちきれない` (断ち|切れ|ない) or `あそびつくせる` (遊び|尽くせる) with
      LinearScorer::scoreSequence over the surface text, and print its per-connection
      decomposition the same way. Also try `かんじいる` (感じ|入る) if the records exist.
   c. Compare 切れ->い against 泳ぐ->きれいな in the gold chain, and against the most
      rewarded pair in the gold chain.
5. RNN side: print the per-step value and the resulting hidden-state delta for 切れ -> い
   versus a genuine continuation (e.g. 切れ -> ない / 切れ -> て). State plainly whether
   the RNN's value for い is high because the model rates (れる, いる) sequences highly
   (passive+progressive られている is frequent) and cannot see that て is absent.
6. Verdict: state which model term(s) fail to penalize the pair, by how much, and why
   (unseen specific pair => neutral weight; class-level feature learned on compound
   verbs => bonus; RNN sees only ids, not surfaces). Distinguish clearly:
   (i) our construction bug, (ii) model limitation, (iii) missing feature.
   If any measurement suggests (i), say exactly where and stop.

## Rules

- Print numbers, not adjectives. No hardcoded score expectations — relay live values.
- English only in the report. Keep the report under ~120 lines.
- Compile with g++ -std=c++17 -O2 -ffast-math; include dirs -Iinclude
  -Ithird_party/jumanpp/src -Ithird_party/utf8proc -Ibuild/eternitype/jpp/src/core/cfg;
  link the jpp .a group and these sources: src/dictionary/{morphemes,reading_index,
  bad_reading}.cpp src/scorer/{rnn_scorer,linear_scorer}.cpp src/util/normalize.cpp
  src/constraint/{constraint,unknown}.cpp src/decoder/{beam_decoder,adapters}.cpp
  src/engine/engine.cc. Redirect compiler output to a log and read the log.
- Do not run ctest. Only run your probe binary.
