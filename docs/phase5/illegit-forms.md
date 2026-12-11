# Closed-set illegit conjugation table — top-100 lexemes

Read-only measurement. Probe: `docs/phase5/probes/probe_illegit_table.cpp`.
Run log: `docs/phase5/probes/probe_illegit_table_run.log`.

Model: `third_party/jumanpp/model/jumandic.jppmdl` (top-100 set recomputed with the `INVESTIGATE-top100.md` carrier/RNN definition).

## 0. Conventions

- Closed set: the 100 lexemes of `INVESTIGATE-top100.md` §2, keyed by `(baseform, pos, subpos)`. Every `MorphemeDictionary` record of each lexeme is enumerated in enumeration order; record ids are dictionary enumeration ids.
- Verdicts: `discouraged` = colloquial, mild penalty; `suppressed` = literary (文語), substantial penalty; `illegit` = pattern-level prohibition. A cell without a listed row is legit.
- A row verdict is the default; each licence entry overrides the verdict only for that following bigram.
- `id -1` rows are the bound-lexeme host restriction rows (rule `host_restriction`); they are not dictionary records and are excluded from the record counts.
- S1 (`語幹`, conjForm id 1) shares a surface with a non-語幹 cell (`未然形`, any `連用形`, `基本形`); such a stem is legit under `stem_shared_surface`.
- S2 (`文語` cells) matches any conjForm name carrying `文語`, including POS-specific spellings (`ダ列文語基本形`, `ダ列文語連体形`, `ダ列文語条件形`, `文語条件形`, `文語音便条件形`).
- S3 (`エ基本形`) is `discouraged`; S4 is legit.

## 1. Counts

| count | value |
|---|---:|
| lexemes | 100 |
| records (dictionary rows) | 2488 |
| legit | 2217 |
| discouraged | 18 |
| suppressed | 182 |
| illegit | 71 |
| unresolved_hosts | 0 |

### 1.1 Unresolved host lexemes

Bound lexemes (接尾辞 / 助動詞 / 判定詞) with no lead-table host class:

None — all 29 bound lexemes have a lead-table host class.

### 1.2 Crossed checks

**Total records.** `INVESTIGATE-top100.md` §7 reports only corpus-wide lexeme totals; it does not state a top-100 record total. The available crossed source is the per-lexeme `records` column of §2.

| source | total |
|---|---:|
| §2 `records` column sum | 2488 |
| probe JSON `counts.records` | 2488 |
| match | YES |

**Per-verdict record counts.**

| verdict | count |
|---|---:|
| legit | 2217 |
| discouraged | 18 |
| suppressed | 182 |
| illegit | 71 |
| **sum** | **2488** |
| `counts.records` | 2488 |
| match | YES |

Section 7 text for reference:

> - Lexemes ranked in total: **28,972**.
> - Skipped for lack of a 基本形 record: **0**.
> - Ambiguous lexemes with multiple 基本形 records: **154**.
> - Not conjugatable lexemes: **1,049,875**.
> - Lexeme groups in total: **1,078,847**.
> 
> Ranked **28,972** lexemes in total; **0** were skipped for lack of a 基本形 record.

### 1.3 語幹 rows shared with an inflecting cell

Rows with rule `stem_shared_surface` (legit, no penalty):

| rank | lexeme | surface | record id |
|---:|---|---|---:|
| 1 | れる | れ | 57666 |
| 7 | られる | られ | 63271 |
| 8 | いる | い | 58 |
| 12 | みる | み | 807 |
| 17 | できる | でき | 15364 |
| 19 | 見る | 見 | 106460 |
| 20 | 遅れる | 遅れ | 138970 |
| 23 | させる | させ | 817 |
| 24 | 教える | 教え | 153477 |
| 29 | すぎる | すぎ | 9926 |
| 33 | 起きる | 起き | 109932 |
| 34 | 生まれる | 生まれ | 121550 |
| 39 | 出る | 出 | 83269 |
| 43 | 過ぎる | 過ぎ | 56103 |
| 48 | 出来る | 出来 | 145148 |
| 50 | 考える | 考え | 111125 |
| 53 | くれる | くれ | 752 |
| 58 | もらえる | もらえ | 16632 |
| 68 | まい | まい | 10207 |
| 75 | いる | い | 69 |
| 75 | いる | い | 70 |
| 78 | 見える | 見え | 111846 |
| 80 | 消える | 消え | 113868 |
| 81 | 求める | 求め | 112246 |

Total: **24** rows.

## 2. Per-lexeme rows

Only non-legit rows are listed. All other records of the lexeme are legit and are omitted.

