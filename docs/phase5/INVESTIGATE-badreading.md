# INVESTIGATE — mechanical detection of wrong-reading dictionary records

Fact-finding only; no production/test/CMake/ledger code changed. Probes:
`probe_badreading.cpp`→`_run.log` (R1–R5 survey), `probe_badreading2.cpp`→
`probe_badreading2_run.log` (base union enumeration), `probe_badreading3.cpp`→
`probe_badreading3_run.log` (**extended union incl. F4: counts, samples, gate,
distinctReadings**), `probe_badreading_gate.cpp`→`_gate_run.log` (§17.4 gate check).
Build = task standalone recipe (links `src/dictionary/morphemes.cpp`; gate probe
also `reading_index.cpp`, `normalize.cpp`). Model `jumanpp/model/jumandic.jppmdl`.
## 0. Field-shape finding (spec STOP condition 1 hit)

This model has **no `comment` field**. `fields()` = `surface, pos, subpos,
conjform, conjtype, baseform, reading, __autogen_int_flags_9, features, canonic`.
`自動獲得` is a `features` **StringKVList** key (field `idxInEntry=-2` → data
index `~(-2)=1`, e.g. `自動獲得:Wikipedia`). R4 was re-shaped to "features kv-list
has key `自動獲得`", not a comment regex. R1–R3/R5 are independent; survey continued.
## 1. Target (live, reproduced)

`id=1296876 entryPtrRaw=34905536 surface='２−３木'` (U+FF12 U+2212 U+FF13 U+6728),
`reading='き'`, baseform same, `名詞/普通名詞`, `features=自動獲得:Wikipedia
Wikipedia上位語:木構造`. `|S|=4 |R|=1 kanji=1 scriptRuns=2`. Returned by
`exactSearch(き)` (53 candidates); not a binding artifact (`INVESTIGATE-eos-stem.md` §3).
## 2. Rule definitions (as measured)

`S`=surface cps, `R`=reading cps. `kanji`=`getCodeType & FAMILY_KANJI`; kana =
`FAMILY_KANA|CHOON`. `scriptRuns(S)` = # maximal same-category non-kana runs:
KANJI / {FIGURE,KANJI_FIGURE,FIGURE_DIGIT,SYMBOL,PERIOD,MIDDLE_DOT,SLASH,COLON} /
ALPH; kana breaks a run (`２−３木`→2, `従兄弟`→1, `山毛欅`→1).

- **R1k**: `kanji>0 && |S|>=2 && |R|<=1`.
- **R2**: `kanji>0 && |R| < scriptRuns(S)` (every non-kana run contributes ≥1 kana).
- **R3**: exactly one kanji in S, every other S cp non-kana, and `(kanji,reading)`
  is a `(surface,reading)` pair of some single-kanji record (strict *global*
  uniqueness would miss き, shared by many single-kanji records).
- **F4** (lead-pinned, user directive m1424, 2026-12-10): the raw surface consists
  **entirely of Latin letters** — ASCII `A-Z a-z` AND fullwidth `Ａ-Ｚ ａ-ｚ` —
  regardless of reading. Digits (0-9/０-９), kana, and mixed alpha+kanji surfaces
  are not F4 (`Ｚ薬` is already R3). Implement with explicit ranges, **not**
  jumanpp `ALPH` (ALPH also covers Greek/Cyrillic/U+00BF-0100: 86,495 alpha-only
  records vs 84,981 F4).
- **Recommended extended union = R1k ∪ R2 ∪ R3 ∪ F4** (user directive 2026-12-10)
  = **84,989 flags**. Base union R1k∪R2∪R3 = 8 (directive: also exclude the R3
  auto-decorate/auto-alphabet proper-noun class; jukujikun preserved).
- Rejected: R1 (also hits non-kanji Latin, e.g. Ｐｉ:ぴ/Ｔｈｅ．．．:ザ), R2b
  (literal kanji-character count; flags legit jukujikun), R4 (autogen ratio;
  710 flags, mostly legit transliterations), R5 (288,617; vacuous).
