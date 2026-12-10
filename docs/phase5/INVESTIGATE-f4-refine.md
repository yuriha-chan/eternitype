# INVESTIGATE — refining the F4 Latin-surface exclusion rule

Fact-finding only; no production/test/CMake/ledger code changed. Probe:
`docs/phase5/probes/probe_f4refine.cpp` → `probe_f4refine_run.log` (standalone,
`g++ -std=c++17 -O2 -ffast-math`, links `src/dictionary/morphemes.cpp` +
`src/util/normalize.cpp` + the jpp libs per the task recipe). Model
`third_party/jumanpp/model/jumandic.jppmdl`, **1,778,692 records**;
baseline `distinctReadings` reproduced at **1,151,411**.

The six verdicts (2026-12-10) are the acceptance target:

| label | surface:reading | verdict |
|---|---|---|
| ASEAN | `ASEAN:あせあん` | KEEP |
| NAFTA | `NAFTA:なふた` | KEEP |
| kHz | `ｋＨｚ:きろへるつ` | KEEP |
| S | `S:しょうわ` | EXCLUDE (no shorthand suggestion) |
| ELLE | `ＥＬＬＥ:エル` | EXCLUDE (no proper-noun styling) |
| akira | `ａｋｉｒａ:あきら` | EXCLUDE (no proper-noun styling) |

## 0. STOP condition hit: the akira record is absent

Exact `(surface='ａｋｉｒａ', reading='あきら')` match: **0 records**. There is
also no record with surface `ａｋｉｒａ` under any reading. Per the task's STOP
rule I did **not** substitute a record into the six-record table. The only
Latin-only records with reading `あきら` are lower/width variants:

| id | entryPtrRaw | surface | reading | pos/subpos | 自動獲得 | cand bits |
|---|---|---|---|---|---|---|
| 1345162 | 36866030 | `ＡＫＩＲＡ` | あきら | 名詞/人名 | **yes** | RF4b |
| 1396000 | 36873394 | `Ａｋｉｒａ` | あきら | 名詞/人名 | **yes** | RF4b |

(The probe's capped same-reading list printed 12 kanji/kana name records —
`あきら`, `旭`, `啓`, … — all non-Latin surfaces; none is F4.) The verdict table below marks the akira
column `akira*` and evaluates it on these two near-miss records. **Lead must
confirm whether `ＡＫＩＲＡ`/`Ａｋｉｒａ` are the cited records**; the exact
surface in the verdict list does not exist in this model.

## 1. The cited records (live rows)

`pos` and `subpos` are the resolved strings; `features` is the raw
`features` StringKVList contents. For the exact-match rows, `baseform ==
surface` and `conjtype`/`conjform` are empty.

| label | id | entryPtrRaw | surface | reading | pos/subpos | 自動獲得 | features |
|---|---|---|---|---|---|---|---|
| ASEAN | 1282373 | 705006 | `ASEAN` | あせあん | 名詞/組織名 | no | *(empty)* |
| NAFTA | 1288632 | 711970 | `NAFTA` | なふた | 名詞/組織名 | no | *(empty)* |
| kHz | 170000 | 43607358 | `ｋＨｚ` | きろへるつ | 接尾辞/名詞性名詞助数辞 | no | `準内容語` |
| S | 181127 | 4319586 | `S` | しょうわ | 名詞/固有名詞 | no | *(empty)* |
| ELLE (1) | 254741 | 38118984 | `ＥＬＬＥ` | エル | 名詞/地名 | **yes** | `自動獲得:Wikipedia Wikipedia上位語:ライフスタイルショップ Wikipediaリダイレクト:エル` |
| ELLE (2) | 254742 | 38119020 | `ＥＬＬＥ` | エル | 名詞/人名 | **yes** | `自動獲得:Wikipedia Wikipedia人名 Wikipedia名` |
| akira* | 1345162 | 36866030 | `ＡＫＩＲＡ` | あきら | 名詞/人名 | **yes** | `自動獲得` (marker present) |
| akira* | 1396000 | 36873394 | `Ａｋｉｒａ` | あきら | 名詞/人名 | **yes** | `自動獲得` (marker present) |

All six cited labels are Latin-only surfaces, i.e. all are inside current F4.

## 2. Does the reading's katakana form have its own record?

`katakanaForm` = hiragana→katakana (U+3041–3096 +0x60; `ー`/katakana/Latin
pass through); lookup = an exact dictionary **surface** match.