### Rank 1 — れる (接尾辞 / 動詞性接尾辞)

- conjType: `1/母音動詞`; records: **18**; host_classes: 未然形 of 子音動詞, サ変未然形.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 251428 | れよ | 文語命令形 | suppressed | — | bungo |
| -1 | れる | (host) | illegit | — | host_restriction |

### Rank 2 — たい (接尾辞 / 形容詞性述語接尾辞)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: 連用形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 8566 | た | 語幹 | illegit | — | stem |
| 17558 | たき | 文語連体形 | suppressed | — | bungo |
| 55255 | たかれ | 文語命令形 | suppressed | — | bungo |
| 61122 | たし | 文語基本形 | suppressed | — | bungo |
| 89205 | たから | 文語未然形 | suppressed | — | bungo |
| 144790 | たう | 文語連用形 | suppressed | — | bungo |
| 1376394 | てえ | エ基本形 | discouraged | — | e_kihon |
| -1 | たい | (host) | illegit | — | host_restriction |

### Rank 3 — ない (接尾辞 / 形容詞性述語接尾辞)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: 未然形 of any verb, 形容詞連用形.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 8995 | な | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `かろ`=legit, `かっ`=legit | stem_nai |
| 16296 | なう | 文語連用形 | illegit | `て`=suppressed | bungo_nai_renyou |
| 23172 | なし | 文語基本形 | suppressed | — | bungo |
| 24660 | なき | 文語連体形 | suppressed | — | bungo |
| 55884 | なかれ | 文語命令形 | suppressed | — | bungo |
| 56175 | ねえ | エ基本形 | discouraged | — | e_kihon |
| 92334 | なから | 文語未然形 | suppressed | — | bungo |
| -1 | ない | (host) | illegit | — | host_restriction |

### Rank 4 — ある (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 15262 | あ | 語幹 | illegit | — | stem |

### Rank 5 — す (接尾辞 / 動詞性接尾辞)

- conjType: `5/子音動詞サ行`; records: **16**; host_classes: 連用形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| -1 | す | (host) | illegit | — | host_restriction |

### Rank 6 — ます (接尾辞 / 動詞性接尾辞)

- conjType: `31/動詞性接尾辞ます型`; records: **9**; host_classes: 連用形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| -1 | ます | (host) | illegit | — | host_restriction |

### Rank 7 — られる (接尾辞 / 動詞性接尾辞)

- conjType: `1/母音動詞`; records: **18**; host_classes: 未然形 of 母音動詞, カ変未然形, サ変未然形.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 269226 | られよ | 文語命令形 | suppressed | — | bungo |
| -1 | られる | (host) | illegit | — | host_restriction |

### Rank 8 — いる (接尾辞 / 動詞性接尾辞)

- conjType: `1/母音動詞`; records: **18**; host_classes: テ形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 17310 | いよ | 文語命令形 | suppressed | — | bungo |
| -1 | いる | (host) | illegit | — | host_restriction |

### Rank 9 — ない (形容詞 / —)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 8998 | な | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 16297 | なう | 文語連用形 | suppressed | — | bungo |
| 23173 | なし | 文語基本形 | suppressed | — | bungo |
| 24661 | なき | 文語連体形 | suppressed | — | bungo |
| 55886 | なかれ | 文語命令形 | suppressed | — | bungo |
| 56176 | ねえ | エ基本形 | discouraged | — | e_kihon |
| 92335 | なから | 文語未然形 | suppressed | — | bungo |

### Rank 10 — やすい (接尾辞 / 形容詞性述語接尾辞)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: 連用形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 25712 | やすし | 文語基本形 | suppressed | — | bungo |
| 38919 | やす | 語幹 | illegit | — | stem |
| 41467 | やすかれ | 文語命令形 | suppressed | — | bungo |
| 75654 | やすう | 文語連用形 | suppressed | — | bungo |
| 75754 | やすき | 文語連体形 | suppressed | — | bungo |
| 77350 | やすから | 文語未然形 | suppressed | — | bungo |
| 78725 | やせえ | エ基本形 | discouraged | — | e_kihon |
| -1 | やすい | (host) | illegit | — | host_restriction |

### Rank 11 — べし (助動詞 / —)

- conjType: `30/助動詞く型`; records: **5**; host_classes: 終止形 of any verb, 形容詞基本形.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 51959 | べ | 語幹 | illegit | — | stem |
| 64780 | べき | 文語連体形 | suppressed | — | bungo |
| 1374783 | べから | 文語未然形 | suppressed | — | bungo |
| -1 | べし | (host) | illegit | — | host_restriction |

