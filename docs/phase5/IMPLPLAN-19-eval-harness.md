# IMPLPLAN-19 — Evaluation harness (§18/§22)

Unit 19 of Phase 5. BINDING plan; this document changes no source, test or
data file. Predecessors Units 1–18 are GREEN/closed.

Scope: the §22 deliverables 変換精度評価スクリプト and 性能測定スクリプト.
Two Python scripts (`scripts/eval_accuracy.py`, `scripts/eval_perf.py`), one
shared parser/runner module, and one additive CLI JSON field needed to verify
the constraint-violation metric independently. No change to scoring, search,
beam policy, dictionary, model or ranking formula.

## §1 Objective and provenance

Design §18 (`design.md:700-730`) requires a reading→gold-surface dataset and
Top-1/5/10, CER, Oracle Accuracy, latency, peak RSS and constraint violation
for A/B/C/D at beams 8/16/32/64/128/256. D is deferred to Phase 6 (§15); A/B/C
are in scope. §18:704 forbids Juman++-estimated readings as gold; §18:719
makes Oracle mandatory to separate coverage from ranking failure. §19
(`design.md:732-744`) sets revisable targets (0% violations, 50 ms short,
200 ms long, nbest 10); §22 (`design.md:801-816`) names both scripts.

Mapping (fixed): A = α1 β0 (default); B = α0 β1; C = α1 β1. The stock-like
α≈0.0176/β=1.0 variant is a measurement column, not a redefinition. γ=1
everywhere. The harness reports tables and observed-vs-target; it does not pick
a winner, recommend a beam, revise targets or make the Phase B decision.

## §2 Binding contracts

### §2.1 Scripts and invocations

All paths are relative to the repo root; binary `build/eternitype/eternitype`.

```sh
python3 scripts/eval_accuracy.py --binary build/eternitype/eternitype \
  --model third_party/jumanpp/model/jumandic.jppmdl \
  --data docs/example --out docs/phase5/eval \
  [--configs A,B,C,C-stock] [--beams 8,16,32,64,128,256] \
  [--nbest 10] [--oracle-nbest 1000] [--self-test]
python3 scripts/eval_perf.py --binary build/eternitype/eternitype \
  --model third_party/jumanpp/model/jumandic.jppmdl \
  --data docs/example --out docs/phase5/eval \
  [--configs A,B,C,C-stock] [--beams 8,16,32,64,128,256] \
  [--repeats 5] [--warmup 2] [--quick]
```

Every engine call is explicit, never reliant on defaults:

```sh
BIN --model MODEL --beam B --nbest N \
    --rnn-weight α --linear-weight β --local-weight 1.0 --json READING
```

Accuracy/oracle use one stdin process per pass (7 compact JSONL lines, no
model reload); RSS uses single-shot. Warm latency uses stdin. Parse stdout
only; the model-header log is stderr and ignored.

### §2.2 Configuration matrix

| ID | α rnn | β linear | γ local | note |
|---|---|---|---|---|
| A | 1.0 | 0.0 | 1.0 | default (`include/eternitype/decoder.h:36-38`) |
| B | 0.0 | 1.0 | 1.0 | β≠0 triggers the Phase-A re-rank (`src/engine/engine.cc:80-81`) |
| C | 1.0 | 1.0 | 1.0 | RNN search + linear re-rank |
| C-stock | 0.0176 | 1.0 | 1.0 | measurement variant only |

Beams: exactly `[8, 16, 32, 64, 128, 256]` for the full run. Accuracy uses
`--nbest 10` (design §19 default). Oracle uses `--nbest 1000` at the same
beam; the pair of runs is deliberate (§2.4).

### §2.3 Metric definitions

- **Gold unit**: one input line has accepted full-surface variants: the data-
  line forms plus conservatively derived annotation allowances (§4.3). A hit
  requires exact UTF-8/code-point equality with any variant; no string
  normalization. Partial/prefix matches are misses.
- **Top-1/5/10**: fraction of evaluable sentences whose accepted variant occurs
  at rank ≤ k in the `--nbest 10` result. `gold_missing` sentences are excluded
  from denominators and reported.