| label | reading | katakana form | own record? | record(s) |
|---|---|---|---|---|
| ASEAN | あせあん | アセアン | **FOUND** (1) | id 742839 名詞/普通名詞, reading アセアン |
| NAFTA | なふた | ナフタ | **NOT FOUND** (0) | — |
| kHz | きろへるつ | キロヘルツ | **FOUND** (1) | id 946420 名詞/普通名詞, reading キロヘルツ |
| S | しょうわ | ショウワ | **NOT FOUND** (0) | — |
| ELLE | エル | エル | **FOUND** (2) | id 103846 名詞/人名 (reading エル); id 103847 名詞/普通名詞 (reading える) |
| akira* | あきら | アキラ | **FOUND** (1) | id 291940 名詞/人名, reading あきら |

This discriminator is **not** the user's notion of "established": NAFTA is
KEEP but has no ナフタ record, while ELLE/akira are EXCLUDE but do have エル/
アキラ records. RF4d therefore inverts three verdicts (§4).

## 3. Aggregates over the 84,981 F4 records

- (a) `自動獲得` marker present: **84,703 / 84,981**.
- (b) kana-like reading **3,139** (marker **3,029**); non-kana reading
  **81,842** (marker **81,674**); empty 0.
- (c) pos/subpos for the kana-reading subset (all classes):
  `名詞/組織名` 1,400; `名詞/人名` 1,199; `名詞/普通名詞` 390;
  `名詞/地名` 76; `接尾辞/名詞性名詞助数辞` 68; `名詞/固有名詞` 6.
- (d) single-Latin-letter surface (1 cp): **132** (kana-reading **27**,
  marker **4**).
- (e) kana-reading F4 records **without** marker: **110**; of these 24 are
  single-letter (removed by RF4a), leaving **86** multi-letter keep-class
  records (unit acronyms `ｋＨｚ`/`ＭＢ`/`Ｈｚ`/`ＫＢ`/`ｋＷ`/`ｃｍ`/`ｈＰａ`/…,
  `ICOT`, `APEC`, `au`, `ASEAN`, `NAFTA`) — the useful class the refinement
  must preserve.

## 4. Candidate rules (all are subsets of F4)

Definitions: `S`=surface cps, `R`=reading cps, Latin-only = explicit
ASCII/fullwidth ranges (as F4); kana-like = FAMILY_KANA ∪ CHOON;
katakana-script = KATAKANA ∪ HANKAKU_KANA ∪ CHOON.

| rule | predicate |
|---|---|
| RF4a | `|S| == 1 && kanaLike(R)` |
| RF4b | has `自動獲得` key in the record's `features` StringKVList |
| RF4c | `R` entirely katakana-script (non-empty) |
| RF4d | `katakanaForm(R)` has no dictionary surface record |

### 4a. Verdict table (Y = excluded)

| rule | ASEAN | NAFTA | kHz | S | ELLE | akira* | verdicts satisfied |
|---|---|---|---|---|---|---|---|
| blanket F4 | Y | Y | Y | Y | Y | Y | none (all six excluded) |
| **RF4a** | . | . | . | **Y** | . | . | S only; fails ELLE, akira* |
| **RF4b** | . | . | . | . | **Y** | **Y** | ELLE+akira*; fails S |
| **RF4c** | . | . | . | . | **Y** | . | ELLE only; fails S, akira* |
| **RF4d** | . | **Y** | . | **Y** | . | . | fails NAFTA keep, ELLE, akira* |
| **RF4a∪b** | . | . | . | **Y** | **Y** | **Y** | **all six** |
| RF4a∪c | . | . | . | **Y** | **Y** | . | fails akira* |
| RF4a∪b∪c | . | . | . | **Y** | **Y** | **Y** | all six (= a∪b, see below) |

ELLE has two exact records (ids 254741/254742); **both** are flagged by RF4b
and RF4c, and neither by RF4a/RF4d.

### 4b. Counts, distinct readings, samples

| rule | flags | kana-reading flags | distinctReadings (removed) |
|---|---|---|---|
| RF4a | 27 | 27 | 1,151,411 (0) |
| RF4b | 84,703 | 3,029 | **1,068,848** (82,563) |
| RF4c | 2,117 | 2,117 | 1,150,742 (669) |
| RF4d | 1,172 | 1,068 | 1,150,399 (1,012) |
| RF4a∪b | **84,727** | 3,053 | **1,068,848** (82,563) |
| blanket F4 (doc) | 84,981 | 3,139 | 1,068,690 |