### Rank 12 — みる (接尾辞 / 動詞性接尾辞)

- conjType: `1/母音動詞`; records: **18**; host_classes: 連用形テ形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 16178 | みよ | 文語命令形 | suppressed | — | bungo |
| -1 | みる | (host) | illegit | — | host_restriction |

### Rank 13 — 多い (形容詞 / —)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1154016 | 多 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 1279069 | 多かれ | 文語命令形 | suppressed | — | bungo |
| 1411173 | 多し | 文語基本形 | suppressed | — | bungo |
| 1485389 | 多う | 文語連用形 | suppressed | — | bungo |
| 1618857 | 多から | 文語未然形 | suppressed | — | bungo |
| 1728640 | 多き | 文語連体形 | suppressed | — | bungo |
| 1747672 | 多え | エ基本形 | discouraged | — | e_kihon |

### Rank 14 — のだ (助動詞 / —)

- conjType: `21/ナ形容詞`; records: **49**; host_classes: 連体形 of any verb/adjective, noun.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 12396 | の | 語幹 | illegit | — | stem |
| 1297343 | のなれば | ダ列文語条件形 | suppressed | — | bungo |
| 1300562 | のなる | ダ列文語連体形 | suppressed | — | bungo |
| 1383105 | のなり | ダ列文語基本形 | suppressed | — | bungo |
| -1 | のだ | (host) | illegit | — | host_restriction |

### Rank 15 — 強い (形容詞 / —)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 92673 | 強 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 1295032 | 強かれ | 文語命令形 | suppressed | — | bungo |
| 1497925 | 強う | 文語連用形 | suppressed | — | bungo |
| 1516128 | 強し | 文語基本形 | suppressed | — | bungo |
| 1544815 | 強え | エ基本形 | discouraged | — | e_kihon |
| 1586230 | 強き | 文語連体形 | suppressed | — | bungo |
| 1748053 | 強から | 文語未然形 | suppressed | — | bungo |

### Rank 16 — いく (接尾辞 / 動詞性接尾辞)

- conjType: `3/子音動詞カ行促音便形`; records: **17**; host_classes: テ形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 57 | い | 語幹 | illegit | — | stem |
| -1 | いく | (host) | illegit | — | host_restriction |

### Rank 17 — できる (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 68880 | できよ | 文語命令形 | suppressed | — | bungo |

### Rank 18 — 大きい (形容詞 / —)

- conjType: `20/イ形容詞イ段特殊`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1339616 | 大きかれ | 文語命令形 | suppressed | — | bungo |
| 1427476 | 大き | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 1554973 | 大きき | 文語連体形 | suppressed | — | bungo |
| 1610305 | 大けえ | エ基本形 | discouraged | — | e_kihon |
| 1623162 | 大きゅう | 文語連用形 | suppressed | — | bungo |
| 1672470 | 大きし | 文語基本形 | suppressed | — | bungo |
| 1725783 | 大きから | 文語未然形 | suppressed | — | bungo |

### Rank 19 — 見る (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1361187 | 見よ | 文語命令形 | suppressed | — | bungo |

### Rank 20 — 遅れる (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1264073 | 遅れよ | 文語命令形 | suppressed | — | bungo |

### Rank 21 — しまう (接尾辞 / 動詞性接尾辞)

- conjType: `12/子音動詞ワ行`; records: **16**; host_classes: 連用形テ形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 14687 | しま | 語幹 | illegit | — | stem |
| -1 | しまう | (host) | illegit | — | host_restriction |

### Rank 22 — いい (形容詞 / —)