## 3. Rule table (live scan, 1,778,692 records)

| rule | flagged | ２−３木 | sample flags (surface:reading) | false positives |
|---|---|---|---|---|
| R1 | 5 | Y | 豆油:ご, Ｐｉ:ぴ, 目翳:ひ, ２−３木:き, Ｔｈｅ．．．:ザ | none inspected (§4) |
| R1k | 3 | Y | 豆油:ご, 目翳:ひ, ２−３木:き | none |
| R2 | 3 | Y | ２−３木:き, 桜（もも）ｍｉｎｔ’ｓ:ももミンツ, 輝−Ａｋｉｒａ−:アキラ | none |
| R2b | 13 | Y | R1k/R2 hits + 御柱祭:さい, 徳南線:せん, 田手氏:たで | **4+ legit jukujikun** |
| R3 | 4 | Y | 凛！:りん, ２−３木:き, 操−ｍｉｓａｏ:みさお, Ｚ薬:やく | 凛！ stylistic (user-directed) |
| R4a/b/c | 5/710/21 | Y | ＥＬＬＥ:エル, ＮＡＴＳＵＭＥＮ:ナツメン … | **hundreds legit** (R4b) |
| R5 | 288,617 | N | とれ:とれ (verb 命令形) … | unusable (all stems/katakana) |
| **F4** (new) | **84,981** | N (base handles) | see §4a (Latin-only surfaces) | intended removal (user) |
| **R1k∪R2∪R3** | **8** | **Y** | full list in §4 | **none legitimate** |
| **+F4 = extended** | **84,989** | **Y** | 8 + 84,981, disjoint | **none legitimate** |
## 4. Recommended predicate and complete flagged set

```
badReading(S, R) :=
      isLatinOnly(S)                                   // F4: all cps ASCII/fullwidth letters
  OR (   kanjiCount(S) > 0 AND cpCount(S) >= 2
     AND (   cpCount(R) <= 1                           // R1k
          OR cpCount(R) < scriptRuns(S)                // R2
          OR isSingleKanjiPair(coKanji(S), R) ) )      // R3: exactly 1 kanji in S,
                                                       // all other S cps non-kana
```
`scriptRuns`/classes as §2 via `chars::getCodeType`; F4 uses explicit ranges
(`0x41-0x5A,0x61-0x7A,0xFF21-0xFF3A,0xFF41-0xFF5A`). Pure surface/reading data
(no features/comment access), so it can run inside `ReadingIndex::build` (has
`MorphemeDictionary`) or a loader helper.
**Base union 8 / 1,778,692** (complete enumeration, `probe_badreading2_run.log`;
extended total = 8 + 84,981 F4 = **84,989**):

| id | entryPtr | surface | reading | pos/subpos | kv features | rule |
|---|---|---|---|---|---|---|
| 257808 | 63167534 | 豆油 | ご | 名詞/普通名詞 | 自動獲得:EN_Wiktionary | R1k |
| 1253998 | 28949036 | 凛！ | りん | 名詞/普通名詞 | 自動獲得:Wikipedia | R3 |
| 1286181 | 63055734 | 目翳 | ひ | 名詞/普通名詞 | 自動獲得:EN_Wiktionary | R1k |
| 1296876 | 34905536 | ２−３木 | き | 名詞/普通名詞 | 自動獲得:Wikipedia | R1k+R2+R3 |
| 1307278 | 40985644 | 桜（もも）ｍｉｎｔ’ｓ | ももミンツ | 名詞/組織名 | 自動獲得:Wikipedia | R2 |
| 1367890 | 39181048 | 操−ｍｉｓａｏ | みさお | 名詞/人名 | 自動獲得:Wikipedia | R3 |
| 1388246 | 29912136 | Ｚ薬 | やく | 名詞/普通名詞 | 自動獲得:Wikipedia | R3 |
| 1395292 | 39941566 | 輝−Ａｋｉｒａ− | アキラ | 名詞/人名 | 自動獲得:Wikipedia | R2 |

