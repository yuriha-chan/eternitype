# INVESTIGATE — 切れ+い: measured contributions and model channels

Read-only. Probe `/tmp/opencode/probe_pair.cpp`, binary `/tmp/opencode/probe_pair`,
run log **`/tmp/opencode/probe_pair_run7.log`**; model
`third_party/jumanpp/model/jumandic.jppmdl`; defaults alpha 0.0176, beta 1.0,
gamma 1.0, beam 64, nbest 10; input `いるかがおよぐきれいなうみ`. Every number
below is from that run. No repo source/test/CMake changed.

## 0. Gates — no construction bug observed
Top-1 (rank 1) `イルカが泳ぐ切れいなう味`: rnn −19.968014, linear −0.707019,
local 0. Gold (rank 10) `イルカが泳ぐきれいな海`: rnn −19.837141, linear
−3.080856, local 0. Probe linear totals equal engine `linear_score` exactly
(diff 0 both chains); probe RNN sums equal `rnn_score` (top diff 1.43e−06, gold
0; float summation order only).

## 1. Records (all isUnknown=0)
Shared: `イルカ` id1250737 名詞/普通名詞 rnn7640; `が` id3635 助詞/格助詞 rnn6;
`泳ぐ` id43450 動詞/– 子音動詞ガ行/基本形 rnn4134.
top: `切れ` id63236 base 切る 動詞/– 子音動詞ラ行/**命令形** rnn622; `い` id58
base いる **接尾辞/動詞性接尾辞** 母音動詞/**語幹** rnn16; `なう` id16296 base ない
接尾辞/形容詞性述語接尾辞 イ形容詞アウオ段/文語連用形 rnn17; `味` id132131
名詞/普通名詞 rnn583.
gold: `き` id102 base くる 接尾辞/動詞性接尾辞 カ変動詞/基本連用形 rnn57; `れ`
id57666 base れる 接尾辞/動詞性接尾辞 母音動詞/語幹 rnn24; `い` id58 (as above);
`な` id8995 base ない 接尾辞/形容詞性述語接尾辞 イ形容詞アウオ段/語幹 rnn17;
`海` id250813 名詞/普通名詞 rnn638. The fragment `い` is not 動詞 いる (id96,
rnn98, step after bare 切れ −6.118823); it is the 動詞性接尾辞/語幹 record.

## 2. Per-node RNN score and per-connection linear stages
`rnn` = step value; `t0/bi/tri/total` = connection stages (probe_linear1 order).

| i | top node | rnn | t0 | bi | tri | total | gold node | rnn | t0 | bi | tri | total |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | イルカ | −7.767403 | −0.672856 | 1.551150 | 0.217719 | 1.096013 | イルカ | −7.767403 | −0.672856 | 1.551150 | 0.217719 | 1.096013 |
| 1 | が | +0.597195 | −0.103768 | 0.415380 | −0.039000 | 0.272612 | が | +0.597195 | −0.105321 | 0.415380 | −0.039000 | 0.271059 |
| 2 | 泳ぐ | −4.166916 | −0.499957 | 0.387336 | 0.028108 | −0.084513 | 泳ぐ | −4.166916 | −0.485893 | 0.387336 | 0.028108 | −0.070449 |
| 3 | 切れ | −3.550003 | −0.601398 | −0.015578 | −0.028640 | −0.645616 | き | −0.794539 | −1.104923 | 0.018913 | −0.033808 | −1.119818 |
| 4 | い | **−0.104242** | **−1.126961** | **0.292240** | **0.040417** | **−0.794304** | れ | −3.126761 | −1.168883 | 0.191165 | −0.005857 | −0.983575 |
| 5 | なう | −0.205399 | −0.547608 | 0.474223 | 0.034528 | −0.038857 | い | +1.640589 | −1.120090 | 0.214602 | 0.015762 | −0.889725 |
| 6 | 味 | −4.771245 | −0.985783 | 0.173827 | 0.047956 | −0.764000 | な | −0.490261 | −1.166307 | 0.471106 | −0.003559 | −0.698759 |
| 7 | EOS | – | −0.001235 | 0.255345 | −0.002465 | 0.251645 | 海 | −5.729045 | −1.106628 | 0.137930 | 0.043446 | −0.925252 |

Top sums t0 −4.539566 / bi 3.533923 / tri 0.298624 / total −0.707019; gold
t0 −6.932135 / bi 3.640403 / tri 0.210876 / total −3.080856 (gold EOS 0.239651).
RNN totals: top −19.968014, gold −19.837141. Suffix after `泳ぐ`: fragment
`切れ+い` −3.654244 (tail `切れ..味` −8.630888); gold `き+れ+い+な` −2.770972
(tail `き..海` −8.500017); single record `泳ぐ→きれいな` −5.235664. At defaults
the top−gold total gap is +2.371533 = beta·(+2.373837) + alpha·(−0.130873).

## 3. Pair 切れ(622) → い(16) versus comparison connections
Linear at 切れ→い: t0 −1.126961, bi +0.292240, tri +0.040417, total −0.794304;
measured pair increment (bi+tri) **+0.332657**.
Genuine: `断ち→切れ` −0.438320 / **+0.112185**; `断ち→切り` −0.451866 /
**+0.093974**; `遊び→尽くせる` −0.024162 / **+0.270484**; `感じ→入る` −0.239165
/ **+0.188031** (total / pair; first two are both 基本連用形).
Gold reference `泳ぐ→きれいな` (rank-6 candidate, one record each; the rank-10
gold chain splits it): t0 −0.185928, bi −0.016437, tri −0.015921, total −0.218286
/ pair **−0.032358**. Gold rank-10 span: `泳ぐ→き` −1.119818, `き→れ` −0.983575,
`れ→い` −0.889725, `い→な` −0.698759; most rewarded gold pair `イルカ→が`
+0.271059 (pair +0.376380). RNN at 切れ→い: **−0.104242**.

## 4. RNN histories from the same prefix [イルカ, が, 泳ぐ]
All ids known-index hits (unkId 11): 切れ 622, い 16, 切れる 1425, て 43,
いる(接尾辞) 16, いる(動詞) 98, れる 24, ない 17; `て` = id70418, `ない` = id708.

| history | step values | ‖Δh‖ final |
|---|---|---|
| 切れ → い | 切れ −3.550003, い **−0.104242** | 1.550658 |
| 切れ → いる(動詞 98) | 切れ −3.550003, いる −6.118823 | 1.259248 |
| 切れ → て | 切れ −3.550003, て −3.722476 | 1.512429 |
| 切れ → て → いる(16) | て −3.722476, いる **+0.959169** | 1.087923 |
| 切れ → ない | 切れ −3.550003, ない −0.304509 | 1.478388 |
| 切れ → れ → いる(16) | れ +0.027476, いる **+1.866242** | 0.886821 |
| 泳ぐ → きれいな | きれいな −5.235664 | 1.900482 |

At the `いる` step: after bare 切れ −0.104242; after 切れ→て +0.959169
(difference 1.063411; hidden distance 0.608299). The て step itself is
−3.722476, so 切れ→て→いる totals −2.763307 vs −0.104242 for 切れ→いる.

## 5. Stock in-process analyzer (shipped flags), kana-only input
`きれいな`: きれいな (形容詞/–, ダ列基本連体形) lin 1.228755, rnn −5.695472.
`きれいなうみ`: きれいな lin 1.096475, rnn −5.695472; うみ (名詞) lin −0.348720,
rnn −8.109450. `られる`: られる (接尾辞/動詞性接尾辞, 基本形) lin −0.336470,
rnn −7.308568. `たべられる`: たべ (動詞, 未然形) lin 0.728452, rnn −10.589076;
られる (接尾辞, 基本形) lin 0.080069, rnn −0.581293. Stock does not split
`きれい` into `きれ + い`; `られる` is one node; `たべられる` = `たべ + られる`.

## 6. Structural facts from the code
RNN: `RnnState` = `hidden`+`lastId`; `RnnStepInput` = `rnnId`+`numCodepoints`
(include/eternitype/rnn_scorer.h:53-64). Known-id scoring uses `from.lastId` and
the current id (src/scorer/rnn_scorer.cpp:372-390); `numCodepoints` is used only
on the unkId branch (415-446). The key is built from the model's RNN fields,
`{"baseform","pos"}` for jumandic (80-96, 325-362; maxent order 3, ctxLen 2,
291-292). No surface/reading/span/conjForm input; observed merges: い/いる(接尾辞)
rnn16, れ/れる rnn24, なう/な rnn17, 切れ(命令形)/切り(基本連用形) rnn622.
Linear: `AnalysisInput` from the surface plus one NodeInfo (entry ptr, codepoint
span) per morpheme; kernels `patternsAndUnigramsApply`, `applyBiStep2`,
`applyTriStep2`, `applyTriStep3` (src/scorer/linear_scorer.cpp:150-182, 204-253).
Templates (third_party/jumanpp/src/jumandic/shared/jumandic_spec.cc): unigrams
102-131 (surface, auxWord, pos, subpos, pos+subpos, conjtype, conjform,
surfaceLength, baseform); bigrams 133-181 (pos, pos+subpos, conjtype/conjform
variants, baseform→baseform, surface/auxWord, lexicalized, reading); trigrams
182-185 (pos³, (pos,subpos)³, (pos,subpos,conjform)³, lexicalized³). Spans and
word surface/baseform are represented; no template refers to an absent token.

## 7. Verdict
(i) **Contribution at 切れ→い versus comparisons.** RNN: −0.104242 at the pair;
same state gives て −3.722476, ない −0.304509, れ +0.027476, 動詞いる −6.118823,
and いる after て +0.959169 (path total −2.763307). Linear: pair increment
+0.332657 (connection total −0.794304) versus 断ち→切れ +0.112185, 断ち→切り
+0.093974, 遊び→尽くせる +0.270484, 感じ→入る +0.188031, 泳ぐ→きれいな −0.032358.
The linear term contributes a positive increment at this connection (above every
genuine compound and the gold reference, below the gold pair イルカ→が +0.376380);
the RNN contributes −0.104242.

(ii) **Structural channel for "bare 連用形 + 非自立 いる (no て)".** RNN: no.
Its inputs are the current/previous vocab ids, the hidden state and (unk only)
the span; the key (baseform,pos) cannot represent conjForm (切れ 命令形 and 切り
基本連用形 merge at rnn622) or a missing て token; only the previous id differs
(切れ 622 vs て 43), and the measured values differ (−0.104242 vs +0.959169).
Linear: node features include pos/subpos/conjtype/conjform/baseform/surface/span
and the n-gram templates include these classes, so both nodes and their context
are representable; but no template refers to an absent token, so "no て" is
represented only by the different node sequence (切れ→い vs 切れ→て→いる), not by
a feature of the pair itself.