- conjType: `19/イ形容詞イ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 65 | い | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 66 | い | 文語基本形 | suppressed | — | bungo |
| 1684 | いき | 文語連体形 | suppressed | — | bungo |
| 13721 | いかれ | 文語命令形 | suppressed | — | bungo |
| 58473 | ええ | エ基本形 | discouraged | — | e_kihon |
| 232110 | いから | 文語未然形 | suppressed | — | bungo |
| 1322602 | いゅう | 文語連用形 | suppressed | — | bungo |

### Rank 23 — させる (接尾辞 / 動詞性接尾辞)

- conjType: `1/母音動詞`; records: **18**; host_classes: 未然形 of 母音動詞, サ変未然形.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 16759 | させよ | 文語命令形 | suppressed | — | bungo |
| -1 | させる | (host) | illegit | — | host_restriction |

### Rank 24 — 教える (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1290936 | 教えよ | 文語命令形 | suppressed | — | bungo |

### Rank 25 — 変わる (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1432844 | 変わ | 語幹 | illegit | — | stem |

### Rank 26 — ようだ (助動詞 / —)

- conjType: `21/ナ形容詞`; records: **49**; host_classes: 基本形 of any verb/adjective, noun.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 885 | よう | 語幹 | illegit | — | stem |
| 536623 | ようなる | ダ列文語連体形 | suppressed | — | bungo |
| 906539 | ようなれば | ダ列文語条件形 | suppressed | — | bungo |
| 1196591 | ようなり | ダ列文語基本形 | suppressed | — | bungo |
| -1 | ようだ | (host) | illegit | — | host_restriction |

### Rank 27 — あまりだ (形容詞 / —)

- conjType: `21/ナ形容詞`; records: **49**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 18629 | あまり | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 646531 | あまりなり | ダ列文語基本形 | suppressed | — | bungo |
| 751705 | あまりなれば | ダ列文語条件形 | suppressed | — | bungo |
| 1053289 | あまりなる | ダ列文語連体形 | suppressed | — | bungo |

### Rank 28 — 違う (動詞 / —)

- conjType: `12/子音動詞ワ行`; records: **16**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 195041 | 違 | 語幹 | illegit | — | stem |

### Rank 29 — すぎる (接尾辞 / 動詞性接尾辞)

- conjType: `1/母音動詞`; records: **18**; host_classes: 連用形 of any verb, 形容詞語幹, ナ形容詞語幹.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 59160 | すぎよ | 文語命令形 | suppressed | — | bungo |
| -1 | すぎる | (host) | illegit | — | host_restriction |

### Rank 30 — つく (動詞 / —)

- conjType: `2/子音動詞カ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 2518 | つ | 語幹 | illegit | — | stem |

### Rank 31 — 決まる (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1687559 | 決ま | 語幹 | illegit | — | stem |

### Rank 32 — 振り返る (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 599190 | 振り返 | 語幹 | illegit | — | stem |

### Rank 33 — 起きる (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1331964 | 起きよ | 文語命令形 | suppressed | — | bungo |

### Rank 34 — 生まれる (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1319261 | 生まれよ | 文語命令形 | suppressed | — | bungo |

### Rank 35 — 同じだ (形容詞 / —)

- conjType: `23/ナ形容詞特殊`; records: **51**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1313314 | 同じ | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1456715 | 同じなり | ダ列文語基本形 | suppressed | — | bungo |
| 1502295 | 同じなる | ダ列文語連体形 | suppressed | — | bungo |
| 1563968 | 同じなれば | ダ列文語条件形 | suppressed | — | bungo |

### Rank 36 — 示す (動詞 / —)

- conjType: `5/子音動詞サ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 286538 | 示 | 語幹 | illegit | — | stem |

### Rank 37 — 目立つ (動詞 / —)

- conjType: `6/子音動詞タ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 713892 | 目立 | 語幹 | illegit | — | stem |

### Rank 38 — 好きだ (形容詞 / —)

- conjType: `21/ナ形容詞`; records: **49**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 149123 | 好き | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1424754 | 好きなり | ダ列文語基本形 | suppressed | — | bungo |
| 1529762 | 好きなれば | ダ列文語条件形 | suppressed | — | bungo |
| 1661677 | 好きなる | ダ列文語連体形 | suppressed | — | bungo |

### Rank 39 — 出る (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1376810 | 出よ | 文語命令形 | suppressed | — | bungo |

### Rank 40 — よい (形容詞 / —)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 890 | よう | 文語連用形 | suppressed | — | bungo |
| 1473 | よ | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 17910 | よし | 文語基本形 | suppressed | — | bungo |
| 58475 | ええ | エ基本形 | discouraged | — | e_kihon |
| 60413 | よかれ | 文語命令形 | suppressed | — | bungo |
| 66563 | よき | 文語連体形 | suppressed | — | bungo |
| 145326 | よから | 文語未然形 | suppressed | — | bungo |

### Rank 41 — おる (接尾辞 / 動詞性接尾辞)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: テ形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 4393 | お | 語幹 | illegit | — | stem |
| -1 | おる | (host) | illegit | — | host_restriction |

### Rank 42 — 必要だ (形容詞 / —)

- conjType: `22/ナノ形容詞`; records: **50**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1471609 | 必要 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1497311 | 必要なる | ダ列文語連体形 | suppressed | — | bungo |
| 1573891 | 必要なり | ダ列文語基本形 | suppressed | — | bungo |
| 1770843 | 必要なれば | ダ列文語条件形 | suppressed | — | bungo |

