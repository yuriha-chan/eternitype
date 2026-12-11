#!/usr/bin/env python3
"""Latency / RSS sweep for IMPLPLAN-19 (§4.6).

For every configuration × beam the script starts one stdin engine, feeds
``--warmup`` full passes over the dataset, then ``--repeats`` measured passes
and times each ``convert_line`` write→readline span. One single-shot run of the
longest input records process wall time, kernel high-water peak RSS and child
CPU time. Artifacts ``perf.json`` / ``perf.csv`` / ``perf.md`` are written
atomically. The script reports observed values against the §19 targets; it
never recommends a target, beam or configuration.
"""

from __future__ import annotations

import argparse
import json
import os
import platform
import statistics
import subprocess
import sys
import tempfile
import time
from datetime import datetime, timezone
from pathlib import Path
from typing import List, Optional, Sequence

sys.path.insert(0, str(Path(__file__).resolve().parent))

import eval_common as ec

SCHEMA = "eternitype.eval.perf.v1"
SHORT_MAX_CP = 10
SHORT_TARGET_MS = 50.0
LONG_TARGET_MS = 200.0
COMFORT_RATIO = 0.5
QUICK_CONFIGS = ("A", "C")
QUICK_BEAMS = (8, 64, 256)
QUICK_REPEATS = 3
CSV_COLUMNS = (
    "config", "beam", "sentences", "warmup", "repeats", "process_wall_ms",
    "peak_rss_mb", "cpu_user_ms", "cpu_sys_ms",
)


def _timestamp() -> str:
    return datetime.now(timezone.utc).isoformat(
        timespec="seconds").replace("+00:00", "Z")


def _cpu_name() -> str:
    try:
        with open("/proc/cpuinfo", "r", encoding="utf-8") as handle:
            for line in handle:
                if line.startswith("model name") or line.startswith("Model"):
                    _, _, value = line.partition(":")
                    if value.strip():
                        return value.strip()
    except OSError:
        pass
    return platform.processor() or platform.machine() or "unknown"


def _affinity_count() -> Optional[int]:
    getter = getattr(os, "sched_getaffinity", None)
    if getter is None:
        return None
    try:
        return len(getter(0))
    except OSError:
        return None


def _read_inputs(path: Path) -> List[str]:
    inputs: List[str] = []
    with path.open("r", encoding="utf-8") as handle:
        for raw_line in handle:
            line = raw_line.rstrip("\n")
            if line.strip():
                inputs.append(line.strip())
    return inputs


def _echo_ok(obj: dict, reading: str) -> None:
    if obj.get("input") != reading:
        raise ec.HarnessError(
            "engine echoed {0!r} for input {1!r}".format(
                obj.get("input"), reading))


def _sentence_class(cp: int) -> str:
    return "short" if cp <= SHORT_MAX_CP else "long"


def _target_ms(kind: str) -> float:
    return SHORT_TARGET_MS if kind == "short" else LONG_TARGET_MS


def _observed_vs_target(mean_ms: float, target_ms: float) -> str:
    if mean_ms > target_ms:
        return "over"
    # "under" reports large headroom (< half the target); purely observational.
    if mean_ms <= target_ms * COMFORT_RATIO:
        return "under"
    return "pass"


def _summarize(samples_ms: Sequence[float]) -> dict:
    if not samples_ms:
        raise ec.HarnessError("no latency samples collected")
    return {
        "warm_ms_mean": round(statistics.fmean(samples_ms), 3),
        "warm_ms_p50": round(statistics.median(samples_ms), 3),
        "warm_ms_min": round(min(samples_ms), 3),
        "warm_ms_max": round(max(samples_ms), 3),
    }


def _measure_stream(args, inputs: Sequence[str], config: ec.Config,
                    beam: int) -> List[dict]:
    proc = ec.start_stream(args.binary, args.model, config, beam, args.nbest)
    samples: List[List[float]] = [[] for _ in inputs]
    counts: List[List[int]] = [[] for _ in inputs]
    per_sentence: List[dict] = []
    try:
        for _ in range(args.warmup):
            for reading in inputs:
                obj, _ = ec.convert_line(proc, reading)
                _echo_ok(obj, reading)
        for _ in range(args.repeats):
            for offset, reading in enumerate(inputs):
                obj, elapsed_ns = ec.convert_line(proc, reading)
                _echo_ok(obj, reading)
                candidates = ec.parse_candidates(obj)
                samples[offset].append(elapsed_ns / 1_000_000.0)
                counts[offset].append(len(candidates.surfaces))
    except BaseException:
        ec.terminate_stream(proc)
        raise
    ec.close_stream(proc)

    for offset, reading in enumerate(inputs):
        if not samples[offset]:
            raise ec.HarnessError(
                "no measured samples for input {0}".format(offset + 1))
        unique_counts = set(counts[offset])
        if len(unique_counts) != 1:
            raise ec.HarnessError(
                "input {0}: varying nbest_count across repeats: {1}".format(
                    offset + 1, sorted(unique_counts)))
        cp = len(reading)
        kind = _sentence_class(cp)
        target = _target_ms(kind)
        entry = {
            "index": offset + 1,
            "input": reading,
            "cp": cp,
            "nbest_count": counts[offset][0],
            "short_or_long": kind,
            "target_ms": target,
        }
        entry.update(_summarize(samples[offset]))
        entry["observed_vs_target"] = _observed_vs_target(
            entry["warm_ms_mean"], target)
        per_sentence.append(entry)
    return per_sentence


