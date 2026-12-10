# Phase 0 調査報告書 (PHASE0_REPORT)

design.md §5/§21 フェーズ0「調査」の成果物 (§22 納品物「互換性調査報告書」)。全5調査 (A–E) 完了。
詳細は `docs/phase0/REPORT-{A,B,C,D,E}.md` を参照のこと (本書は統合版)。参照出力: `docs/phase0/stock-outputs/`。

## 0. 結論 (Executive Summary)

| 調査項目 | 結論 | 根拠 |
|---|---|---|
| モデル形式 (§5.1) | 独自バイナリ (mmap, zero-copy)。**ソース改変なしで読込可能** (`JumanppEnv::loadModel`) | REPORT-A |
| 辞書アクセス (§5.2) | 全列挙APIなし → **surface文字列ストレージ列挙 + トライ一致** で代用。読みは別String列だが**重複排除キーに含まれる** → 異読み列挙は安全 | REPORT-B |
| RNN内部 (§5.3) | スコア = **NCE推定確率の自然対数 (非反転, 長さ正規化なし)**。状態はPOD、スコア算出は非破壊 → 制約付き生成に適合 | REPORT-C |
| 線形モデル (§5.4) | 自己構成形態素列をスコアする公開APIなし → フェーズ5はアダプタ作成必須。入力依存特徴 (scp/sct/surfaceLength) はかな入力時不正になる要注意 | REPORT-D |
| 実行時 (§5.5) | ピークRSS **67MB** (mmap), 1文 ≈0.35ms (warm) → **C-1 (メモリ) 解決: 問題なし**。§19 の ≤50ms 目標に対し十分な余裕 | REPORT-E |

**全体結論: 事前学習済みモデルの再利用は実現可能。上流ソースコードへの機能改変は不要。**
必要な変更は (1) CMake 統合パッチ (add_subdirectory 用, 設定のみ) — §22 パッチ成果物として記録、(2) 辞書全列挙 API の追加実装 (当プロジェクト側コードで代用可、上流改変なし)。

## 1. ビルドと統合 (§5.5, 相談 C-3)

- 在庫ビルド成功 (211/211 ターゲット): 
  `cmake -S third_party/jumanpp -B build/stock -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DJPP_USE_PROTOBUF=OFF -DProtobuf_PROTOC_EXECUTABLE=/nonexistent-protoc -DProtobuf_VERSION=0.0`
  (cmake 4.5.1 が空変数の旧式 if() で落ちるためダミー protobuf 変数が必須 — CMakeLists.txt:63)
- バイナリ: `build/stock/src/jumandic/jumanpp_v2` (参照実装として §17.2/§17.3 の判定基準)
- 統合方針 (C-3 「上流改変は不可避な場合のみ」の沿): **add_subdirectory + 最小CMakeパッチ**。
  パッチ内容: `CMAKE_SOURCE_DIR` → `CMAKE_CURRENT_SOURCE_DIR` (トップ CMakeLists.txt:7,35)。加えて消費側CMakeで test ターゲット除外 (`-DJPP_ENABLE_TESTS=OFF`, test exes EXCLUDE_FROM_ALL)。test/ の testlm ダウンロードは既存tarball内ファイルで充足 (オフライン可)。
- 必要リンク: jpp_core, jpp_rnn, jpp_util, pathie。モデル読込のみなら jpp_jumandic_cg 不要; 特徴解析は `initFeatures(jumandicStaticFeatures())` + 生成ヘッダ jpp_jumandic_cg が必要。
- C++14 以上 (当プロジェクト C++17 で互換)。

## 2. モデル形式 (§5.1) — REPORT-A

- マジック `jp2Mdl!\0`、4096アラインのblob列。3部構成:
  - Dictionary kind0, 121.8MB, comment `20210915-2a1662a` (10フィールド)
  - Perceptron kind1, 16.78MB, comment `K:20210809-0011280 L:20210116-10aab9fb F:20171214-9d125cb`
  - RNN kind2, 282.57MB (コメント空)
