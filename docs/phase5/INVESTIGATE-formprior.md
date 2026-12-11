# INVESTIGATE-formprior — per-conjugation-form linear t0 of closed-set words

Read-only measurement. Probe: `docs/phase5/probes/probe_formprior.cpp`.
Run log: `docs/phase5/probes/probe_formprior_run.log`.
Model: `third_party/jumanpp/model/jumandic.jppmdl` (1,778,692 dictionary records).

## Measurement definition

For each dictionary record the probe reports the record id, surface, reading,
POS/sub-POS ids and names, conjType/conjForm ids and names, `Morpheme::rnnId`,
and the context-free linear step

```
t0 = LinearScorer::scoreSequence(dic.surface(id), {id}, &out).steps[0]
```

i.e. the first connection of a one-morpheme sequence, with BOS as the implicit
left context. The RNN vocab map was built (`RnnScorer::load` + `buildVocabMap`)
before enumeration. Families are grouped by `(baseform string, pos id, subpos id)`.
No family exceeded 300 records, so the reading-length restriction was not used.
Every record in every family scored successfully (`score_failures=0` throughout).

Build and run:

```
g++ -std=c++17 -O2 -ffast-math -Iinclude -Ithird_party/jumanpp/src \
  -Ithird_party/utf8proc -Ibuild/eternitype/jpp/src/core/cfg \
  -o /tmp/opencode/probe_formprior docs/phase5/probes/probe_formprior.cpp \
  src/dictionary/morphemes.cpp src/util/normalize.cpp \
  src/scorer/rnn_scorer.cpp src/scorer/linear_scorer.cpp \
  -Wl,--start-group build/eternitype/jpp/src/core/libjpp_core.a \
  build/eternitype/jpp/src/jumandic/libjpp_jumandic.a \
  build/eternitype/jpp/src/rnn/libjpp_rnn.a \
  build/eternitype/jpp/src/util/libjpp_util.a \
  build/eternitype/jpp/src/jumandic/libjpp_jumandic_spec.a \
  build/eternitype/jpp/src/core/codegen/libjpp_core_codegen.a \
  build/eternitype/jpp/libs/pathie-cpp/libpathie.a \
  build/eternitype/libutf8proc_static.a -Wl,--end-group -lpthread

/tmp/opencode/probe_formprior third_party/jumanpp/model/jumandic.jppmdl \
  > docs/phase5/probes/probe_formprior_run.log 2>&1
```

The in-chain values quoted in the task background (`なう` id16296 `-0.547608`,
`な` id8995 `-1.166307`) are connection scores with a lexical left context. The
context-free `steps[0]` values reported here differ by the left-context terms;
they are not the same quantity. Here the same two records measure `-0.305042`
(`なう`) and `-1.017170` (`な`); the ordering is unchanged.

## Requested-family coverage

| requested family | pos/subpos (id) | records | distinct rnnIds | distinct conjForm ids |
|---|---|---:|---|---:|
| ない (suffix) | 接尾辞/形容詞性述語接尾辞 (14/5) | 23 | 1 (rnnId 17) | 23 |
| ない (auxiliary) | 助動詞 (5) | **0** | — | — |
| いる | 接尾辞/動詞性接尾辞 (14/7) | 18 | 1 (rnnId 16) | 18 |
| れる | 接尾辞/動詞性接尾辞 (14/7) | 18 | 1 (rnnId 24) | 18 |
| られる | 接尾辞/動詞性接尾辞 (14/7) | 18 | 1 (rnnId 73) | 18 |
| ます | 接尾辞/動詞性接尾辞 (14/7) | 9 | 1 (rnnId 10) | 9 |
| た | **no auxiliary/接尾辞 group**; only 名詞/普通名詞 (6/1) | 1 | 1 (rnnId 2740) | 1 |
| だ | 判定詞 (4/0) | 40 | 1 (rnnId 12) | 40 |
| そう | **no 接尾辞 group** (see below) | 0 | — | — |
| 泳ぐ (control) | 動詞 (2/0) | 17 | 1 (rnnId 4134) | 17 |

Every existing family has exactly one rnnId; the RNN vocabulary therefore does
not distinguish conjugation forms within any measured family.

### Baseform string groups that do exist for the missing targets

