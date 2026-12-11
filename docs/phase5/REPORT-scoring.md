# REPORT-scoring — why the engine ranks unnatural fragments first, and what can be done

Status: evidence report for a User decision (CONSULTATION C-5). No design change has
been made on the basis of this report.

## The observed defect

Input `いるかがおよぐきれいなうみ` at default settings (beam 64, nbest 10):

```
1 イルカが泳ぐ切れいなう味   rnn -19.968  lin -0.707
2 イルカが泳ぐ切れいなう見   rnn -20.366  lin -0.779
...
10 イルカが泳ぐきれいな海    rnn -19.837  lin -3.081   <- gold
```

The gold chain is now generated (the Unit-20 beam-diversity work fixed that; before it,
the gold was pruned out of every beam). What remains is that the gold *scores* 6th-10th.

## Measured causes

### 1. The RNN cannot see surface realizations

The stock model's RNN vocabulary key is `(baseform, pos)`. For the chain 切れ|い|なう|味
the model sees 切れる(動詞) -> いる(動詞) -> ない(動詞) -> 味(名詞); for the gold it sees
イルカ -> が -> 泳ぐ -> きれいな -> 海. Both are legal lexical sequences, so surface
naturalness ("切れい" is not a word) is simply not part of the model's input.

Per-step values are *unnormalized* NCE logits (measured range includes positive values;
イルカ takes -7.77 for being rare, while れる/いる/ない take +1.3/+1.8/-0.3). Adding them
across a sequence therefore rewards long chains of frequent auxiliaries, and rare words
are penalized by the size of the whole 156,741-word vocabulary even when the reading makes
them the only candidates.

### 2. The linear perceptron prefers kana copies (and is not a conversion scorer)

`LinearScorer::scoreSequence` scores a candidate's SURFACE text. Measured on the ten
candidates above, every fragmented variant outscores the gold suffix (-0.71 vs -3.08).
This is not our binding bug: running the stock analyzer in-process on the *same kana
input* shows stock selecting kana surfaces (いるか, うみ) whose linear score is -0.134
against -4.042 for the gold sequence. The perceptron is a morphological-analysis model
trained on natural text; on kana input it finds "copy the input" analyses cheap.

The alternative tested next — score the sequence against the KANA input with spans from
the dictionary readings (i.e. exactly what stock sees) — was FALSIFIED
(docs/phase5/INVESTIGATE-linear-input.md): gold moves from rank 10 to 9/10 on the problem
input and no input's winner changes.

### 3. No weight setting fixes it

13 (alpha, beta) points at beam 64 on the 7-sentence example set (gamma = 1):

| alpha | beta | Top-1 | which inputs |
|-------|------|-------|--------------|
| 1.0 | 0.0 | 0/7 | - |
| 1.0 | 0.05..0.2 | 0/7 | - |
| 1.0 | 0.5..1.0 | 1/7 | 矩形選択領域 |
| 0.5..0.05 | 1.0 | 1/7 | 矩形選択領域 |
| 0.0176 | 1.0 (current default) | 2/7 | 矩形選択領域, ごちゃごちゃうるさい親父 |

The RNN term prefers 矩形-less parses and オヤジ over 親父; the linear term prefers
矩形 and 親父 but also prefers the kana fragments. The two terms' errors overlap only
partly, and no mixture orders the problem input correctly.

## Consequence

Conversion quality is bounded by the model's inability to score surface realizations.
Design §2 forbids retraining. The available levers are all outside the two stock scores:

- **A. Accept the measured best (status quo).** Defaults stay alpha=0.0176/beta=1.0;
  document that fragments can outrank rare-word gold. Zero new mechanism, zero risk,
  measured Top-1 2/7.
- **B. Add S_local quality terms** (the same slot as the unknown and verb-stem penalties,
  user-directed in Units 16/18). Candidate term: penalize a morpheme whose surface is
  kana and whose conjugation form is not a citation form when a dictionary record with a
  non-kana surface exists for the same reading; and/or penalize 語幹-adjacent
  continuations beyond the existing stem penalty. Cheap, tunable, measurable on the
  harness; departs from design §3 ("additional scores are zero except unknown handling")
  and its effect on legitimate kana output (e.g. きれいな) must be checked.
- **C. Add a generation-suitability Constraint** (§23-clean: a new Constraint class; the
  search then never generates such chains). Needs a mechanical predicate for "records not
  intended as generation output" — the same class as the earlier bad-reading exclusion.
  Prunes search (faster) but must not remove records needed for real conversions.
- **D. Phase B (linear-in-search features).** Would reproduce the same linear-model bias
  inside the search; no evidence it helps the ranking problem.

Recommendation: not given — the decision depends on how much model-fidelity the User wants
to trade for output quality, and on whether (B) or (C) is preferred over (A).