All 8 are `pos=名詞`, all autogen, and all are partial readings (reading covers
only a fragment / decoration-omitting) — **no legitimate record among them**.
The only record a reviewer might defend is `凛！:りん` (name + decoration); the
user directive explicitly targets that decorate-name class, so it is
intentionally excluded. **Jukujikun
preservation verification:** `山毛欅:ぶな`, `飯匙倩:はぶ`, `蝦虎魚:はぜ`,
`胡頽子:ぐみ` are all present and **flagged=0** (`probe_badreading2_run.log`).
Flagged records whose `|R| < kanjiCount` (jukujikun-shaped, for lead review):
**豆油:ご** (|S|2 |R|1 kanji2) and **目翳:ひ** (|S|2 |R|1 kanji2) — neither is
legitimate jukujikun (豆油=まめあぶら/とうゆ; 目翳=めかげ/もくえい; ご/ひ are
fragment readings, not readings of the compounds).
| must-survive class | total | extended-union hits |
|---|---|---|
| single-kanji noun (kanji surface, pos 名詞) | 4,038 | 0 |
| katakana-only surface | 828,943 | 0 |
| alpha-only surface (ALPH class) | 86,495 | 84,981 F4 (intended); 1,514 Greek/Cyrillic etc. remain |
| verb stems (pos=動詞, cf=語幹) | 20,268 | 0 |
| adjective stems (pos=形容詞, cf=語幹) | 8,730 | 0 |

Base 8 are all `pos=名詞`; F4 intentionally spans every pos with a Latin-only
surface. Conjugated verb/adjective stems are 0-hit (their surfaces are kanji).
`木:き`, `東京大学:とうきょうだいがく`, all four jukujikun pass by construction.

## 4a. F4 — Latin-only surfaces (extended-union component)

**Provenance:** user directive m1424 (2026-12-10), verbatim: "Ｐｉ:ぴ,
ＥＬＬＥ:エル-class Latin transliterations - there's no benefit for conversion
engine. remove." **Lead-pinned rule:** surface consists entirely of Latin letters
(ASCII + fullwidth), reading irrelevant; digits, kana, and mixed alpha+kanji are
excluded. **Count: 84,981** (`probe_badreading3_run.log`).

Reading-class breakdown: **kana-like reading 3,139**; **contains ≥1 non-kana
codepoint 81,842**; empty 0. Non-kana readings are mostly reading==surface
(`ＴｏＴ:ＴｏＴ`, `Ｋ:Ｋ`, `Ｒ:Ｒ`, `ToT:ToT`, `uxu:uxu`, `UxU:UxU`, `orz:orz`,
`Ｇ:Ｇ`). Kana-reading examples show real transliterations (`S:しょうわ`,
`ASEAN:あせあん`, `NAFTA:なふた`, `WOWOW:わうわう`, `ｋＨｚ:きろへるつ`).

Samples across script/length buckets (`surface:reading`): `Ｋ:Ｋ`, `ＴｏＴ:ＴｏＴ`,
`ＩＭＡＧＩＣＡ:ＩＭＡＧＩＣＡ`, `S:しょうわ`, `ASEAN:あせあん`, `Ｋ:けるびん`,
`ＰＲＯＦＥＥＬ:ＰＲＯＦＥＥＬ`, `NAFTA:なふた`, `Ｋ:ケイ`, `ｋＨｚ:きろへるつ`,
`ＯＮＷＡＲＤ:ＯＮＷＡＲＤ`, `H:へいせい`, `UxU:UxU`, `WOWOW:わうわう`,
`Ｒ:れいわ`, `ｋＨｚ:ｋＨｚ`. (1-letter and 5+-letter, half- and full-width present.)

**Verification:** previous 8 union flags still flagged (disjoint from F4); the 4
jukujikun still `flagged=0`; single-kanji noun / katakana-only / verb-stem /
adjective-stem hits all 0; gate check below `f4_nodes=0`. **New
distinctReadings:** baseline 1,151,411; after base 8 → **1,151,410**; after
extended union → **1,068,690** (82,721 readings removed, of which **82,669**
have their sole record F4-flagged).
## 5. Disposition analysis (Stage C)