- **CER**: code-point Levenshtein distance between Top-1 and the nearest
  accepted variant, divided by that variant's length; per-sentence and mean.
  Empty gold → excluded and logged.
- **Oracle Accuracy**: fraction where an accepted variant occurs anywhere in
  the `--nbest 1000` list at the same beam/configuration. Label
  `oracle_method = "nbest-presence@beam"`; conservative, not proof of lattice
  absence (§2.4).
- **Ranking failure**: `oracle_hit == true` and `top1_hit == false`; the
  coverage-vs-ranking separator required by §18:719.
- **gold_missing**: input line with no gold data line. Excluded from accuracy
  denominators, counted, listed; a dataset coverage gap, not an engine miss.
- **Constraint violation**: concatenate per-morpheme readings per candidate and
  compare to the top-level `normalized` input echoed by the engine (§4.1) —
  the engine's own normalization (IMPLPLAN-1 pipeline), NOT a Python-side
  NFKC replication (NFKC does not perform kata→hira and would false-flag).
  Any mismatch is one violation; the accepted value is **0**, and the JSON
  totals must prove it.
- **Segmentation diagnostic**: gold has no boundaries (§5.2). For an oracle
  hit, the first high-recall candidate with an accepted surface is the
  `gold_path_proxy`; its per-morpheme reading span tuple is the proxy
  signature. Top-1 misses split into `same_seg_errors` (same spans, different
  surface) and `diff_seg_errors` (different spans). Report
  `segmentation_gold = "proxy"`; never claim true gold boundaries.

### §2.4 Oracle decision: decode-level presence, not exhaustive search

The §17.3 exhaustive decoder is header-only test code
(`tests/exhaustive_decoder.hpp:1-7`), not linked into the CLI. A real
dictionary/grammar DFS is unbounded and would need a new C++ target. The sweep
is only 4 configs × 6 beams × 7 sentences; a high-recall `decode()` at beam 256
and nbest 1000 cheaply answers "is a gold surface reachable by production
search at this beam?". That is the oracle. Absence at the maximum beam is
`oracle_miss`, a coverage-or-search gap, never a ranking failure. Do not widen
beyond 256: the column must stay comparable across beams.

### §2.5 Output formats

`docs/phase5/eval/accuracy.json` (authoritative), `accuracy.csv` (one row per
config×beam), `accuracy.md` (rendered tables). JSON keys:

```json
{"schema":"eternitype.eval.accuracy.v1","generated_at":"...","binary":"...","model":"...",
 "data":{"input":"...","gold":"...","sentences":7,"gold_complete":true,"accepted_variants":11},
 "beams":[8,16,32,64,128,256],"nbest":10,"oracle_nbest":1000,
 "configs":[{"id":"A","rnn_weight":1.0,"linear_weight":0.0,"local_weight":1.0}],
 "rows":[{"config":"A","beam":8,"sentences":7,"evaluable":7,"gold_missing":0,"top1":0,
  "top5":1,"top10":1,"oracle":1,"cer_mean":0.0,"constraint_violations":0,
  "ranking_failures":1,"same_seg_errors":0,"diff_seg_errors":0,
  "per_sentence":[{"index":1,"input":"...","gold":["..."],"status":"ok","candidate_count":10,
   "rank":5,"top1_hit":false,"top5_hit":true,"top10_hit":true,"oracle_hit":true,"cer":0.0,
   "top1_surface":"...","segmentation":"proxy-diff"}]}]}
```

`perf.json` (authoritative), `perf.csv`, `perf.md`; rows are config×beam.
`per_sentence[]` carries `cp`, `nbest_count`, `warm_ms_mean/p50/min/max`,
`short_or_long`, `target_ms`, `observed_vs_target` (`pass`/`over`/`under`, no
recommendation). Row fields: `process_wall_ms`, `peak_rss_mb`, `cpu_user_ms`,
`cpu_sys_ms`; top-level: `cpu`, `logical_cpus`, `warmup`, `repeats`,
`schema="eternitype.eval.perf.v1"`.

`short_or_long`: short = ≤10 code points, long = >10, following
`docs/phase4/PERF_MEASUREMENT.md` F1's "plausibly up to ~10 cps" note; cp is
always printed so the user can reclassify. Targets are recorded, not
adjudicated (§19:744). Nbest dependence is read from `nbest_count`, Top-1/5/10
on the nbest=10 list, and the 1000-list oracle; §18 mandates no separate nbest
sweep.