- `ない` (47 records, 3 groups): 形容詞 (23, rnnId 56), 名詞/普通名詞 (1, rnnId 11),
  接尾辞/形容詞性述語接尾辞 (23, rnnId 17). No record has pos id 5 (助動詞).
  The same-string 形容詞 group is a different family: 基本形 id709 +1.221152,
  語幹 id8998 +0.045948, 文語連用形 id16297 +0.851419, 命令形 id55885 +0.887538.
  The pathological 文語連用形 `なう` id16296 belongs to the 接尾辞 family (rnnId 17),
  not to this 形容詞 family.
- `た` (1 record): 名詞/普通名詞 id 8568, rnnId 2740, conjForm 0, t0 +0.331121.
  No inflecting auxiliary record exists under baseform `た`.
- `そう` (19 records, 4 groups): 動詞 (16, rnnId 6239), 名詞/普通名詞 (1,
  rnnId 12238), 名詞/人名 (1, rnnId 12238), 指示詞/副詞形態指示詞 (1, rnnId 161).
  No record has pos id 14 (接尾辞).
- `ます` (28 records, 4 groups): 動詞 (17, rnnId 4957), 名詞/普通名詞 (1,
  rnnId 4198), 名詞/人名 (1, rnnId 4198), 接尾辞/動詞性接尾辞 (9, rnnId 10).
- `だ` (41 records, 2 groups): 判定詞 (40, rnnId 12), 名詞/普通名詞 (1,
  rnnId 2996).

## Family tables

### ない — 接尾辞/形容詞性述語接尾辞 (rnnId 17, 23 records)

| id | surface | reading | conjForm | t0 |
|---:|---|---|---|---:|
| 8995 | な | な | 1/語幹 | -1.017170 |
| 708 | ない | ない | 2/基本形 | -0.057793 |
| 55883 | なかれ | なかれ | 3/命令形 | -0.189353 |
| 90206 | なかろう | なかろう | 4/基本推量形 | -0.136803 |
| 98916 | なかろ | なかろ | 5/基本省略推量形 | -0.134927 |
| 58846 | なければ | なければ | 6/基本条件形 | -0.096307 |
| 2332 | なく | なく | 7/基本連用形 | -0.140637 |
| 96789 | なかった | なかった | 8/タ形 | 0.068906 |
| 102061 | なかったろう | なかったろう | 9/タ系推量形 | 0.282722 |
| 104600 | なかったろ | なかったろ | 10/タ系省略推量形 | 0.145169 |
| 96142 | なかったら | なかったら | 11/タ系条件形 | 0.162126 |
| 107256 | なくて | なくて | 12/タ系連用テ形 | -0.029923 |
| 109005 | なかったり | なかったり | 13/タ系連用タリ形 | 0.179434 |
| 96121 | なくちゃ | なくちゃ | 14/タ系連用チャ形 | 0.102624 |
| 102221 | なくっちゃ | なくっちゃ | 15/タ系連用チャ形２ | 0.106195 |
| 58103 | なけりゃ | なけりゃ | 16/音便条件形 | 0.060807 |
| 57426 | なきゃ | なきゃ | 17/音便条件形２ | 0.085615 |
| 23172 | なし | なし | 18/文語基本形 | -0.428871 |
| 92334 | なから | なから | 19/文語未然形 | -0.185511 |
| 16296 | なう | なう | 20/文語連用形 | -0.305042 |
| 24660 | なき | なき | 21/文語連体形 | -0.251605 |
| 55884 | なかれ | なかれ | 22/文語命令形 | -0.162300 |
| 56175 | ねえ | ねえ | 23/エ基本形 | -0.306237 |

### いる — 接尾辞/動詞性接尾辞 (rnnId 16, 18 records)

| id | surface | reading | conjForm | t0 |
|---:|---|---|---|---:|
| 58 | い | い | 1/語幹 | -0.881293 |
| 95 | いる | いる | 2/基本形 | -0.155261 |
| 59 | い | い | 3/未然形 | -0.832596 |
| 56171 | いよう | いよう | 4/意志形 | -0.334304 |
| 17309 | いよ | いよ | 5/省略意志形 | -0.628083 |
| 26771 | いろ | いろ | 6/命令形 | -0.438606 |
| 25242 | いれば | いれば | 7/基本条件形 | -0.309312 |
| 60 | い | い | 8/基本連用形 | -0.697385 |
| 61 | い | い | 9/タ接連用形 | -0.846143 |
| 14595 | いた | いた | 10/タ形 | -0.341582 |
| 49277 | いたろう | いたろう | 11/タ系推量形 | -0.229133 |
| 49029 | いたろ | いたろ | 12/タ系省略推量形 | -0.301614 |
| 49762 | いたら | いたら | 13/タ系条件形 | -0.261510 |
| 58865 | いて | いて | 14/タ系連用テ形 | -0.293030 |
| 29578 | いたり | いたり | 15/タ系連用タリ形 | -0.246439 |
| 58032 | いちゃ | いちゃ | 16/タ系連用チャ形 | -0.091978 |
| 47654 | いりゃ | いりゃ | 17/音便条件形 | -0.097427 |
| 17310 | いよ | いよ | 18/文語命令形 | -0.449752 |