### Rank 43 — 過ぎる (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 253102 | 過ぎよ | 文語命令形 | suppressed | — | bungo |

### Rank 44 — 主だ (形容詞 / —)

- conjType: `21/ナ形容詞`; records: **49**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 80918 | 主 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1449074 | 主なる | ダ列文語連体形 | suppressed | — | bungo |
| 1467513 | 主なれば | ダ列文語条件形 | suppressed | — | bungo |
| 1680783 | 主なり | ダ列文語基本形 | suppressed | — | bungo |

### Rank 45 — ぬ (助動詞 / —)

- conjType: `27/助動詞ぬ型`; records: **16**; host_classes: 未然形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 17543 | ざる | 文語連体形 | suppressed | — | bungo |
| 283399 | ざれば | 文語条件形 | suppressed | — | bungo |
| 1404208 | ずんば | 文語音便条件形 | suppressed | — | bungo |
| -1 | ぬ | (host) | illegit | — | host_restriction |

### Rank 46 — 重い (形容詞 / —)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 364878 | 重き | 文語連体形 | suppressed | — | bungo |
| 708605 | 重 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 1197415 | 重し | 文語基本形 | suppressed | — | bungo |
| 1243521 | 重かれ | 文語命令形 | suppressed | — | bungo |
| 1450270 | 重え | エ基本形 | discouraged | — | e_kihon |
| 1531286 | 重う | 文語連用形 | suppressed | — | bungo |
| 1756769 | 重から | 文語未然形 | suppressed | — | bungo |

### Rank 47 — ばかりだ (助動詞 / —)

- conjType: `22/ナノ形容詞`; records: **50**; host_classes: タ形 of any verb, 連体形 of any verb/adjective, noun.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 23992 | ばかり | 語幹 | illegit | — | stem |
| 1226805 | ばかりなり | ダ列文語基本形 | suppressed | — | bungo |
| 1241065 | ばかりなれば | ダ列文語条件形 | suppressed | — | bungo |
| 1248233 | ばかりなる | ダ列文語連体形 | suppressed | — | bungo |
| -1 | ばかりだ | (host) | illegit | — | host_restriction |

### Rank 48 — 出来る (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1349813 | 出来よ | 文語命令形 | suppressed | — | bungo |

### Rank 49 — くる (接尾辞 / 動詞性接尾辞)

- conjType: `14/カ変動詞`; records: **16**; host_classes: テ形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| -1 | くる | (host) | illegit | — | host_restriction |

### Rank 50 — 考える (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1277694 | 考えよ | 文語命令形 | suppressed | — | bungo |

### Rank 51 — 良い (形容詞 / —)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 106141 | 良 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 1224524 | 良かれ | 文語命令形 | suppressed | — | bungo |
| 1438581 | 良し | 文語基本形 | suppressed | — | bungo |
| 1443742 | 良え | エ基本形 | discouraged | — | e_kihon |
| 1483034 | 良う | 文語連用形 | suppressed | — | bungo |
| 1492698 | 良き | 文語連体形 | suppressed | — | bungo |
| 1639234 | 良から | 文語未然形 | suppressed | — | bungo |

### Rank 52 — 待つ (動詞 / —)

- conjType: `6/子音動詞タ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 443451 | 待 | 語幹 | illegit | — | stem |

### Rank 53 — くれる (接尾辞 / 動詞性接尾辞)

- conjType: `1/母音動詞`; records: **18**; host_classes: 連用形テ形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 18032 | くれよ | 文語命令形 | suppressed | — | bungo |
| -1 | くれる | (host) | illegit | — | host_restriction |

### Rank 54 — 言う (動詞 / —)

- conjType: `12/子音動詞ワ行`; records: **16**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 537704 | 言 | 語幹 | illegit | — | stem |

### Rank 55 — 分かる (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1236565 | 分か | 語幹 | illegit | — | stem |

### Rank 56 — 続く (動詞 / —)

- conjType: `2/子音動詞カ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 271085 | 続 | 語幹 | illegit | — | stem |

### Rank 57 — 可能だ (形容詞 / —)

- conjType: `21/ナ形容詞`; records: **49**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 274055 | 可能 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1429698 | 可能なれば | ダ列文語条件形 | suppressed | — | bungo |
| 1663094 | 可能なる | ダ列文語連体形 | suppressed | — | bungo |
| 1675701 | 可能なり | ダ列文語基本形 | suppressed | — | bungo |

### Rank 58 — もらえる (接尾辞 / 動詞性接尾辞)

