# INVESTIGATE — EOS finish / 和語 stem readings / spurious ２−３木 surface

Fact-finding only; no production/test code changed. Probes:
`docs/phase5/probes/probe_stem.cpp`→`probe_stem_run.log`; `probe_surface.cpp`→
`probe_surface_run.log`, `probe_surface_stock_cli_run.log` (sources/logs in docs/phase5/probes).
Build = task probe recipe + `src/dictionary/morphemes.cpp` (`reading_index.cpp`, `util/normalize.cpp`
for the surface probe); model `third_party/jumanpp/model/jumandic.jppmdl`.
Enumeration path: `MorphemeDictionary::load`, `src/dictionary/morphemes.cpp:76-123`.

## PROBLEM 1 — 和語動詞 stem entries

### (a) Live signature (`probe_stem_run.log`)
Resolved ids are Juman ids from `JumandicIdResolver::dicToJuman`
(`src/dictionary/morphemes.cpp:109-117`); raw = model storage ptr/id
(`morphemes.cpp:102-108`). Model conjform: `語幹` raw=2→resolved 1;
`基本形` raw=1→resolved 2. Stem/full pairs (all pos 動詞 2, subpos 0, same baseform):

| verb | entryPtrRaw stem / full | surface·reading stem / full | conjType raw→resolved | conjForm stem / full |
|---|---|---|---|---|
| 走 | 31448172 / 21449106 | 走·はし / 走る·はしる | 4→10 子音動詞ラ行 | **2→1 語幹** / 1→2 基本形 |
| 貼 | 65130702 / 21794836 | 貼·は / 貼る·はる | 4→10 子音動詞ラ行 | **2→1 語幹** / 1→2 基本形 |
| 聞 | 31318968 / 10967244 | 聞·き / 聞く·きく | 10→2 子音動詞カ行 | **2→1 語幹** / 1→2 基本形 |
| 食 | 21673526 / 11835952 | 食·く / 食う·くう (base 食う) | 12→12 子音動詞ワ行 | **2→1 語幹** / 1→2 基本形 |
| 食べる (full) | 17412668 | 食べる·たべる | 1→1 母音動詞 | 1→2 基本形 |

`食` has **no reading `た`** in this model: records are 食/く(base 食う),
食/しょく(base 食, 食す, 食する), 食/は(base 食む); 食/しょく base 食す is
also 語幹 (raw cf 2, ct raw 6→resolved 5 子音動詞サ行). Exact discriminator:
**`m.conjForm == 1` (raw 語幹) AND `m.pos == 2` (動詞)**. Stem vs full form
share pos/subpos/conjType/baseform pointer; they differ only in surface/reading
and conjForm. `m.conjForm==1` is exact: across all 1,778,692 records only raw
`語幹` resolves to 1 (29,111; log `:212-213`). Raw ids are model-specific; the
resolved id is what `Morpheme` exposes (`include/eternitype/morphemes.h:59-62`).

### (b) Scale / false positives (`probe_stem_run.log:206-326`)
- raw 語幹 = resolved cf 1 = **29,111**. By pos: **動詞 20,268**, 形容詞 8,730,
  助動詞 22, 接尾辞 91; **no 名詞**. conjForm alone ⇒ **8,843 non-verb false
  positives**; + `pos==2` removes them all, yielding 20,268 verb stems.
- Verb stems: **13,531 surface≠reading** (kanji-surface/kana-stem 走:はし class),
  **6,737 surface==reading** (kana stems, e.g. とれ).
- Verb-stem conjType: 母音 11,577; ラ行 2,935; サ行 2,360; カ行 1,067; ワ行 886;
  マ行 621; タ行 301; ガ行 119; バ行 109; ナ行 7; 促音便 4; ラ行イ形 13;
  ワ行文語 7; **サ変 251; ザ変 72; カ変 1**; ます型接尾辞 6; 無活用 4. Thus
  pos+conjForm is broader than strict 和語 (it includes サ変/ザ変 stems).
- 15 kanji-surface stems, one per conjType, in log `== 語幹 samples`
  (e.g. 目だ/めだ, 強い/しい, 揺る/ゆる, 剥/む, 好/この, 被/かぶ, 行/い, 死/し).

## PROBLEM 2 — EOS finish in conversion ranking

### (a) Where decode() adds it
`src/decoder/beam_decoder.cpp:182`:
`candidate.score = hyp.total + alpha * scorer.finish(states[hyp.rnnHandle]);`
Only `Candidate.score` (final ranked total; `include/eternitype/decoder.h:45`
"EOS included"). It is not in `rnn_score` (`:183`) and not in search pruning:
`next.total = ((hyp.total + alpha*score) + beta*linear) + gamma*local - penalty`
with no finish (`:145-159`). Completion sort: `a.score > b.score`, then
`a.morphemes < b.morphemes` (`:189-195`). `finish` → `RnnScorer::finish`
(`src/decoder/adapters.cpp:80-82`, `src/scorer/rnn_scorer.cpp:448`).

### (b) Tests that pin EOS-in-ranking
EOS-sensitive = nonzero `finishScore` + literal score/ranking, all in
`tests/decoder_test.cpp`:
- Unit9 case 1 `:186,:204` (`finish0=0.75`, only term); case 2 `:220,:241-243`
  (`-0.5f`); case 3 `:257-258,:276,:279` (`-0.8f`/`-0.7f`); case 4
  `:292,:316-318,:326-328,:330-332` (`-0.6f`); case 8 `:445,:466-467`
  (α=3×`-0.5f`); case 9 `:481,:500-503` (`-0.5f`); case 10 `:516,:537,:545`
  (`-0.3f`).