- 全体を mmap、StringPiece のゼロコピー。ヒープコピーは perceptron (16MB) のみ。
- **チェックサムなし** → design §6.2 の読みインデックスキャッシュ識別子は (ファイルサイズ + mtime + 各部コメント + JPP_VERSION_STRING) で合成する。
- 読込APIは `core/env.h` の `JumanppEnv::loadModel`。上流改変不要。

## 3. 辞書アクセス (§5.2) — REPORT-B (Phase 1 設計への直接入力)

- **全列挙APIは存在しない** (DictionaryEntries はキー検索のみ、DoubleArray にキー反復子なし)。
- 代用法 (確立済み): `impl::StringStorageTraversal` で `fieldByName("surface")->strings` を列挙 → 各文字列を `entries().traversal().step(s)` で一致検査 → Ok のものだけ採用。
  注意: jumandic は surface/baseform/reading の文字列ストレージを**共有** (jumandic_spec.cc:37-38) → 列挙には非surfaceが混入するが、トライ Ok 判定で除外される。
- フィールド: surface/pos/subpos/conjform/conjtype/baseform/reading/canonic/features。値は `idxInEntry` で features[](正)/data[](負) から取得、文字列値はストレージポインタ経由 `DictionaryField.strings.readAt`。
- **読みは重複排除キーに含まれる** (surface,reading,baseform,pos,subpos,conjtype,conjform) → 同一表記+別読み = 別レコード。**design §6 が要求する異読みの列挙は安全** (rc3 の「読みが嘘をつく」問題は RNN 語彙キー側の話で、辞書レコードの読み列は生データとして正確)。
- 除外対象: BOS/EOS/Invalid はコンパイル時定数 (レコードではない)、実行時未知語は ExtraNode、unkCreators のパターン行は entryData 内だがトライに乗らない → 列挙で自動除外 (raw entryData 走査の場合は明示排除が必要)。
- RNN 語彙キー = `baseform_POS` (rnnFields={baseform,pos}, 区切り '_')。**読みから直接引けるマップは存在しない** → 我々の RnnScorer (§9) は「辞書レコード → baseform+POS → RNN id」解決器を自前実装する。

## 4. RNN 内部 (§5.3) — REPORT-C (Phase 2 設計への直接入力)

- **スコア意味論 (§9, §3 の保留事項を解決)**: 生スコア = NCE推定 next-word 確率の**自然対数** (反転なし・長さ正規化なし)。
  RNN素性 = Σ nceEmbed[word]·context + maxentハッシュ重み(最大4, 直前 maxentOrder−1 個のid) − NCE定数。
- 状態: POD float[layerSize] の行 (Sliceable ビュー)。深コピー/memcpy で分岐可能 → design §9 の「step() 非破壞」要求を満たす構造。
- スコア算出 `applyParallel(ParallelStepData*)` は const (状態を変えない) → 状態更新とスコアは分離。同一状態から多数の次形態素をスコアするバッチ (設計 §9 の共有要求) に適合。
- BOS: EOS と同じ id 0 (`</s>`)。BOS状態 = sigmoid(Wᵀ·0 + emb[0])。finish = id 0 をスコア。
- 未知語 (id == unkId): RNN素性を破棄し `unkConstantTerm + unkLengthPenalty×コードポイント数` に置換 (出荷conf: -3.4748/-2.9299)。
- 格子内での組み合わせ: `total = Σ scores[i]×scoreWeights[i]` = perceptronWeight×linear + rnnWeight×rnn (出荷値 1.0/0.0176)、先行累積に加算、符号反転なし。
- **要実証確認 (Phase 2 §17.2)**: `RnnScorerGbeamFactory::load()` が `config().rnnWeight` 定義時に `setNceConstant(rnnWeight)` を呼ぶ疑わしい経路 (rnn_scorer_gbeam.cc:463-467) — NCE定数 5.628 が 0.0176 で上書きされるなら在庫バイナリのスコアと一致させるため同様に再現する。判定は在庫バイナリ実測 (stock-outputs/) が基準。
- スタンドアロン使用 (格子・DictionaryHolder に非依存): `MikolovModelReader::open(prefix)+parse()`, `MikolovRnn::init`, `RnnIdResolver::setState(fields,knownBlob,unkBlob,unkId)`。MikolovRnn 自体は格子に一切結合していない → 当エンジンの RnnScorer (§9) はこれを直接使う。切断すべきは scoreLattice/resolveIdsAtGbeam/GbeamRnnState 周辺のみ。