- conjType: `1/母音動詞`; records: **18**; host_classes: テ形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 71293 | もらえよ | 文語命令形 | suppressed | — | bungo |
| -1 | もらえる | (host) | illegit | — | host_restriction |

### Rank 59 — 重要だ (形容詞 / —)

- conjType: `21/ナ形容詞`; records: **49**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1414153 | 重要なる | ダ列文語連体形 | suppressed | — | bungo |
| 1733411 | 重要 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1744259 | 重要なり | ダ列文語基本形 | suppressed | — | bungo |
| 1748721 | 重要なれば | ダ列文語条件形 | suppressed | — | bungo |

### Rank 60 — 知る (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 877126 | 知 | 語幹 | illegit | — | stem |

### Rank 61 — だ (判定詞 / —)

- conjType: `25/判定詞`; records: **40**; host_classes: noun, ナ形容詞語幹, 副詞.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1119 | なる | ダ列文語連体形 | suppressed | — | bungo |
| 25603 | なり | ダ列文語基本形 | suppressed | — | bungo |
| 72690 | なれば | ダ列文語条件形 | suppressed | — | bungo |
| -1 | だ | (host) | illegit | — | host_restriction |

### Rank 62 — 高い (形容詞 / —)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 69749 | 高 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 1382829 | 高かれ | 文語命令形 | suppressed | — | bungo |
| 1548509 | 高から | 文語未然形 | suppressed | — | bungo |
| 1554960 | 高き | 文語連体形 | suppressed | — | bungo |
| 1588665 | 高し | 文語基本形 | suppressed | — | bungo |
| 1664922 | 高う | 文語連用形 | suppressed | — | bungo |
| 1692913 | 高え | エ基本形 | discouraged | — | e_kihon |

### Rank 63 — 終わる (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 370630 | 終わ | 語幹 | illegit | — | stem |

### Rank 64 — 少ない (形容詞 / —)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1274918 | 少なかれ | 文語命令形 | suppressed | — | bungo |
| 1408653 | 少な | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 1520533 | 少ねえ | エ基本形 | discouraged | — | e_kihon |
| 1531623 | 少なから | 文語未然形 | suppressed | — | bungo |
| 1611638 | 少なき | 文語連体形 | suppressed | — | bungo |
| 1613332 | 少なし | 文語基本形 | suppressed | — | bungo |
| 1690619 | 少なう | 文語連用形 | suppressed | — | bungo |

### Rank 65 — べきだ (助動詞 / —)

- conjType: `21/ナ形容詞`; records: **49**; host_classes: 基本形 of any verb, サ変未然形.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 64779 | べき | 語幹 | illegit | — | stem |
| 1255338 | べきなり | ダ列文語基本形 | suppressed | — | bungo |
| 1273604 | べきなれば | ダ列文語条件形 | suppressed | — | bungo |
| 1332721 | べきなる | ダ列文語連体形 | suppressed | — | bungo |
| -1 | べきだ | (host) | illegit | — | host_restriction |

### Rank 66 — う (接尾辞 / 動詞性接尾辞)

- conjType: `12/子音動詞ワ行`; records: **15**; host_classes: 未然形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| -1 | う | (host) | illegit | — | host_restriction |

### Rank 67 — 普通だ (形容詞 / —)

- conjType: `22/ナノ形容詞`; records: **50**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 544411 | 普通 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1461094 | 普通なれば | ダ列文語条件形 | suppressed | — | bungo |
| 1609119 | 普通なる | ダ列文語連体形 | suppressed | — | bungo |
| 1677830 | 普通なり | ダ列文語基本形 | suppressed | — | bungo |

### Rank 68 — まい (助動詞 / —)

- conjType: `26/無活用型`; records: **2**; host_classes: 未然形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| -1 | まい | (host) | illegit | — | host_restriction |

### Rank 69 — 望む (動詞 / —)