### (a) §17.4 / score_compat gate nodes are unaffected

`probe_badreading3_run.log` walks the stock top-1 path for the 7 §17.4 inputs
plus score_compat cases 9–12 (37 nodes): **`f4_nodes=0` → GREEN**; the separate
`probe_badreading_gate_run.log` confirms no node is in the base union
(`node_flag=0`). For `てすとようみとうろくご` the `ご` span's top-1 node is
**碁/ご (id 9338)**; flagged `豆油:ご` is only a printed `@` alternate.
`exactSearch` after removing flagged ids still yields ≥1 candidate for every
dictionary node, so the §17.2 `REQUIRE(found==1)` raw-row match stays green
under either disposition.

### (b) exclude-from-ReadingIndex vs S_local penalty

- **Exclude from `ReadingIndex`** (root fix, natural for F4's "remove"): pool
  −84,989; `distinctReadings` **1,151,411 → 1,068,690** (82,721 readings
  removed; 82,669 had F4 as their sole record; only `ももミンツ` is unique among
  the base 8); `totalEntries` changes if recomputed. Unit-3 metric/exactSearch
  count gates need updating. **Cache identity must change:**
  `ReadingIndexIdentity` = `{normalizationVersion, modelFileSize, modelMtimeSec,
  jumanppVersion, parts[{kind,comment,dataSize,blobCount}]}` (IMPLPLAN-4
  §2.2/§4.2; `include/eternitype/reading_index_cache.h:41-47`). None depends on
  index contents, so a filtered index is identity-compatible with an old cache
  and stale caches would resurrect all 84,989 records. Fix: bump cache framing
  `formatVersion` (currently `1`; `reading_index_cache.cpp:125` write, `:197`
  check) **or** add an explicit filter/index-content version to
  `ReadingIndexIdentity` (header + `operator==` + serialization + C1/C2 tests).
  The Stage-C procedure should carry a `filterVersion` constant (increment when
  the predicate/flags change), not rely on model metadata alone.
- **S_local penalty** (keep index): per-morpheme penalty in
  `ProductionScorer::localScoreFor` (same seam as IMPLPLAN-16 Stage B stems),
  keyed by the predicate. No cache identity change; `score_compat`/linear gates
  untouched (they use `RnnScorer`). But records still generate candidates; only
  a large penalty removes them at high `nbest` (２−３木 rank 5 for き), and F4 is
  a blunt "remove", so exclusion is the better fit. Tests asserting
  dictionary-only `local_score==0.0f` (U-C10/U-C12) must avoid flagged ids.

### (c) score_compat node-matching risk if a gated node's reading were filtered

The gate matches by `exactSearch(normalize(reading))` + raw feature-row equality
and asserts `found==1`; filtering a gated node would make `found=0` → RED.
Verified **not** the case for all 11 probed inputs (37 nodes), so neither
disposition breaks it today. Re-run `probe_badreading3` before any expanded
predicate.
## 6. Open questions

1. Stage-C needs a `filterVersion` (or formatVersion bump) in the cache identity;
   confirm where it lives (`ReadingIndexIdentity` vs framing) before coding.
2. `豆油:ご` / `目翳:ひ` are the only **non-F4** flagged records with
   `|R| < kanjiCount` (jukujikun-shaped); lead should confirm they are wrong
   (fragment readings), not legitimate jukujikun.
3. F4 uses explicit Latin ranges, so 1,514 `ALPH`-class surfaces (Greek/Cyrillic/
   U+00BF-0100) are **not** flagged. Is that the intended boundary of "Latin"?
4. Future bracket decorations (`（株）:かぶ`-class): R2 would flag; is omitting
   brackets from a reading legitimate? Not present in this model.
5. If S_local is chosen instead: penalty magnitude / must the record be unable
   to win even at high nbest (exclusion is decisive, and F4 is a "remove").