### れる — 接尾辞/動詞性接尾辞 (rnnId 24, 18 records)

| id | surface | reading | conjForm | t0 |
|---:|---|---|---|---:|
| 57666 | れ | れ | 1/語幹 | -1.007148 |
| 30420 | れる | れる | 2/基本形 | -0.250931 |
| 57667 | れ | れ | 3/未然形 | -0.882549 |
| 1329716 | れよう | れよう | 4/意志形 | -0.373776 |
| 251427 | れよ | れよ | 5/省略意志形 | -0.653251 |
| 1404143 | れろ | れろ | 6/命令形 | -0.493672 |
| 1327386 | れれば | れれば | 7/基本条件形 | -0.345777 |
| 57668 | れ | れ | 8/基本連用形 | -0.800548 |
| 57670 | れ | れ | 9/タ接連用形 | -0.944848 |
| 1394373 | れた | れた | 10/タ形 | -0.277290 |
| 1346904 | れたろう | れたろう | 11/タ系推量形 | -0.268048 |
| 1314331 | れたろ | れたろ | 12/タ系省略推量形 | -0.352323 |
| 1236983 | れたら | れたら | 13/タ系条件形 | -0.392138 |
| 1386533 | れて | れて | 14/タ系連用テ形 | -0.288040 |
| 1296866 | れたり | れたり | 15/タ系連用タリ形 | -0.298025 |
| 1360468 | れちゃ | れちゃ | 16/タ系連用チャ形 | -0.160274 |
| 1245162 | れりゃ | れりゃ | 17/音便条件形 | -0.119827 |
| 251428 | れよ | れよ | 18/文語命令形 | -0.533770 |

### られる — 接尾辞/動詞性接尾辞 (rnnId 73, 18 records)

| id | surface | reading | conjForm | t0 |
|---:|---|---|---|---:|
| 63271 | られ | られ | 1/語幹 | -0.747934 |
| 29577 | られる | られる | 2/基本形 | -0.336470 |
| 63272 | られ | られ | 3/未然形 | -0.606997 |
| 1390617 | られよう | られよう | 4/意志形 | -0.315738 |
| 269225 | られよ | られよ | 5/省略意志形 | -0.610455 |
| 1403914 | られろ | られろ | 6/命令形 | -0.455392 |
| 1306531 | られれば | られれば | 7/基本条件形 | -0.330767 |
| 63273 | られ | られ | 8/基本連用形 | -0.511047 |
| 63275 | られ | られ | 9/タ接連用形 | -0.681690 |
| 1282250 | られた | られた | 10/タ形 | -0.315141 |
| 1401712 | られたろう | られたろう | 11/タ系推量形 | -0.345145 |
| 1251636 | られたろ | られたろ | 12/タ系省略推量形 | -0.291710 |
| 1331579 | られたら | られたら | 13/タ系条件形 | -0.293566 |
| 1380154 | られて | られて | 14/タ系連用テ形 | -0.233466 |
| 1268351 | られたり | られたり | 15/タ系連用タリ形 | -0.273678 |
| 1252271 | られちゃ | られちゃ | 16/タ系連用チャ形 | -0.125530 |
| 1338830 | られりゃ | られりゃ | 17/音便条件形 | -0.134245 |
| 269226 | られよ | られよ | 18/文語命令形 | -0.473895 |

### ます — 接尾辞/動詞性接尾辞 (rnnId 10, 9 records)

| id | surface | reading | conjForm | t0 |
|---:|---|---|---|---:|
| 9575 | ます | ます | 2/基本形 | -0.118644 |
| 15764 | ませ | ませ | 3/未然形 | -0.272352 |
| 1194049 | ましょう | ましょう | 4/意志形 | 0.108633 |
| 1324908 | ましょ | ましょ | 5/省略意志形 | -0.142729 |
| 15765 | ませ | ませ | 6/命令形 | -0.303280 |
| 151199 | ました | ました | 7/タ形 | 0.133937 |
| 197892 | ましたら | ましたら | 8/タ系条件形 | -0.038473 |
| 85148 | まして | まして | 9/タ系連用テ形 | -0.077325 |
| 205416 | ましたり | ましたり | 10/タ系連用タリ形 | -0.083132 |