def _single_shot(args, reading: str, config: ec.Config, beam: int) -> dict:
    argv = ec.engine_argv(
        args.binary, args.model, config, beam, args.nbest, reading)
    temp_root = Path("/tmp/opencode")
    temp_root.mkdir(parents=True, exist_ok=True)
    descriptor, out_name = tempfile.mkstemp(
        prefix="eval_perf_single_", suffix=".json", dir=str(temp_root))
    os.close(descriptor)
    try:
        sys.stdout.flush()
        sys.stderr.flush()
        start_ns = time.perf_counter_ns()
        try:
            with open(out_name, "wb") as out:
                proc = subprocess.Popen(
                    argv, stdout=out, stderr=subprocess.DEVNULL)
                _, status, usage = os.wait4(proc.pid, 0)
        except FileNotFoundError as exc:
            raise ec.HarnessError(
                "engine binary not found: {0}".format(argv[0])) from exc
        elapsed_ns = time.perf_counter_ns() - start_ns
        proc.returncode = os.waitstatus_to_exitcode(status)
        if proc.returncode != 0:
            raise ec.HarnessError(
                "single-shot engine exited {0} for {1!r}".format(
                    proc.returncode, reading))
        text = Path(out_name).read_text(encoding="utf-8").strip()
        if not text:
            raise ec.HarnessError(
                "single-shot engine produced no JSON for {0!r}".format(
                    reading))
        try:
            obj = json.loads(text)
        except json.JSONDecodeError as exc:
            raise ec.HarnessError(
                "single-shot engine stdout is not JSON: {0}".format(
                    exc)) from exc
        _echo_ok(obj, reading)
        ec.parse_candidates(obj)
        rss_kb = float(usage.ru_maxrss)
        if sys.platform == "darwin":
            rss_kb /= 1024.0
        return {
            "process_wall_ms": round(elapsed_ns / 1_000_000.0, 1),
            "peak_rss_mb": round(rss_kb / 1024.0, 1),
            "cpu_user_ms": round(usage.ru_utime * 1000.0, 1),
            "cpu_sys_ms": round(usage.ru_stime * 1000.0, 1),
        }
    finally:
        try:
            os.unlink(out_name)
        except OSError:
            pass


def _measure_row(args, inputs: Sequence[str], longest_offset: int,
                 config: ec.Config, beam: int) -> dict:
    per_sentence = _measure_stream(args, inputs, config, beam)
    single = _single_shot(args, inputs[longest_offset], config, beam)
    row = {
        "config": config.id,
        "beam": beam,
        "sentences": len(inputs),
    }
    row.update(single)
    row["per_sentence"] = per_sentence
    return row


def _render_markdown(document: dict) -> str:
    lines: List[str] = []
    lines.append("# Performance evaluation (IMPLPLAN-19 §22)")
    lines.append("")
    lines.append("- schema: `{0}`".format(document["schema"]))
    lines.append("- generated_at: `{0}`".format(document["generated_at"]))
    lines.append("- binary: `{0}`".format(document["binary"]))
    lines.append("- model: `{0}`".format(document["model"]))
    data = document["data"]
    lines.append(
        "- data: input `{0}` (sentences={1}; longest=#{2}, {3} cp)".format(
            data["input"], data["sentences"], data["longest_index"],
            data["longest_cp"]))
    cpus = document["logical_cpus"]
    lines.append(
        "- cpu: {0}; logical_cpus: os_cpu_count={1}, "
        "sched_getaffinity={2}".format(
            document["cpu"], cpus["os_cpu_count"],
            cpus["sched_getaffinity"]))
    lines.append(
        "- warmup={0}, repeats={1}, nbest={2}, beams {3}".format(
            document["warmup"], document["repeats"], document["nbest"],
            ", ".join(str(beam) for beam in document["beams"])))
    lines.append(
        "- targets: {0:g} ms short (≤{1} cp) / {2:g} ms long (>{1} cp); "
        "`observed_vs_target` is observational, never a "
        "recommendation".format(
            SHORT_TARGET_MS, SHORT_MAX_CP, LONG_TARGET_MS))
    lines.append("")
    lines.append(
        "Warm latency is the write→readline span of one stdin request after "
        "the warmup passes; model load is outside the measured span. The "
        "single-shot columns are one cold run of the longest input: wall time "
        "includes load, peak RSS is the kernel high-water mark, and CPU time "
        "is the child's user/system time.")
    lines.append("")
    lines.append("## Rows")
    lines.append("")
    lines.append(
        "| config | beam | process_wall_ms | peak_rss_mb | cpu_user_ms | "
        "cpu_sys_ms |")
    lines.append("|---|---|---|---|---|---|")
    for row in document["rows"]:
        lines.append(
            "| {0} | {1} | {2:.1f} | {3:.1f} | {4:.1f} | {5:.1f} |".format(
                row["config"], row["beam"], row["process_wall_ms"],
                row["peak_rss_mb"], row["cpu_user_ms"], row["cpu_sys_ms"]))
    lines.append("")
    lines.append("## Warm per sentence")
    lines.append("")
    lines.append(
        "| config | beam | # | cp | class | target_ms | nbest | mean_ms | "
        "p50_ms | min_ms | max_ms | observed |")
    lines.append("|---|---|---|---|---|---|---|---|---|---|---|---|")
    for row in document["rows"]:
        for item in row["per_sentence"]:
            lines.append(
                "| {0} | {1} | {2} | {3} | {4} | {5:g} | {6} | {7:.2f} | "
                "{8:.2f} | {9:.2f} | {10:.2f} | {11} |".format(
                    row["config"], row["beam"], item["index"], item["cp"],
                    item["short_or_long"], item["target_ms"],
                    item["nbest_count"], item["warm_ms_mean"],
                    item["warm_ms_p50"], item["warm_ms_min"],
                    item["warm_ms_max"], item["observed_vs_target"]))
    lines.append("")
    return "\n".join(lines)