## §4 File-by-file

### §4.1 `src/cli/cli.cpp` — additive `readings` + `normalized` JSON fields (prerequisite)

The mandated per-candidate violation check needs the readings; today JSON
exposes only surfaces (`src/cli/cli.cpp:109-120`, `:141-143`, `:169-170`).

- Add `#include "eternitype/normalize.h"` and `writeJsonReadings(...)` beside
  `writeJsonMorphemes`, emitting `toUtf8(engine.readingOf(rawInput, id))` per
  id (`readingOf` is public, `engine.h:76`; `toUtf8`, `normalize.h:33`).
- Pretty JSON: after `morphemes`, emit `"readings": [...]`; compact JSON: after
  `"morphemes":[...]`, emit `,"readings":[...]`. No flag, no behavior change;
  the field is always present, so older consumers keep working.
- **`normalized` (lead amendment, §9):** the JSON object also gains a
  top-level `"normalized": "..."` = `toUtf8(engine_normalize(rawInput))`
  (the public `jime::normalize` + `jime::toUtf8`, IMPLPLAN-1 pipeline). The
  harness's constraint check compares readings-concat against THIS field —
  never a Python-side re-normalization (NFKC does not perform kata→hira;
  a Python replication of the §7 pipeline is out of contract). Both JSON
  modes emit it after `input`.

### §4.2 `tests/cli_test.cpp`

Extend Unit14 case 7 (`tests/cli_test.cpp:244-269`) with
`CHECK(countOccurrences(output, "\"readings\":") == cands.size());` and one
assertion that the first candidate's readings concatenate to
`jime::toUtf8(jime::normalize(args.input))` (the E-suite invariant,
`tests/engine_test.cpp:64-81`). No ranking or surface is pinned.

### §4.3 `scripts/eval_gold.py` (new)

`parse_gold(path) -> list[GoldEntry]`; `GoldEntry(index, comments, variants,
derived_variants, evaluable)`. Skip blank lines; a line starting `#` is an
annotation attached to the next data line; a data line splits on the literal
`' / '` into accepted full-surface variants and increments the index. Derive
allowances only from two explicit patterns: `X or Y` in an annotation, and
`# surface form selection: X / Y / Z ・...`; when `X` occurs in an accepted
variant, add the Y/Z replacements. Stop at `・` (so `浮る` at `gold:11` is
never accepted) and ignore `# vocab...` lists. Reject a data-line/input-line
count mismatch unless `--allow-missing-gold` (then missing entries are
`evaluable=false`). `load_example(data_dir)` cross-checks ordering and reports
`gold_complete`.

### §4.4 `scripts/eval_common.py` (new)

- `CONFIGS`, `BEAMS`, `DEFAULT_NBEST`, `ORACLE_NBEST`.
- `run_engine(binary, model, reading, config, beam, nbest)` → parsed dict;
  exact argv from §2.1; raises on nonzero exit or non-JSON stdout.
- `start_stream(...)`, `convert_line(proc, reading)` → parsed dict + elapsed
  ns, for warm latency.
- `parse_candidates(obj)` → surfaces, morphemes, readings, scores; validates
  `len(readings) == len(morphemes)`.
- `normalize_for_check` (identity passthrough — the engine-emitted
  `normalized` field IS the baseline; no Python re-normalization, §4.1
  amendment), `levenshtein`, `best_match`,
  `seg_signature`, `span_class`, `constraint_violations`.
- `write_json`, `write_csv`, `write_markdown` (atomic replace; UTF-8, LF);
  `parse_args_common()`. No network, no shell scraping.

### §4.5 `scripts/eval_accuracy.py` (new)

For each config × beam: run the accuracy pass (`--nbest 10`) on all 7 inputs,
then the oracle pass (`--nbest 1000`); compute §2.3 metrics; aggregate; write
the three artifacts. `--self-test` generates a temporary wrong-gold directory
under `/tmp/opencode/` (never in the repo), reruns only the affected cases, and
asserts that the metrics can fail (§6.4). It also verifies that each oracle
list contains every Top-10 surface hit before reporting; a violation is a
harness error, not a quality result.

