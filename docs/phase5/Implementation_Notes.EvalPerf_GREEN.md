# Implementation Notes — IMPLPLAN-19 §4.6 performance harness (GREEN)

Scope: `scripts/eval_perf.py` only. It imports `scripts/eval_common.py`
(`CONFIGS`, `BEAMS`, `start_stream`, `convert_line`, `close_stream`,
`terminate_stream`, `parse_candidates`, `engine_argv`, `write_json`,
`write_csv`, `write_markdown`, `parse_args_common`) and does not modify it.
No `src/`, `include/`, `tests/`, CMake, `docs/example/*`, `eval_gold.py` or
`eval_accuracy.py` change. Python 3.11, stdlib only, no network.

## Gate (recorded run)

```
$ python3 -m py_compile scripts/eval_perf.py
$ python3 scripts/eval_perf.py \
    --binary build/eternitype/eternitype \
    --model third_party/jumanpp/model/jumandic.jppmdl \
    --data docs/example --out docs/phase5/eval \
    --repeats 5 --warmup 2
...
real 9m51.399s  user 9m14.389s  sys 0m21.011s
```

Exit 0. One stdin engine per config×beam row (4 × 6 = 24 processes), each fed
2 full warmup passes over the 7 inputs and then 5 measured passes timed around
`convert_line` (write→readline). After the warm passes, one cold single-shot
run of input #5 (29 code points, the longest) records `process_wall_ms`,
`peak_rss_mb` and `cpu_user_ms`/`cpu_sys_ms`. Full stderr log:
`/tmp/opencode/eval_perf_full.log` (outside the repo).

`--quick` smoke (same binary/model/data, output to `/tmp/opencode/perf_quick`):
A,C × beams 8/64/256 × repeats 3, 6 rows, 2m27s. Confirms the override rule.

## Artifacts and row counts

- `docs/phase5/eval/perf.json` — schema `eternitype.eval.perf.v1`, 24 rows ×
  7 `per_sentence` entries = 168 entries. Top level: `cpu`,
  `logical_cpus` (`os_cpu_count`, `sched_getaffinity`), `warmup=2`,
  `repeats=5`, `beams=[8,16,32,64,128,256]`, `nbest=10`, the four configs with
  α/β/γ, and `data` (`input`, `sentences=7`, `longest_index=5`,
  `longest_cp=29`). 74,350 bytes.
- `docs/phase5/eval/perf.csv` — 25 lines: header + 24 config×beam rows.
- `docs/phase5/eval/perf.md` — 214 lines: row table + 168-line per-sentence
  warm table.
- All three are UTF-8 with LF only (0 CR bytes), written through
  `eval_common`'s atomic replace; no temporary file remains.

Structural validation (direct JSON read): 24 rows, 168 per-sentence entries,
every required row and per-sentence key present, `min ≤ p50 ≤ max` and mean
inside `[min,max]` for every entry, `short_or_long` and `target_ms` agree with
`cp` for every entry, `observed_vs_target` is one of the three labels.

## CPU

`cpu` = `Intel Core Processor (Skylake, IBRS, no TSX)` (from
`/proc/cpuinfo`). `logical_cpus.os_cpu_count = 2`,
`logical_cpus.sched_getaffinity = 2`.

## Load excluded from warm latency

`process_wall_ms` ranges 6856.6–9503.9 ms across rows; the longest-input warm
mean ranges 21.92–1417.54 ms. The smallest wall/warm ratio is 6.30×
(C-stock/128: 8933.2 / 1417.5); A/64 is 7094.6 / 272.3 = 26.1×. The cold
single-shot wall is dominated by model load (child CPU user 6.49–8.39 s), and
the measured warm spans do not include load: startup is absorbed by warmup
pass 1, and measurement starts after two full warmup passes.

## Peak RSS (kernel high-water)

Each single-shot child is reaped with `os.wait4`, whose `rusage` reports that
child's own `ru_maxrss` (KB → MB). This is the kernel high-water method of
`scripts/measure_rss.sh:58-66`, not a poll; per-child `wait4` also prevents
earlier rows' maxima from leaking through cumulative `RUSAGE_CHILDREN`.

- A/beam 64 on the longest input: **541.1 MB**.
- The 16 rows at beams 8–64 plus B/128 and B/256: 541.1–575.9 MB.
- 6 rows at beams 128/256 for A, C, C-stock: 701.8–740.7 MB.
- No row reaches the probe-inflated 803/986 MB figures.