### だ — 判定詞 (rnnId 12, 40 records)

| id | surface | reading | conjForm | t0 |
|---:|---|---|---|---:|
| 673 | だ | だ | 2/基本形 | 0.461829 |
| 8993 | な | な | 3/ダ列基本連体形 | -0.062373 |
| 12395 | の | の | 4/ダ列特殊連体形 | -0.031392 |
| 46657 | だろう | だろう | 5/ダ列基本推量形 | 0.616684 |
| 133050 | だろ | だろ | 6/ダ列基本省略推量形 | 0.287098 |
| 69551 | ならば | ならば | 7/ダ列基本条件形 | 0.247564 |
| 44358 | だった | だった | 8/ダ列タ形 | 0.762258 |
| 41069 | だったろう | だったろう | 9/ダ列タ系推量形 | 0.761102 |
| 42254 | だったろ | だったろ | 10/ダ列タ系省略推量形 | 0.702954 |
| 41971 | だったら | だったら | 11/ダ列タ系条件形 | 0.685506 |
| 18005 | で | で | 12/ダ列タ系連用テ形 | 0.017431 |
| 27309 | だったり | だったり | 13/ダ列タ系連用タリ形 | 0.713985 |
| 56253 | じゃ | じゃ | 14/ダ列タ系連用ジャ形 | 0.495159 |
| 25603 | なり | なり | 15/ダ列文語基本形 | 0.128807 |
| 1119 | なる | なる | 16/ダ列文語連体形 | 0.129787 |
| 72690 | なれば | なれば | 17/ダ列文語条件形 | 0.305764 |
| 105755 | である | である | 18/デアル列基本形 | 0.352678 |
| 1368987 | であれ | であれ | 19/デアル列命令形 | 0.400406 |
| 256705 | であろう | であろう | 20/デアル列基本推量形 | 0.431200 |
| 254706 | であろ | であろ | 21/デアル列基本省略推量形 | 0.354640 |
| 1239457 | であれば | であれば | 22/デアル列基本条件形 | 0.553115 |
| 1248351 | であり | であり | 23/デアル列基本連用形 | 0.294879 |
| 62685 | であった | であった | 24/デアル列タ形 | 0.745407 |
| 62075 | であったろう | であったろう | 25/デアル列タ系推量形 | 0.621752 |
| 64091 | であったろ | であったろ | 26/デアル列タ系省略推量形 | 0.583801 |
| 63042 | であったら | であったら | 27/デアル列タ系条件形 | 0.667885 |
| 62296 | であって | であって | 28/デアル列タ系連用テ形 | 0.818471 |
| 64201 | であったり | であったり | 29/デアル列タ系連用タリ形 | 0.698651 |
| 81041 | です | です | 30/デス列基本形 | 0.720815 |
| 88146 | っす | っす | 31/デス列音便基本形 | 0.499976 |
| 252174 | でしょう | でしょう | 32/デス列基本推量形 | 0.573918 |
| 299736 | っしょう | っしょう | 33/デス列音便基本推量形 | 0.626935 |
| 266780 | でしょ | でしょ | 34/デス列基本省略推量形 | 0.589451 |
| 269373 | っしょ | っしょ | 35/デス列音便基本省略推量形 | 0.629453 |
| 171765 | でした | でした | 36/デス列タ形 | 0.599669 |
| 1377983 | でしたろう | でしたろう | 37/デス列タ系推量形 | 0.480988 |
| 1285483 | でしたろ | でしたろ | 38/デス列タ系省略推量形 | 0.513602 |
| 1344149 | でしたら | でしたら | 39/デス列タ系条件形 | 0.488121 |
| 1394919 | でして | でして | 40/デス列タ系連用テ形 | 0.365412 |
| 1398707 | でしたり | でしたり | 41/デス列タ系連用タリ形 | 0.408733 |

### 泳ぐ — 動詞 control (rnnId 4134, 17 records)