### §4.6 `scripts/eval_perf.py` (new)

For each config × beam: start one stdin engine, feed `warmup` full passes,
then `repeats` measured passes; time `convert_line` around write→readline;
record per-sentence mean/p50/min/max. Then one single-shot run of the longest
input records `process_wall_ms`, `peak_rss_mb` and CPU time. RSS uses the
kernel high-water method of `scripts/measure_rss.sh:58-66`
(`resource.getrusage`/`os.wait4`), never polling. `--quick` = A,C × beams
8/64/256 × repeats 3.

### §4.7 `docs/phase5/eval/` (new results directory)

Generated `accuracy.{json,csv,md}` and `perf.{json,csv,md}`; measurements, not
golden files, read by no test. No CMake change: both scripts run under
`python3`.

## §5 Provenance pins (verified by reading files)

### §5.1 Engine CLI and JSON

| Fact | Evidence |
|---|---|
| Binary/usage; weight flags and defaults 1.0/0.0/1.0 | `src/cli/main.cpp:28-35`; `src/cli/cli.cpp:204-260`; `include/eternitype/decoder.h:36-38` |
| β=0 skips linear re-rank; β≠0 re-ranks the decoded n-best | `src/engine/engine.cc:80-81`, `:96-113` |
| JSON = input + candidates{surface,morphemes,score,rnn_score,linear_score,local_score}; readings public but not emitted | `src/cli/cli.cpp:122-177`, `:109-120`; `include/eternitype/engine.h:76` |
| Stdin emits one compact JSON per line, flush per block | `src/cli/cli.cpp:284-296`; `include/eternitype/cli.h:51-56` |
| Model-header log is stderr; stdout is clean JSON | observed CLI run; `src/cli/main.cpp:36-59` |

### §5.2 Data format (docs/example)

| Fact | Evidence |
|---|---|
| `input` = 7 reading lines, UTF-8/LF; line 7 contains punctuation | `docs/example/input:1-7`; `wc -l` = 7 |
| `gold` = 14 lines: 7 `#` annotations immediately followed by 7 data lines | `docs/example/gold:1-14` |
| A data line may list full-surface variants split by `' / '`; the only such line has 2 | `docs/example/gold:12` |
| Gold is surface-only: no readings, boundaries or separator columns | `docs/example/gold:2,4,6,8,10,12,14` |
| Annotations are prose (`# vocab:`, `# surface form selection:`, `・`); `gold:3` names `綺麗な海` but the data line uses `きれいな海` | `docs/example/gold:1,3-4,5,7,9,11,13` |
| `output` is a 46-line reference dump, not gold and not 1:1 with inputs; grouping is ambiguous | `docs/example/output:1-46`; `wc -l` = 46 |
| Hand-check: input 1's gold `矩形選択領域` is rank 5; Top-1 is `く系選択領域` | `docs/example/gold:2`; `docs/example/input:1`; `docs/example/output:1,5` |
| Gold coverage complete: 7 data lines for 7 inputs; no `gold_missing` today | `docs/example/input:1-7`; `docs/example/gold:1-14` |

Gold is user-provided, never jumanpp-estimated (§18:704). Accepted variants
are the data-line forms plus the explicit `or`/surface-form-selection
allowances (`gold:3` adds `イルカが泳ぐ綺麗な海`; `gold:11` adds
`ごちゃごちゃ煩い親父` and `ごちゃごちゃ五月蠅い親父`). `# vocab` lists and the
negative `・` tail are never accepted.

### §5.3 Performance methodology

| Fact | Evidence |
|---|---|
| Warm measurement excludes model load; record CPU, cp, beam, nbest | `design.md:742`; PERF F5 |
| F5 shape: A/α=1, beam 64, nbest 10, warm | `docs/phase4/PERF_MEASUREMENT.md` F5 table |
| Peak RSS = `getrusage(RUSAGE_CHILDREN)` high-water, never polling | `scripts/measure_rss.sh:58-66`; PERF §F6 |
| Cold engine RSS ≈545.5 MB; stock ≈67 MB | `docs/phase4/PERF_MEASUREMENT.md` §F6 |
| §19 targets: 0% violation, 50 ms short, 200 ms long, nbest 10; revisable | `design.md:736-744` |