- case 7 `:404-432` `finishScore mA=0.3,mB=-0.3; :430,:432` — EOS decides the
  equal-total ranking (title says so).
- D-C15 `:757,:783-787`; D-C16 `:802,:828-829`; D-C17 `:843,:869-870`;
  D-C18 `:888,:909-910`; D-C20 `:964,:990-991,:994-995` (`-0.5f`/`-0.4f`).

EOS term present but zero (pass if finish skipped): case 5 `:363-364`
(`+1.0f*0.0f`), case 6 `:398,:401` (`+0.0f`); case 14 `:740-743` only compares
two runs of the same impl. Oracle `tests/exhaustive_decoder.hpp:54-56` adds
`total + alpha*finish(rnn)` at accepting states only (dfs adds none, `:58-62`).
Cases 12/13 (`decoder_test.cpp:623,699`) compare to it, but their FakeScorer
has empty `finishScore` → finish=0 (`:75-78`), so they are numerically
EOS-blind; dropping decode's finish keeps them green.

engine/cli/unknown are structural, not EOS pins: `engine_test.cpp:22-23`
(rankings/scores never pinned; `:84-89` compares two engine instances),
`:168-206,:332-357` (counts/distinctness); `unknown_test.cpp:167-169,:379-389`
(finite/coverage/penalty), U-C8 `:429-462` only dict-only top-1 at 1e6 penalty;
`cli_test.cpp:267` only counts JSON `"score":`. None asserts EOS-influenced rank.

### (c) Gates that must stay green (no coupling)
`tests/score_compat_test.cpp:218-221` calls `fx.scorer.finish(state)` directly
vs stock `scores()->forPtr(eosPtr).at(1)`; no BeamDecoder (`grep`: none). The
linear gate `tests/linear_scorer_test.cpp:184-202` puts stock EOS as the last
`stockSteps` entry and compares `LinearScorer::scoreSequence` steps incl. EOS;
also no decode(). So decode() can skip `finish()` while both per-connection
score-fidelity gates stay green; only `Candidate.score`/rank changes.

### (d) design.md §10 clauses overridden
`/workspace/design.md:423` pseudocode `hyp.total_score += finish_score(hyp)`;
`:431` 「終端位置については EOS スコアを含めて順位付けする。」 (Design `:600`
also says conversion-end ≠ sentence-end and 「各変換操作の確定時に無条件で EOS を
入力しないこと」— consistent with the user's direction.)

## PROBLEM 3 — `２−３木者の記者` for input `きしゃのきしゃ`

### (a) Matched records (live)
`build/eternitype/eternitype --nbest 10 --json <<< きしゃのきしゃ` emits 10th
candidate `surface:"２−３木者の記者"`, `morphemes:["２−３木","者","の","記者"]`
(`probe_surface_stock_cli_run.log`). The prefix is ONE record, not `２−３木者`.
`ReadingIndex::exactSearch` counts (`probe_surface_run.log`): きしゃ **10**,
き **53**, しゃ **12**, の **17**; every record with surface hex is dumped.
Record: `id=1296876 entryPtrRaw=34905536 surface='２−３木'
hex=efbc92e28892efbc93e69ca8 reading='き' baseform='２−３木' pos=6[名詞]
subpos=1[普通名詞] conjType=0 conjForm=0` (exactSearch(き)). It covers the
first segment **き** of き+しゃ+の+きしゃ (者=しゃ id 286355, の id 12398,
記者=きしゃ id 1346768).

### (b) Genuine model record, not our binding
1. Raw jpp trie (`dic.entries().traversal().step`) on bytes
   `efbc92e28892efbc93e69ca8` → **status=0 (Ok)**, entry `ptr=34905536
   surf='２−３木' read='き'` — equals our `entryPtrRaw`. `step('２−３木者')`
   and `step('木者')` → status=2 (NoNode): log `== raw jpp trie step ==`.
   (Our enumerator uses the same trie guard, `morphemes.cpp:82-85`.)
2. Surface StringStorage: `surfacePtr=1719334`, a clean standalone coded
   string. Adjacent strings: `[1719330]蘆山 [1719331]いき巻けよ [1719332]着色
   [1719333]見殺し >>[1719334]２−３木 [1719335]へたっちゃ [1719336]主にん
   [1719337]よれよれじゃ`. Bytes decode to U+FF12 U+2212 U+FF13 U+6728; no
   fragment mixing (`probe_surface_run.log` `== surface string storage ==`).
3. Stock jumanpp (`build/eternitype/jpp/src/jumandic/jumanpp_v2`; the task's
   `build/stock/...` does not exist) on the literal surface:
   `２−３木 き ２−３木 名詞 6 普通名詞 1 * 0 * 0 "自動獲得:Wikipedia
   Wikipedia上位語:木構造"`; on `２−３木者の記者` it emits that + 者/しゃ +
   の/の + 記者/きしゃ (`probe_surface_stock_cli_run.log`). Our engine on
   input `き` also emits `２−３木` (5th of `--nbest 10`).

### (c) Verdict
**(1) Genuine jumandic record.** Verbatim features: surface `２−３木`, reading
`き`, baseform `２−３木`, pos 名詞 6, subpos 普通名詞 1, conjtype `*` 0,
conjform `*` 0, features `自動獲得:Wikipedia Wikipedia上位語:木構造`. It is an
auto-acquired Wikipedia lexicon entry whose surface contains fullwidth
digits/U+2212 but reading is `き` — dictionary-quality noise of the same class
as the stem-reading issue (not a verb stem; not a MorphemeDictionary binding
defect). Remedy is lead's call.