`RF4c ⊆ RF4b` on this model: the `b|c` union is exactly 84,703 (= b) and the
same 1,068,848 readings, so **c adds zero records/readings to b**. `RF4a` adds
24 records beyond b (3 of its 27 are already autogen). Under a∪b the F4
kana-reading class splits **flagged 3,053 / kept 86**; non-kana **flagged
81,674 / kept 168**.

Samples with kana readings (10 each; complete lists in the run log):

- **RF4a flagged**: `Ｋ:けるびん`, `Ｋ:ケイ`, `Ｒ:れいわ`, `Ｒ:アール`,
  `ａ:あーる`, `ｌ:りっとる`, `Ｖ:ぼると`, `Ａ:あんぺあ`, `S:しょうわ`,
  `ｔ:とん`.
  **unflagged**: `ｋＨｚ:きろへるつ`, `ＭＢ:めがばいと`, `ｂｙｔｅ:ばいと`,
  `Ｈｚ:へるつ`, `ＫＢ:きろばいと`, `ｋＷ:きろわっと`, `ＣＣ:しーしー`,
  `ｋｇ:きろぐらむ`, `ｃｍ:せんちめーとる`, `ｈＰａ:へくとぱすかる`.
- **RF4b flagged**: `Ｋ:ケイ`, `Ｒ:アール`, `Ｏ:オー`, `ＧＢ:じーびー`,
  `ＥＬＬＥ:エル` (×2), `ＮＳＵ:エヌエスウー` (×2), `ＪＵＮ:ジュン` (×2).
  **unflagged**: `Ｋ:けるびん`, `Ｒ:れいわ`, `ａ:あーる`, `ｋＨｚ:きろへるつ`,
  `ＭＢ:めがばいと`, `ｌ:りっとる`, `Ｖ:ぼると`, `Ａ:あんぺあ`, `S:しょうわ`,
  `ｂｙｔｅ:ばいと`.
- **RF4c flagged**: `Ｋ:ケイ`, `Ｒ:アール`, `Ｏ:オー`, `ＥＬＬＥ:エル` (×2),
  `ＮＳＵ:エヌエスウー` (×2), `ＪＵＮ:ジュン` (×2), `ＧＧ:ジージー`.
  **unflagged**: same list as RF4a unflagged.
- **RF4d flagged**: `Ｒ:れいわ`, `S:しょうわ`, `H:へいせい`, `Ｓ:しょうわ`,
  `ＣＣ:しーしー`, `R:れいわ`, `ｋｇ:きろぐらむ`, `Ｈ:へいせい`,
  `ＮＳＵ:エヌエスウー` (×2).
  **unflagged**: `Ｋ:けるびん`, `Ｋ:ケイ`, `Ｒ:アール`, `ａ:あーる`,
  `ｋＨｚ:きろへるつ`, `ＭＢ:めがばいと`, `ｌ:りっとる`, `Ｖ:ぼると`,
  `Ａ:あんぺあ`, `ｂｙｔｅ:ばいと`.

### 4c. Combination union counts (masks: 1=a, 2=b, 4=c, 8=d)

| mask | union | flags | akira* |
|---|---|---|---|
| 1 | a | 27 | keep |
| 2 | b | 84,703 | EXCL |
| 3 | a∪b | 84,727 | EXCL |
| 4 | c | 2,117 | keep |
| 5 | a∪c | 2,141 | keep |
| 6 | b∪c | 84,703 | EXCL |
| 7 | a∪b∪c | 84,727 | EXCL |
| 8 | d | 1,172 | keep |
| 9 | a∪d | 1,193 | keep |
| 10 | b∪d | 84,745 | EXCL |
| 11 | a∪b∪d | 84,763 | EXCL |
| 12 | c∪d | 2,554 | keep |
| 13 | a∪c∪d | 2,572 | keep |
| 14 | b∪c∪d | 84,745 | EXCL |
| 15 | all | 84,763 | EXCL |

Every mask containing `d` excludes NAFTA (KEEP); every mask lacking `a` keeps
S; every mask lacking `b` keeps ELLE and akira*. The only masks satisfying the
five exact verdicts plus the akira* near-miss are **3** and **7**, which are the
identical flag set (because c⊆b).

## 5. Gates, must-survive, distinct readings

- §17.4 + score_compat top-1 nodes: **37 nodes**, `RF4a_hits=0 RF4b_hits=0
  RF4c_hits=0 RF4d_hits=0 → GREEN`. (All node surfaces are kana/digit, so any
  F4-scoped rule is trivially empty here, as in the earlier gate probe.)
