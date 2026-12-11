# INVESTIGATE — does the linear term's feature input explain the wrong ranking?

Fact-finding only; no repo sources/tests/CMake changed. Probe:
`/tmp/opencode/probe_linear_input.cpp` → `/tmp/opencode/probe_linear_input_run.log`
(uncommitted; kept outside the repo per the task). Model
`third_party/jumanpp/model/jumandic.jppmdl`, defaults `alpha 0.0176, beta 1.0,
gamma 1.0`, beam default, `nbest=10`. Inputs are the three docs/example lines
`いるかがおよぐきれいなうみ`, `くけいせんたくりょういき`,
`きょうあいなたにまのしゅうらく` (the third one is the docs spelling; the task
text writes `…やまの…`).

Probe phases, all in one process, sequential so only one model copy is resident:
stock `JumanppExec` on the kana input → `ConversionEngine::load` + `convert`
(defaults) → independent `JumanppEnv` + `MorphemeDictionary` + `LinearScorer`
plus a probe-local kernel stack. The independent `LinearScorer`: gives the
surface-based score; the probe-local stack replicates
`LinearScorer::scoreSequence`'s kernel call exactly (`patternsAndUnigramsApply`
over one `[path..EOS]` batch, then per-connection
`applyBiStep2`/`applyTriStep2`/`applyTriStep3`, BOS row for `i-1,i-2 < 0`) but
builds the `AnalysisInput` from the engine's normalized kana input and each
node span from `normalize(dic.reading(id)).size()` codepoints.

Build (repo root; same source set as the `eternitype` target):

```
g++ -std=c++17 -O2 -ffast-math -Iinclude -Ithird_party/jumanpp/libs \
  -Ithird_party/jumanpp/src -Ibuild/eternitype/jpp/src/core/cfg \
  -Ibuild/eternitype/jpp/src/util/cfg \
  -Ithird_party/jumanpp/libs/pathie-cpp/include -Ithird_party/utf8proc \
  -o /tmp/opencode/probe_linear_input /tmp/opencode/probe_linear_input.cpp \
  src/engine/engine.cc src/decoder/adapters.cpp src/decoder/beam_decoder.cpp \
  src/constraint/constraint.cpp src/constraint/unknown.cpp \
  src/scorer/rnn_scorer.cpp src/scorer/linear_scorer.cpp \
  src/dictionary/reading_index.cpp src/dictionary/bad_reading.cpp \
  src/dictionary/reading_index_cache.cpp src/dictionary/morphemes.cpp \
  src/util/normalize.cpp -Wl,--start-group \
  build/eternitype/jpp/src/core/libjpp_core.a \
  build/eternitype/jpp/src/jumandic/libjpp_jumandic.a \
  build/eternitype/jpp/src/rnn/libjpp_rnn.a \
  build/eternitype/jpp/src/util/libjpp_util.a \
  build/eternitype/jpp/libs/pathie-cpp/libpathie.a \
  build/eternitype/libutf8proc_static.a -Wl,--end-group -lpthread
```

Run: `/tmp/opencode/probe_linear_input third_party/jumanpp/model/jumandic.jppmdl`.

## 1. Sanity gates

- **3a surface gate: PASS.** For all 30 candidates (10 × 3 inputs),
  `LinearScorer::scoreSequence(candidate.surface, ids)` equals the engine's
  `Candidate::linear_score` exactly (`diff == 0` on every row; the probe prints
  `SANITY-GATE MISMATCH` otherwise and none appeared; probe exits `GATE-PASS`).
  Independent `LinearScorer` instance, same model produces bit-identical totals.
- **No synthetic ids** in the 30 candidates, so every candidate was scorable in
  the reading variant; no `READ-FAIL` rows. Every reading-span accumulation
  partitioned the normalized input exactly (the probe rejects a non-exact
  total; none occurred).