## 5. 線形モデル (§5.4) — REPORT-D (Phase 5 設計入力)

- 公開APIに「自己構成形態素列をスコア」するものはない。最も近い部品:
  - `PatternFeatureApply::applyBatch` / `NgramFeatureApply::applyBatch` / `FeatureScorer::compute` — 手構築の NodeInfo + エントリ特徴行が必要 → **Phase A アダプタの実装面** (design §12)。
  - `NgramFeaturesComputer::calculateNgramFeatures` (格子結合)。
- 重み: `JumanppEnv::perceptron_` FloatBufferWeights (2^22 float), ハッシュパターン特徴×ngramテンプレート。
- **入力依存特徴はかな入力時に不正**: scp1/2/3, sct0/1/1n, surfaceLength (表記コードポイント長)。notPrefix/nonstdSurf はアナライザ側の未知語/正規化状態を必要とし表記のみからは再計算不能 → Phase A では除外特徴とし、影響を測定してから Phase B 検討 (design §12 の「再学習なし線形モデルが効くか測定」方針どおり)。

## 6. 実行時・メモリ計測 (相談 C-1) — REPORT-E

- ピークRSS 67MB / 408MB モデルは mmap 読み取り専用で需要ページング → 1.6GB 以上の余力。**RAM はボトルネックでない。C-1 決着: 継続可。**
- モデルロード ≈30ms (warm)。1文 ≈0.35ms (warm, 約3,000文/秒) → §19 目標 (短文 ≤50ms) に対し大量の余裕 (ただし在庫はビーム探索なし単一解であり、当エンジンのビーム探索+合計スコア計算コストは別途計測する)。
- §17.4 の7入力すべてで言語的に妥当な出力 (参照: stock-outputs/)。ベースライン特記: よんだ → 呼ぶ (読む でない) — 文脈なし順位付けの在庫挙動。当エンジンも同一辞書である限り同条件。

## 7. 変更範囲の決定 (§21 フェーズ0のもう一つの成果物)

| 変更 | 種別 | 必要性 |
|---|---|---|
| CMakeLists CMAKE_SOURCE_DIR → CMAKE_CURRENT_SOURCE_DIR (2箇所) | 統合パッチ | add_subdirectory 統合に必須。§22 のパッチ成果物として diff + 根拠を記録 |
| 消費側CMakeでのtest除外/プロトコル無効化 | 消費側設定 | 上流改変なし |
| モデル読込・RNN・辞書の利用コード | 当プロジェクト側 | 上流改変なし (REPORT-A/C で確認済み) |
| 辞書全列挙 | 当プロジェクト側 | REPORT-B の代用法で上流API拡張不要 |

**上流機能コードへの改変: 0 行。** これが §22 パッチ成果物の全範囲となる予定。

## 8. フェーズ1以降への未解決・引継ぎ事項

1. **NCE定数オーバーライド疑い** (§4): Phase 2 の §17.2 互換性テストで在庫バイナリ実測と照合して決定。在庫が上書きしているなら我々も同じ動作を再現する。
2. **未知語ペナルティの調整** (§11): 辞書スコア分布を調査した後で調整 (design §11 の指示どおり)。
3. **読みの品質** (§6.3): 辞書レコードの読み列は生データとして正確 (REPORT-B)。ただし在庫推定読み (RNN語彙由来) は gold に使わない (§18 の禁止どおり)。
4. **線形モデルの入力依存特徴** (§5): Phase A では除外し、Oracle Accuracy と Top-N で効果を測定 (§18)。
5. 在庫のスコア組み合わせ重み (linear=1.0, rnn=0.0176) は在庫再現用の互換パラメータ。当エンジンの設計デフォルト (§13: α=1.0, β=0.0, γ=1.0) は design.md が権威であり変更しない。

---
 Phase 0 完了。次: フェーズ1 (§6 読みインデックス, TDD)。