- Must-survive hits, all candidates **0**: single-kanji nouns 4,038;
  katakana-only surfaces 828,943; verb stems 20,268; adjective stems 8,730.
  `pos=名詞` (informational) hits: RF4a 9, RF4b 84,703, RF4c 2,117, RF4d 1,154
  — expected, since F4 spans every pos.
- Jukujikun `山毛欅:ぶな`, `飯匙倩:はぶ`, `蝦虎魚:はぜ`, `胡頽子:ぐみ`: all
  present and **0 hits** under every candidate.
- Distinct readings: see §4b. a∪b → **1,068,848** (blanket F4 → 1,068,690;
  a∪b keeps 158 more readings than blanket F4).

## 6. Judgment

**R-F4a ∪ R-F4b satisfies all six verdicts mechanically** (using `ＡＫＩＲＡ`/
`Ａｋｉｒａ` for the akira verdict, §0):

```
badReading(S, R) :=
      ( isLatinOnly(S) AND
        ( ( cpCount(S) == 1 AND kanaLike(R) )          // R-F4a
          OR hasAutogenFeature(record) ) )             // R-F4b
   OR base union R1k ∪ R2 ∪ R3
```

- **84,727 flags** (−254 vs blanket F4), distinctReadings **1,068,848**.
- R-F4a supplies the shorthand-symbol exclusion (S; 27 single-letter
  kana-reading records; also `Ｒ:れいわ`, `H:へいせい`-class era abbreviations).
- R-F4b supplies the proper-noun/transliteration exclusion (ELLE; the akira
  near-misses). It keeps the user's three KEEP records because they are
  hand-curated entries with **no** `自動獲得` marker, while ELLE and the akira
  records are Wikipedia imports. The operative separator is **provenance
  (hand entry vs auto-acquired)**, not "the reading has a katakana record":
  NAFTA and kHz are KEEP although ナフタ does not exist; ELLE/akira are
  EXCLUDE although エル/アキラ do exist.
- **R-F4c is redundant**: every RF4c flag is also RF4b on this model
  (c⊆b; 2,117 flags all autogen), so a∪c fails the akira verdict while adding
  nothing over a∪b.
- **R-F4d is rejected**: it excludes NAFTA (KEEP) and keeps ELLE/akira
  (EXCLUDE) — the opposite of three verdicts.

## 7. Residual risks and Stage-C implications

1. **Feature access breaks the "pure surface/reading" property.** Current F4
   can run inside `ReadingIndex::build(md)` because it needs only
   `MorphemeDictionary`. R-F4b needs the record's `features` kv-list, i.e. the
   raw `DictionaryHolder::entries().fillBuffer()` path used by the probe.
   `MorphemeDictionary` does not expose it. Stage C must either expose the
   marker on `Morpheme`/`MorphemeDictionary` (loader helper) or pass the
   `DictionaryHolder` into the filter. This is a design decision for Lead.
2. **Cache identity** still needs the `filterVersion`/framing bump described in
   `INVESTIGATE-badreading.md` §5(b); the predicate now also depends on the
   model's feature data, so the version must change whenever the marker rule
   changes.
3. **Refinement volume is small**: a∪b keeps only 254 of 84,981 F4 records
   (3,053 → 86 kana-reading kept). If the intent was a large reduction of the
   F4 collateral, RF4b does not provide it; it mostly re-labels blanket F4 as
   "F4 minus hand-curated Latin entries".
4. **Autogen collateral**: RF4b drops every autogen Latin-only entry, including
   some arguably useful ones (e.g. `ＧＢ:じーびー` 名詞/普通名詞 autogen; the
   hand entry `ＧＢ:ぎがばいと` 接尾辞 remains). This matches the m1424
   "remove Latin transliterations" directive but is broader than the three
   cited examples.
5. **RF4a collateral**: all 27 single-letter kana-reading records are removed,
   including unit suffixes (`Ｋ:けるびん`, `ｍ:めーとる`) and era
   abbreviations (`Ｒ:れいわ`, `H:へいせい`, `S:しょうわ`). The user only cited
   S; if single-letter units/eras must survive later, a narrower
   "shorthand/proper-noun" condition (e.g. 固有名詞) would be needed.
6. **akira verdict is not exactly reproduced** (§0). If Lead's cited record is
   a different shape (e.g. a Latin surface with hiragana reading and no
   `自動獲得` marker), RF4b would not exclude it and none of the four
   candidates satisfies all six; Lead should confirm before Stage C.
7. **Gate coverage**: the 37 gate nodes are all non-Latin, so all F4-scoped
   candidates are trivially 0. This confirms no regression, but it does not
   exercise the filtered-index path; re-run the Stage-C gate after the filter
   is implemented.