| id | surface | reading | conjForm | t0 |
|---:|---|---|---|---:|
| 572409 | 泳 | およ | 1/語幹 | 0.065122 |
| 43450 | 泳ぐ | およぐ | 2/基本形 | 0.827638 |
| 1440884 | 泳が | およが | 3/未然形 | 0.687591 |
| 1748512 | 泳ごう | およごう | 4/意志形 | 0.668346 |
| 1661556 | 泳ご | およご | 5/省略意志形 | 0.276536 |
| 173416 | 泳げ | およげ | 6/命令形 | 0.586209 |
| 1641793 | 泳げば | およげば | 7/基本条件形 | 0.710027 |
| 783278 | 泳ぎ | およぎ | 8/基本連用形 | 0.701146 |
| 1721740 | 泳い | およい | 9/タ接連用形 | 0.488482 |
| 1741135 | 泳いだ | およいだ | 10/タ形 | 0.966323 |
| 1508405 | 泳いだろう | およいだろう | 11/タ系推量形 | 0.793879 |
| 1766598 | 泳いだろ | およいだろ | 12/タ系省略推量形 | 0.734272 |
| 1645645 | 泳いだら | およいだら | 13/タ系条件形 | 0.732701 |
| 1432995 | 泳いで | およいで | 14/タ系連用テ形 | 0.922815 |
| 1427397 | 泳いだり | およいだり | 15/タ系連用タリ形 | 0.763090 |
| 1563411 | 泳いじゃ | およいじゃ | 16/タ系連用チャ形 | 0.720195 |
| 1459199 | 泳ぎゃ | およぎゃ | 17/音便条件形 | 0.664508 |

## Common vs selected rare forms

| family | 基本形 | 基本連用形 | 語幹 | 命令形 | 文語連用形 | 文語命令形 |
|---|---:|---:|---:|---:|---:|---:|
| ない (suffix) | -0.057793 | -0.140637 | -1.017170 | -0.189353 | -0.305042 (なう) | -0.162300 |
| いる (suffix) | -0.155261 | -0.697385 | -0.881293 | -0.438606 | — | -0.449752 |
| れる (suffix) | -0.250931 | -0.800548 | -1.007148 | -0.493672 | — | -0.533770 |
| られる (suffix) | -0.336470 | -0.511047 | -0.747934 | -0.455392 | — | -0.473895 |
| ます (suffix) | -0.118644 | — | — | -0.303280 | — | — |
| だ (判定詞) | 0.461829 | — | — | — | — | — |
| 泳ぐ (control) | 0.827638 | 0.701146 | 0.065122 | 0.586209 | — | — |

For `だ`, the 文語基本形 is +0.128807 and the 文語連体形 is +0.129787, both
below the 基本形 +0.461829. For `ます`, no 語幹/基本連用形/文語 records exist
under conjType 31.

## Verdict

All measured families contain exactly one rnnId, so every conjugation form of a
family receives identical RNN steps: the RNN term carries no per-form signal and
cannot penalize form rarity. The linear term is not constant across forms; each
conjForm has its own context-free t0. In the closed-set suffix families the
rare forms are lower than 基本形 wherever they exist: for ない, 語幹 -1.017170,
文語連用形 (なう) -0.305042 and 命令形 -0.189353 versus 基本形 -0.057793 and
基本連用形 -0.140637; for いる/れる/られる the 語幹 and 未然形 are below 基本形;
for ます the 命令形 -0.303280 is below 基本形 -0.118644; for だ the 文語 forms
+0.128807/+0.129787 are below 基本形 +0.461829. The ordering is not monotone
"rarer = lower": 命令形 is above 基本連用形 for いる (-0.438606 vs -0.697385),
れる (-0.493672 vs -0.800548) and られる (-0.455392 vs -0.511047), and the
ordinary-verb control 泳ぐ shows the same direction (語幹 +0.065122 and
命令形 +0.586209 versus 基本形 +0.827638 and 基本連用形 +0.701146). The model
therefore contains a per-form linear t0 component that is lower for several rare
forms, but it is form-conditioned, not an isolated rarity term, and it is also
present for ordinary verbs; the RNN term has no per-form component. For the
pathological candidate, なう (id16296) has context-free t0 -0.305042 versus
な (id8995) -1.017170 and ない (id708) -0.057793: なう is 0.247249 below 基本形
and 0.164405 below 基本連用形, but 0.712128 above 語幹.

## Structural discrepancies with the requested target list

- `ない` has no 助動詞 (`pos` id 5) record; the only ない groups are 形容詞,
  名詞/普通名詞 and 接尾辞/形容詞性述語接尾辞.
- `た` has only one record (名詞/普通名詞); there is no inflecting た family.
- `そう` has no 接尾辞 record; the observed groups are 動詞, 名詞 (two sub-POS)
  and 指示詞.
- `ます` and `だ` do have the requested non-suffix groups: ます as
  接尾辞/動詞性接尾辞, だ as 判定詞.