- **Reading-kernel validation: PASS.** Running the reading-based function on
  stock's own top-1 entry sequence reproduces stock's per-connection `at(0)`
  linear scores: max |diff| `2.98e-08` (`いるかが…`), `0`
  (`くけいせん…`), `1.19e-07` (`きょうあいな…`), EOS included. This is the same
  tolerance class as `probe_linear1`'s surface gate, so the kana-input /
  reading-span kernel is faithful and the scores below are not a replica bug.

## 2. Problem input `いるかがおよぐきれいなうみ` (13 cp)

Rubric: `eRk` = engine order, `sRk` = surface-based order (identical to engine),
`rRk` = reading-based order.

| # | candidate | rnn_score | engine/surface lin | reading lin | eRk | sRk | rRk |
|---|-----------|-----------|--------------------|-------------|-----|-----|-----|
| 1 | イルカが泳ぐ切れいなう味 | −19.96801 | −0.707019 | −2.317043 | 1 | 1 | **1** |
| 2 | イルカが泳ぐ切れいなう見 | −20.36568 | −0.778728 | −2.410157 | 2 | 2 | 2 |
| 3 | イルカが泳ぐ切れいなうみ | −20.51179 | −1.398536 | −2.588793 | 3 | 3 | 3 |
| 4 | イルカが泳ぐ着れいなう味 | −18.77838 | −1.707842 | −3.425933 | 4 | 4 | 4 |
| 5 | イルカが泳ぐ着れいなう見 | −18.74313 | −1.779550 | −3.519047 | 5 | 5 | 5 |
| 6 | イルカが泳ぐきれいなう味 | −19.00385 | −2.302864 | −3.606559 | 6 | 6 | 6 |
| 7 | イルカが泳ぐ着れいなうみ | −19.18786 | −2.399359 | −3.697683 | 7 | 7 | 7 |
| 8 | イルカが泳ぐ着れいな海 | −19.63460 | −2.485833 | −3.861690 | 8 | 8 | 8 |
| 9 | イルカが泳ぐ来れいな海 | −20.59466 | −2.785546 | −4.171632 | 9 | 9 | 10 |
| 10 | **イルカが泳ぐきれいな海 (gold)** | −19.83714 | −3.080856 | −4.042315 | 10 | 10 | **9** |

Only ranks 9/10 swap. Gold is still bottom-2; the fragments stay on top. The
reading input changes absolute scores by −0.96…−1.74, but the gold path gets the
smallest improvement (−0.961), so the relative position barely moves.

Other inputs (full tables in the log):

- `くけいせんたくりょういき`: gold `矩形選択領域` is rank 1 under engine,
  surface and reading scores (1.520293 / 0.138532); reading order changes only
  positions 4–9. Winner unchanged.
- `きょうあいなたにまのしゅうらく`: gold `狭隘な谷間の集落` is not in the
  nbest-10 set, so the gold-vs-reading question cannot be measured there.
  Reading order keeps the same winner `今日会いな谷間の集落` (−0.941919) and
  only permutes low-ranked variants (京あいな谷間 rises 3→2, 今日開いな谷間
  falls 2→3, rank 4↔7 swap).

**No input's top-1 changes under the reading-based linear score.**

## 3. Stock in-process on the kana input (part 4)

Stock top-1 for `いるかがおよぐきれいなうみ` (at(0)=linear, at(1)=rnn; log
lines 20–25):

| node | entryPtrRaw | surface | linear at(0) | rnn at(1) |
|------|-------------|---------|--------------|-----------|
| 0 | 7422572 | いるか | 0.650884 | −10.089375 |
| 1 | 10786744 | が | −0.078561 | −1.928970 |
| 2 | 9309392 | およぐ | −0.252392 | −10.681114 |
| 3 | 11598748 | きれいな | −0.333510 | −7.652864 |
| 4 | 33467919 | うみ | −0.391536 | −9.198541 |
| EOS | −2147483646 | — | 0.270700 | −2.096720 |