## §6 Verification and acceptance

These are scripts, not Catch2 tests. Acceptance is a recorded run.

1. **Static + parser**: `python3 -m py_compile scripts/eval_*.py`. Parsing
   `docs/example` yields 7 inputs, 7 evaluable sentences, `gold_complete=true`,
   11 accepted variants (8 data-line + 3 derived), and no `# vocab`/`浮る`
   acceptance. No comment line counts as a sentence.
2. **Accuracy sweep**: 4 configs × 6 beams = 24 rows × 7 per-sentence entries.
   Invariants: every row has `constraint_violations == 0` and
   `gold_missing == 0`; every `top10_hit` sentence also has `oracle_hit`;
   `top1 ≤ top5 ≤ top10 ≤ oracle` at the same config/beam. A breach stops the
   run as a harness bug. No aggregate is hand-edited.
3. **Hand-check**: input 1 (`くけいせんたくりょういき`) must show
   `矩形選択領域` as a Top-5/Top-10/oracle hit and Top-1 as `く系選択領域`
   under A/beam 8, matching `docs/example/output:1,5`. Compare the JSON, not a
   re-typed table.
4. **Wrong-gold (`--self-test`)**: replace sentence 1's gold with
   `絶対に存在しない候補` in a temporary copy; sentence 1's Top-1/5/10 and
   oracle must all go false, aggregates must drop by exactly one sentence, and
   sentences 2–7 must be unchanged. A metric that cannot fail here is rejected.
5. **Perf + regression**: `eval_perf.py --repeats 5` gives 24 rows;
   `process_wall_ms >> warm_ms` (load excluded from warm); `peak_rss_mb` is
   ~545 MB (F6, not the 803/986 MB probe figure); A/beam 64/
   `きょうはいしゃにいく` is near the F5 ~36 ms band. Values are
   observed-vs-target, not pins. Because §4.1 adds CLI output, run full `ctest`
   (14/14) and the CLI target; no scoring/decoder test may change.

## §7 Process

1. **Lead skeleton**: §4.1/§4.2 `readings` field + CLI assertion. Gates:
   BUILD-OK, ctest 14/14, one `readings` array per candidate.
2. **Parser delegate** (fresh): `scripts/eval_gold.py` + parser dry-run; report
   7/7/11 counts and annotation handling. Lead audits against §5.2.
3. **Accuracy delegate** (fresh): `eval_common.py` + `eval_accuracy.py`; full
   sweep and wrong-gold `--self-test`; write
   `Implementation_Notes.EvalAccuracy_GREEN.md` (command, row counts,
   invariants, hand-check). Lead audits the JSON invariants, not the prose.
4. **Perf delegate** (fresh): `eval_perf.py --repeats 5`; write
   `Implementation_Notes.EvalPerf_GREEN.md` (CPU, rows, RSS, F5/F6
   comparison). Lead audits that load time is excluded from warm latency and
   RSS uses the kernel high-water mark.
5. **Lead acceptance**: rerun both scripts; confirm §6.1–§6.5; record commands
   and artifact paths. Any deviation from §2/§5 stops the unit.

## §8 Out of scope

- Choosing A/B/C, the stock-like variant or a beam width; recommending a
  default; revising §19 targets. The harness reports; the user decides.
- Configuration D / Phase 6 context, prefix/fuzzy constraints, Phase B
  incremental features.
- Editing scoring, decoder, beam/widen policy, dictionary, model or ranking.
- Creating/editing gold; using jumanpp-estimated readings as gold; stock
  Juman++ comparison; re-training; UI.
- Treating `docs/example/output` as gold or as a regression pin.

## §9 Lead amendment record

- §2.3/§4.1/§4.4 amended at audit: the constraint-violation baseline is the
  engine-emitted top-level `normalized` JSON field, not a Python NFKC
  replication (NFKC performs no kata→hira; replicating the IMPLPLAN-1
  pipeline in Python was out of contract and fragile). `normalize_for_check`
  becomes a passthrough. This is additive CLI output, consistent with the
  §4.1 `readings` addition.