def _run(args) -> int:
    data_dir = ec.resolve_path(args.data)
    input_path = data_dir / "input"
    inputs = _read_inputs(input_path)
    if not inputs:
        raise ec.HarnessError("no inputs found in {0}".format(input_path))
    longest_offset = max(range(len(inputs)), key=lambda i: len(inputs[i]))

    rows: List[dict] = []
    total = len(args.config_list) * len(args.beam_list)
    completed = 0
    for config in args.config_list:
        for beam in args.beam_list:
            row = _measure_row(
                args, inputs, longest_offset, config, beam)
            rows.append(row)
            completed += 1
            print(
                "row {0}/{1} config={2} beam={3} wall_ms={4:.1f} "
                "rss_mb={5:.1f}".format(
                    completed, total, config.id, beam,
                    row["process_wall_ms"], row["peak_rss_mb"]),
                file=sys.stderr)

    document = {
        "schema": SCHEMA,
        "generated_at": _timestamp(),
        "binary": args.binary,
        "model": args.model,
        "data": {
            "input": str(Path(args.data) / "input"),
            "sentences": len(inputs),
            "longest_index": longest_offset + 1,
            "longest_cp": len(inputs[longest_offset]),
        },
        "cpu": _cpu_name(),
        "logical_cpus": {
            "os_cpu_count": os.cpu_count(),
            "sched_getaffinity": _affinity_count(),
        },
        "warmup": args.warmup,
        "repeats": args.repeats,
        "beams": list(args.beam_list),
        "nbest": args.nbest,
        "configs": [
            {
                "id": config.id,
                "rnn_weight": config.rnn_weight,
                "linear_weight": config.linear_weight,
                "local_weight": config.local_weight,
            }
            for config in args.config_list
        ],
        "rows": rows,
    }

    out_dir = ec.resolve_path(args.out)
    ec.write_json(out_dir / "perf.json", document)
    csv_rows = []
    for row in rows:
        csv_rows.append([
            row["config"], row["beam"], row["sentences"], args.warmup,
            args.repeats, row["process_wall_ms"], row["peak_rss_mb"],
            row["cpu_user_ms"], row["cpu_sys_ms"],
        ])
    ec.write_csv(out_dir / "perf.csv", CSV_COLUMNS, csv_rows)
    ec.write_markdown(out_dir / "perf.md", _render_markdown(document))

    print(
        "wrote {0} rows to {1} (schema={2})".format(
            len(rows), out_dir, SCHEMA))
    return 0


def _main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="IMPLPLAN-19 latency/RSS sweep (design §22).")
    parser.add_argument(
        "--warmup", type=int, default=2,
        help="full warmup passes before measurement (default: %(default)s)")
    parser.add_argument(
        "--repeats", type=int, default=5,
        help="measured passes (default: %(default)s)")
    parser.add_argument(
        "--quick", action="store_true",
        help="A,C × beams 8/64/256 × repeats 3")
    args = ec.parse_args_common(argv, parser)
    if args.warmup < 0:
        parser.error("--warmup must be non-negative")
    if args.repeats < 1:
        parser.error("--repeats must be at least 1")
    if args.quick:
        args.config_list = [ec.CONFIGS_BY_ID[config_id]
                            for config_id in QUICK_CONFIGS]
        args.beam_list = list(QUICK_BEAMS)
        args.repeats = QUICK_REPEATS
    try:
        return _run(args)
    except ec.HarnessError as exc:
        print("eval_perf: harness error: {0}".format(exc), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(_main())