- conjType: `9/子音動詞マ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 196944 | 望 | 語幹 | illegit | — | stem |

### Rank 70 — 間違う (動詞 / —)

- conjType: `12/子音動詞ワ行`; records: **16**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 239968 | 間違 | 語幹 | illegit | — | stem |

### Rank 71 — 早い (形容詞 / —)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 298203 | 早 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 1391027 | 早かれ | 文語命令形 | suppressed | — | bungo |
| 1444815 | 早う | 文語連用形 | suppressed | — | bungo |
| 1554239 | 早え | エ基本形 | discouraged | — | e_kihon |
| 1565533 | 早から | 文語未然形 | suppressed | — | bungo |
| 1703302 | 早き | 文語連体形 | suppressed | — | bungo |
| 1744542 | 早し | 文語基本形 | suppressed | — | bungo |

### Rank 72 — 始まる (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1606765 | 始ま | 語幹 | illegit | — | stem |

### Rank 73 — 最初だ (形容詞 / —)

- conjType: `22/ナノ形容詞`; records: **50**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 503650 | 最初 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1459240 | 最初なり | ダ列文語基本形 | suppressed | — | bungo |
| 1534379 | 最初なる | ダ列文語連体形 | suppressed | — | bungo |
| 1710285 | 最初なれば | ダ列文語条件形 | suppressed | — | bungo |

### Rank 74 — 非常だ (形容詞 / —)

- conjType: `21/ナ形容詞`; records: **49**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1588939 | 非常なれば | ダ列文語条件形 | suppressed | — | bungo |
| 1696177 | 非常 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1757459 | 非常なる | ダ列文語連体形 | suppressed | — | bungo |
| 1758584 | 非常なり | ダ列文語基本形 | suppressed | — | bungo |

### Rank 75 — いる (動詞 / —)

- conjType: `1/母音動詞,10/子音動詞ラ行`; records: **35**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 17311 | いよ | 文語命令形 | suppressed | — | bungo |

### Rank 76 — 厳しい (形容詞 / —)

- conjType: `19/イ形容詞イ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1264272 | 厳し | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 1264273 | 厳し | 文語基本形 | suppressed | — | bungo |
| 1358218 | 厳しかれ | 文語命令形 | suppressed | — | bungo |
| 1465786 | 厳しゅう | 文語連用形 | suppressed | — | bungo |
| 1652270 | 厳しから | 文語未然形 | suppressed | — | bungo |
| 1693122 | 厳しき | 文語連体形 | suppressed | — | bungo |
| 1705157 | 厳せえ | エ基本形 | discouraged | — | e_kihon |

### Rank 77 — 小さい (形容詞 / —)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1364266 | 小さかれ | 文語命令形 | suppressed | — | bungo |
| 1510177 | 小せえ | エ基本形 | discouraged | — | e_kihon |
| 1613655 | 小さし | 文語基本形 | suppressed | — | bungo |
| 1682576 | 小さき | 文語連体形 | suppressed | — | bungo |
| 1698319 | 小さから | 文語未然形 | suppressed | — | bungo |
| 1701850 | 小さ | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 1704779 | 小さう | 文語連用形 | suppressed | — | bungo |

### Rank 78 — 見える (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1259703 | 見えよ | 文語命令形 | suppressed | — | bungo |

### Rank 79 — だろう (助動詞 / —)

- conjType: `28/助動詞だろう型`; records: **11**; host_classes: 基本形 of any verb/adjective, noun.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| -1 | だろう | (host) | illegit | — | host_restriction |

### Rank 80 — 消える (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1400936 | 消えよ | 文語命令形 | suppressed | — | bungo |

### Rank 81 — 求める (動詞 / —)

- conjType: `1/母音動詞`; records: **18**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1329192 | 求めよ | 文語命令形 | suppressed | — | bungo |

### Rank 82 — 独自だ (形容詞 / —)

- conjType: `22/ナノ形容詞`; records: **50**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1518211 | 独自なる | ダ列文語連体形 | suppressed | — | bungo |
| 1687541 | 独自なれば | ダ列文語条件形 | suppressed | — | bungo |
| 1742151 | 独自なり | ダ列文語基本形 | suppressed | — | bungo |
| 1756667 | 独自 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |

### Rank 83 — 最大だ (形容詞 / —)

- conjType: `22/ナノ形容詞`; records: **50**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1443322 | 最大なる | ダ列文語連体形 | suppressed | — | bungo |
| 1449618 | 最大なり | ダ列文語基本形 | suppressed | — | bungo |
| 1460873 | 最大 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1755986 | 最大なれば | ダ列文語条件形 | suppressed | — | bungo |

### Rank 84 — 残る (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 266770 | 残 | 語幹 | illegit | — | stem |

### Rank 85 — 書く (動詞 / —)