The ~545 MB F6 figure is reproducible today with the repo's own script:
`bash scripts/measure_rss.sh` (beam 64, nbest 10, きょうはいしゃにいく)
reports `peak_rss_mb=541.5`, `process_wall_ms=7114.7`. Independent
fresh-process checks on input #5 reproduce the elevated rows outside this
harness: A/64 541.2, A/128 721.3, A/256 712.6, C/128 714.8, C/256 715.0,
B/128 548.1, B/256 576.9 MB. The step between beam 64 and beam 128 correlates
with the widen rerun that the decoder starts when unique surfaces < nbest on
this 29-cp input; B (α=0, β=1) widens differently and stays at 548–577 MB. The
allocation source inside the decoder is outside this unit's scope.

## §6.5 F5 comparison (observed, not forced)

F5 provenance: `docs/phase3/probes/probe_latency_run_post12.log:11` —
きょうはいしゃにいく, 10 cp, nbest 10, beam 64, mean 36.109 ms, fin/dec 64.

That sentence is not in `docs/example/input`, so it is not a perf row. The
seven dataset readings are 12, 13, 15, 23, 29, 13 and 14 code points; every
per-sentence row is therefore `long` with `target_ms=200`, and the §19 50 ms
short target (≤10 cp) is defined but unexercised by this dataset. The F5
sentence was measured out-of-band with the same `start_stream`/`convert_line`
loop (2 warmup + 5 measured, A/beam 64):

| command shape | candidates | mean ms (trial 1 / 2) | p50 ms (trial 1 / 2) | range ms |
|---|---|---|---|---|
| nbest 10 | 10 | 121.28 / 115.99 | 120.29 / 116.21 | 110.84–130.86 |
| nbest 9 | 9 | 116.23 | — | one trial |
| nbest 8 | 8 | 39.47 | — | one trial |
| nbest 5 | 5 | 43.29 / 36.70 | 41.80 / 36.28 | 35.82–50.72 |
| beam 128, nbest 10 | 10 | 77.91 / 90.48 | 78.23 / 91.65 | 75.43–94.39 |

Observation: at beam 64 this sentence yields 8 unique surfaces, so nbest 9/10
cross the widen trigger and rerun at beam 128 (fin/dec 192);
39.5 ms (beam 64, nbest 8) + roughly 78 ms (beam 128) ≈ 117 ms, matching the
nbest-10 mean. F5's 36.11 ms had fin/dec 64, i.e. no widen. The F5 ~36 ms band
is reproduced by the no-widen decode (nbest 5/8: 36.7–43.3 ms), while the
mandated nbest-10 path measures ~111–121 ms because of the widen rerun. The
current engine returns 8 unique surfaces at beam 64 where the F5 probe
reported at least 10; this unit measures that effect but does not isolate its
cause. Recorded as observed: no target was revised and no widening, scoring or
ranking change is proposed.

## Judgment calls

- `observed_vs_target` semantics are not defined by §2.5 beyond the three
  labels. Rule used: `over` when the warm mean exceeds `target_ms`; `under`
  when it is at most half of `target_ms` (large headroom); `pass` otherwise.
  It is a reporting label derived from the measured mean, never a
  recommendation; the 0.5 ratio is a presentation threshold, not a metric.
  Label counts over the 168 entries: under 101, pass 42, over 25.
- The single-shot run is per config×beam row (the §2.5 row fields) and uses
  the longest dataset input, #5 at 29 cp.
- `--quick` overrides `--configs`, `--beams` and `--repeats` with
  A,C / 8,64,256 / 3; `--warmup` and `--nbest` keep their values (defaults 2
  and 10).
- Input reading skips blank lines and strips surrounding whitespace, matching
  `eval_gold._read_inputs`, so accuracy and perf consume the same readings.
- `nbest_count` must be identical across repeats for a sentence; a variation
  raises a harness error instead of being averaged.
- The single-shot stdout is parsed and validated (input echo,
  `parse_candidates`), but its candidate list is not otherwise used; RSS and
  CPU come from `wait4`'s `rusage`, wall time from `perf_counter_ns` around
  spawn→reap.
- `logical_cpus` carries both required counts as named fields
  (`os_cpu_count`, `sched_getaffinity`); affinity degrades to `null` on
  platforms without `sched_getaffinity`.
- Perf has no `--self-test`; §6.5 defines none.

## Deviations

None from the §2/§5 contracts or methodology: schema, argv shape, stdin warm
path, single-shot longest input, `os.wait4` kernel high-water RSS, `--quick`
rule and atomic UTF-8/LF artifacts all follow the plan.

Two observations for Lead, both recorded and reproducible rather than forced:

1. `docs/example/input` contains no sentence at ≤10 code points, so the §19
   50 ms short target is not exercised by the sweep, and the §6.5 F5 sentence
   きょうはいしゃにいく is absent from the dataset (it exists only in the
   Phase 4 probe set). The comparison above is therefore out-of-band.
2. Peak RSS is ~541 MB at beams 8–64 (F6 band) but 702–741 MB at beams
   128/256 when the longest input triggers widening; the ~545 MB figure is
   confirmed for the F6 command shape and no row approaches 803/986 MB.
