# Implementation Notes — IMPLPLAN-19 §4.4/§4.5 accuracy harness (GREEN)

Scope: `scripts/eval_common.py` and `scripts/eval_accuracy.py` only.
`eval_gold.py` was reused unchanged (import `load_example`); no `src/`,
`include/`, `tests/`, CMake or `docs/example/*` change. `eval_perf.py` is not
part of this stage. Python 3.11, stdlib only, no network.

## Gate (recorded run)

```
$ python3 -m py_compile scripts/eval_common.py scripts/eval_accuracy.py
$ python3 scripts/eval_accuracy.py \
    --binary build/eternitype/eternitype \
    --model third_party/jumanpp/model/jumandic.jppmdl \
    --data docs/example --out docs/phase5/eval --self-test
```

Exit 0. Wall time 9m34s: 48 stdin engine processes (4 configs × 6 beams ×
accuracy + oracle pass) plus 2 self-test passes. Every engine call used the
§2.1 argv (`--model/--beam/--nbest/--rnn-weight/--linear-weight/
--local-weight 1.0 --json`); stdout only; stderr discarded (stream) or only
quoted on a nonzero exit (single-shot).

## Artifacts and row counts

- `docs/phase5/eval/accuracy.json` — schema `eternitype.eval.accuracy.v1`,
  24 rows × 7 `per_sentence` entries = 168 entries.
- `docs/phase5/eval/accuracy.csv` — 24 data rows + header, one per
  config×beam.
- `docs/phase5/eval/accuracy.md` — row table + 168-line per-sentence table.
- Top level: `data.sentences=7`, `gold_complete=true`,
  `accepted_variants=11`, `beams=[8,16,32,64,128,256]`, `nbest=10`,
  `oracle_nbest=1000`, configs A/B/C/C-stock with α/β/γ = 1/0/1, 0/1/1,
  1/1/1, 0.0176/1/1.

## §6.2 invariant checks (all rows)

Verified directly against `accuracy.json`:

- 24 rows; per-sentence length is 7 for every row; 168 entries total.
- `constraint_violations == 0` for every row (set of observed values `{0}`);
  the check compares the per-candidate reading concatenation to the engine's
  own `normalized` field for both the nbest-10 and nbest-1000 lists.
- `gold_missing == 0` for every row.
- `top1 ≤ top5 ≤ top10 ≤ oracle` holds in every row (checked on hit counts,
  not rounded fractions).
- Every `top10_hit` sentence is present in the oracle list
  (`top10_hit ⇒ oracle_hit`); no harness-consistency breach. The script
  raises `HarnessError` on any breach before writing artifacts.
- Aggregates: 38 ranking failures, 13 `same_seg_errors`, 25 `diff_seg_errors`
  across all rows; `same_seg_errors + diff_seg_errors == ranking_failures` in
  each row.

Observed (no target judgement, §19): Top-1 rises from 0/7 (A, beams 8–128;
B all beams) to 1/7 or 2/7 (C, C-stock) and 3/7 at C-stock/256; CER means
range 0.22–0.34 for A/C/C-stock and 0.69–0.99 for B. The harness reports these
columns only; it does not pick a configuration or beam.

## §6.3 hand-check — input 1, config A, beam 8

Read from `accuracy.json` (`rows[0]`, config A/beam 8, `per_sentence[0]`), not
a re-typed table:

- `input = くけいせんたくりょういき`
- `top1_surface = く系選択領域`, `top1_hit = false`
- `rank = 5`, `top5_hit = true`, `top10_hit = true`, `oracle_hit = true`
- `gold = ["矩形選択領域"]`, `cer = 0.3333333333333333` (2 code points / 6)
- `segmentation = "proxy-diff"` (Top-1 readings `く/けい/…` vs proxy
  `くけい/…`)
- row values: `top1=0.0`, `top5=top10=oracle=0.428571`, `cer_mean=0.328927`,
  `constraint_violations=0`, `gold_missing=0`

Matches `docs/example/output:1,5` and §6.3.

## §6.4 wrong-gold `--self-test`

The script copies `input` and rewrites the first gold data line to
`絶対に存在しない候補` in a temporary directory
(`/tmp/opencode/eval_accuracy_selftest_*`, removed afterwards), reloads it
through `load_example`, and reruns only the affected row: the first sweep row
whose sentence 1 is a Top-1/5/10 and oracle hit (under the default matrix that
is C/beam 8; the script prints the chosen baseline row). Assertions, all
passing:

- sentence 1 `top1_hit/top5_hit/top10_hit/oracle_hit` are all false under the
  impossible gold;
- the top1/top5/top10/oracle hit counts each drop by exactly one;
- sentences 2–7 are byte-for-byte equal in the compared fields
  (`rank`, four hit flags, `cer`, `top1_surface`, `segmentation`).

Recorded line: `self-test: OK — sentence 1 top1/top5/top10/oracle all false;
aggregates drop by exactly one; sentences 2-7 unchanged`.

## Judgment calls

- **Fractions, not counts.** §2.3 defines Top-1/5/10/oracle as fractions;
  §2.5's illustrative JSON shows integers. The artifacts emit fractions
  rounded to 6 decimals in `rows`, and full-precision `cer` per sentence with
  a 6-decimal `cer_mean`. Hit counts drive all invariant checks, so rounding
  cannot hide a breach.
- **Constraint check scope.** `constraint_violations` sums candidate violations
  over both the nbest-10 and nbest-1000 results of the row, because both are
  engine outputs under the row's configuration. Observed total is 0 either way.
- **Segmentation labels.** `hit` for a Top-1 hit, `proxy-same` / `proxy-diff`
  for a Top-1 miss with an oracle hit (proxy = first oracle-list candidate whose
  surface is an accepted variant, signature = cumulative code-point reading
  lengths), `no-oracle` when no accepted variant is reachable at that beam, and
  `gold_missing` for non-evaluable input. `same_seg_errors + diff_seg_errors`
  therefore equals `ranking_failures`.
- **`best_match` tie-break.** The nearest accepted variant is chosen by
  `(distance, len(variant), variant)`; ties are deterministic. Empty top-1
  (no candidates) is treated as the empty string for CER, which yields 1.0.
- **Self-test baseline row.** The wrong-gold check needs a row where sentence 1
  already hits every metric so "drop by exactly one" is observable; the script
  selects the first such row from the sweep and fails loudly if none exists.
  This is the §4.5 "rerun only the affected cases" reading: one affected
  config/beam row plus the 2–7 control sentences, not a second full sweep.
- **Path handling.** Relative `--binary/--model/--data/--out` resolve against
  the repo root via `__file__`, so the scripts work from any CWD; the JSON
  records the CLI strings as given. Artifacts are written atomically
  (`mkstemp` + `os.replace`, mode 0644, UTF-8, LF).
- **`parse_args_common` extension.** It accepts an optional pre-built
  `argparse` parser so `eval_accuracy.py` can add `--self-test`; `eval_perf.py`
  can reuse the common surface unchanged.
- **Stream stderr.** `start_stream` discards engine stderr (the model-header
  log, §2.1) to avoid pipe back-pressure; a dead stream is reported through
  exit code / missing output rather than stderr text. `close_stream` also
  rejects unexpected extra stdout, guarding line ordering.

## Deviations

None from §2/§5. The pointer to `docs/example/output` was used only for the
§6.3 hand-check, never as gold or as a regression pin. §4.1's `readings` and
`normalized` fields were present in the pre-existing CLI build and were relied
on as-is (not modified).