- conjType: `2/子音動詞カ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 749659 | 書 | 語幹 | illegit | — | stem |

### Rank 86 — 十分だ (形容詞 / —)

- conjType: `21/ナ形容詞`; records: **49**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 927740 | 十分 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1592408 | 十分なれば | ダ列文語条件形 | suppressed | — | bungo |
| 1700000 | 十分なる | ダ列文語連体形 | suppressed | — | bungo |
| 1758999 | 十分なり | ダ列文語基本形 | suppressed | — | bungo |

### Rank 87 — 正常だ (形容詞 / —)

- conjType: `22/ナノ形容詞`; records: **50**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 272150 | 正常 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1410799 | 正常なれば | ダ列文語条件形 | suppressed | — | bungo |
| 1431570 | 正常なり | ダ列文語基本形 | suppressed | — | bungo |
| 1524878 | 正常なる | ダ列文語連体形 | suppressed | — | bungo |

### Rank 88 — 複雑だ (形容詞 / —)

- conjType: `21/ナ形容詞`; records: **49**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1417110 | 複雑なる | ダ列文語連体形 | suppressed | — | bungo |
| 1417646 | 複雑なり | ダ列文語基本形 | suppressed | — | bungo |
| 1642301 | 複雑なれば | ダ列文語条件形 | suppressed | — | bungo |
| 1771195 | 複雑 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |

### Rank 89 — 気づく (動詞 / —)

- conjType: `2/子音動詞カ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1594018 | 気づ | 語幹 | illegit | — | stem |

### Rank 90 — 許す (動詞 / —)

- conjType: `5/子音動詞サ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 617706 | 許 | 語幹 | illegit | — | stem |

### Rank 91 — 行う (動詞 / —)

- conjType: `12/子音動詞ワ行`; records: **16**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 137174 | 行 | 語幹 | illegit | — | stem |

### Rank 92 — 届く (動詞 / —)

- conjType: `2/子音動詞カ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1020536 | 届 | 語幹 | illegit | — | stem |

### Rank 93 — 開く (動詞 / —)

- conjType: `2/子音動詞カ行`; records: **34**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 233333 | 開 | 語幹 | illegit | — | stem |
| 233334 | 開 | 語幹 | illegit | — | stem |

### Rank 94 — うまい (形容詞 / —)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 16320 | うま | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit | stem_adjective |
| 59967 | うまかれ | 文語命令形 | suppressed | — | bungo |
| 92813 | うまから | 文語未然形 | suppressed | — | bungo |
| 109640 | うまき | 文語連体形 | suppressed | — | bungo |
| 113354 | うめえ | エ基本形 | discouraged | — | e_kihon |
| 155941 | うまう | 文語連用形 | suppressed | — | bungo |
| 162237 | うまし | 文語基本形 | suppressed | — | bungo |

### Rank 95 — 肝心だ (形容詞 / —)

- conjType: `22/ナノ形容詞`; records: **50**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1434873 | 肝心なる | ダ列文語連体形 | suppressed | — | bungo |
| 1460794 | 肝心なれば | ダ列文語条件形 | suppressed | — | bungo |
| 1476469 | 肝心 | 語幹 | illegit | `さ`=legit, `そう`=legit, `すぎる`=legit, `だ`=legit, `な`=legit, `に`=legit | stem_adjective |
| 1585750 | 肝心なり | ダ列文語基本形 | suppressed | — | bungo |

### Rank 96 — なくなる (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 94064 | なくな | 語幹 | illegit | — | stem |

### Rank 97 — にくい (接尾辞 / 形容詞性述語接尾辞)

- conjType: `18/イ形容詞アウオ段`; records: **23**; host_classes: 連用形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 59824 | にく | 語幹 | illegit | — | stem |
| 67031 | にくかれ | 文語命令形 | suppressed | — | bungo |
| 191926 | にくう | 文語連用形 | suppressed | — | bungo |
| 234836 | にくから | 文語未然形 | suppressed | — | bungo |
| 235948 | にけえ | エ基本形 | discouraged | — | e_kihon |
| 238623 | にくき | 文語連体形 | suppressed | — | bungo |
| 244269 | にくし | 文語基本形 | suppressed | — | bungo |
| -1 | にくい | (host) | illegit | — | host_restriction |

### Rank 98 — 上がる (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1737835 | 上が | 語幹 | illegit | — | stem |

### Rank 99 — する (接尾辞 / 動詞性接尾辞)

- conjType: `16/サ変動詞`; records: **19**; host_classes: 連用形 of any verb.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 915 | す | 文語基本形 | suppressed | — | bungo |
| 14246 | せ | 文語未然形 | suppressed | — | bungo |
| 86185 | せよ | 文語命令形 | suppressed | — | bungo |
| -1 | する | (host) | illegit | — | host_restriction |

### Rank 100 — 作る (動詞 / —)

- conjType: `10/子音動詞ラ行`; records: **17**; host_classes: —.

| id | surface | cell | verdict | licenses | rule |
|---:|---|---|---|---|---|
| 1118538 | 作 | 語幹 | illegit | — | stem |