Stock's kana parse **does not** correspond to the gold segmentation: 5
morphemes vs gold's 8, and every lexical node is a different dictionary record
even where the reading matches. Gold ids→raws:
`7422612 10786744 9308872 28841306 4366974 28842028 20499478 9460382`
(イルカ / が / 泳ぐ / き / れ / い / な / 海); stock raws:
`7422572 10786744 9309392 11598748 33467919` (いるか / が / およぐ /
きれいな / うみ). Records:

```
stock: id=237704  raw=7422572  'いるか' 'いるか' pos=6 subpos=1 ct=0  cf=0
       id=3635    raw=10786744 'が'     'が'     pos=9 subpos=1 ct=0  cf=0
       id=28110   raw=9309392  'およぐ' 'およぐ' pos=2 subpos=0 ct=4  cf=2
       id=104222  raw=11598748 'きれいな' 'きれいな' pos=3 subpos=0 ct=21 cf=3
       id=22020   raw=33467919 'うみ'   'うみ'   pos=6 subpos=1 ct=0  cf=0
gold:  id=1250737 raw=7422612  'イルカ' 'いるか' pos=6 subpos=1 ct=0  cf=0
       id=3635    raw=10786744 'が'     'が'     pos=9 subpos=1 ct=0  cf=0
       id=43450   raw=9308872  '泳ぐ'   'およぐ' pos=2 subpos=0 ct=4  cf=2
       id=102     raw=28841306 'き'     'き'     pos=14 subpos=7 ct=14 cf=8
       id=57666   raw=4366974  'れ'     'れ'     pos=14 subpos=7 ct=1  cf=1
       id=58      raw=28842028 'い'     'い'     pos=14 subpos=7 ct=1  cf=1
       id=8995    raw=20499478 'な'     'な'     pos=14 subpos=5 ct=18 cf=1
       id=250813  raw=9460382  '海'     'うみ'   pos=6 subpos=1 ct=0  cf=0
```

Stock also prefers kana-surface records (`いるか`, `うみ`) over the
katakana/kanji records the engine's candidates use, and prefers the single
`きれいな` adjective over gold's `き+れ+い+な` split. Stock's per-connection
linear total for this path (sum of at(0), EOS included) is **−0.134**; the
reading-based linear total of the gold candidate is **−4.042**, and of the
engine's top candidate **−2.317**. The linear model is therefore consistent with
stock: given stock's records/segmentation it scores that path far above every
engine candidate. The gap is in *which entry records/morpheme sequence* the
candidate carries, not in the characters of the analysis input.

## 4. Verdict

**No — the reading-based variant does not rank gold top-1: `イルカが泳ぐきれいな海`
stays rank 9/10 for the problem input (−4.042315, behind every fragment), and the
reading-based linear score changes no input's winner (input 1 keeps
`切れいなう味`, input 2 keeps `矩形選択領域`). The numbers do not support the
hypothesis that the analysis-input text explains the wrong ranking.**

Measurements that contradict the hypothesis as stated:

1. With the kana input and reading spans, gold moves only 10th → 9th; the
   fragment `切れいなう味` stays first by 1.73 (reading) / 1.61 (surface).
2. Stock's own kana parse is not the gold segmentation: different node count
   (5 vs 8) and different dictionary records (kana-surface いるか/うみ,
   `きれいな` as one adjective). So "stock scores a segmentation of the kana
   string" does not imply it scores the gold morpheme sequence.
3. Under the same reading input, stock's entry sequence scores −0.134 while the
   gold candidate's entry sequence scores −4.042; the linear kernel validation
   reproduces stock's per-connection values to <1.2e-07. The dominant variable
   is the entry/segmentation choice, not surface-vs-kana text.
4. Reading input does shift absolute linear scores (−0.96…−1.74 here), so the
   input text is not irrelevant to scoring; it just does not reorder candidates
   at this n-best.

Closing (one paragraph, no design proposal): replacing the surface text with the
kana input inside the current re-ranker would not change the observed ranking;
the measurements localize the discrepancy to how candidate morpheme sequences
are chosen (entry records and segmentation), which is where a follow-up
investigation should look. The probe does not measure candidate generation, so
that localization is the measured result, not a proposed fix.
