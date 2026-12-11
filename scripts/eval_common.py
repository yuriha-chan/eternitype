#!/usr/bin/env python3
"""Shared engine runner, parser and metric helpers for IMPLPLAN-19 (§4.4).

The module owns the single engine invocation shape (§2.1), the streaming
stdin runner used for warm calls, candidate/constraint parsing, the
segmentation proxy, and the atomic artifact writers. It is importable with
no side effects and performs no scoring, normalization or ranking of its own:
the engine-emitted ``normalized`` field is the constraint baseline.
"""

from __future__ import annotations

import argparse
import csv
import io
import json
import os
import subprocess
import tempfile
import time
from dataclasses import dataclass
from pathlib import Path
from typing import List, Optional, Sequence, Tuple

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_BINARY = "build/eternitype/eternitype"
DEFAULT_MODEL = "third_party/jumanpp/model/jumandic.jppmdl"
DEFAULT_DATA = "docs/example"
DEFAULT_OUT = "docs/phase5/eval"


class HarnessError(RuntimeError):
    """The harness cannot trust its own measurement."""


@dataclass(frozen=True)
class Config:
    id: str
    rnn_weight: float
    linear_weight: float
    local_weight: float


CONFIGS: List[Config] = [
    Config("A", 1.0, 0.0, 1.0),
    Config("B", 0.0, 1.0, 1.0),
    Config("C", 1.0, 1.0, 1.0),
    Config("C-stock", 0.0176, 1.0, 1.0),
]
CONFIGS_BY_ID = {config.id: config for config in CONFIGS}
BEAMS = [8, 16, 32, 64, 128, 256]
DEFAULT_NBEST = 10
ORACLE_NBEST = 1000


def resolve_path(path) -> Path:
    """Resolve a CLI path against the repo root when it is relative."""
    candidate = Path(path)
    if candidate.is_absolute():
        return candidate
    return REPO_ROOT / candidate


def _format_weight(value: float) -> str:
    return repr(float(value))


def engine_argv(binary, model, config: Config, beam: int, nbest: int,
                reading: Optional[str] = None) -> List[str]:
    argv = [
        str(resolve_path(binary)),
        "--model", str(resolve_path(model)),
        "--beam", str(int(beam)),
        "--nbest", str(int(nbest)),
        "--rnn-weight", _format_weight(config.rnn_weight),
        "--linear-weight", _format_weight(config.linear_weight),
        "--local-weight", _format_weight(config.local_weight),
        "--json",
    ]
    if reading is not None:
        argv.append(reading)
    return argv


def _preview(text: str, limit: int = 400) -> str:
    text = text.strip()
    if len(text) <= limit:
        return text
    return text[:limit] + "..."


def _parse_stdout(stdout: str, argv: Sequence[str]) -> dict:
    text = stdout.strip()
    if not text:
        raise HarnessError(
            "engine produced no JSON on stdout: {0}".format(" ".join(argv)))
    try:
        obj = json.loads(text)
    except json.JSONDecodeError as exc:
        raise HarnessError(
            "engine stdout is not JSON ({0}): {1}".format(
                exc, _preview(text))) from exc
    if not isinstance(obj, dict) or not isinstance(obj.get("candidates"), list):
        raise HarnessError(
            "engine JSON lacks a candidates list: {0}".format(_preview(text)))
    return obj


def run_engine(binary, model, reading: str, config: Config, beam: int,
               nbest: int, *, timeout: Optional[float] = None) -> dict:
    """One single-shot engine call with the explicit §2.1 argv."""
    argv = engine_argv(binary, model, config, beam, nbest, reading)
    try:
        proc = subprocess.run(
            argv, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True, encoding="utf-8", timeout=timeout)
    except FileNotFoundError as exc:
        raise HarnessError(
            "engine binary not found: {0}".format(argv[0])) from exc
    except subprocess.TimeoutExpired as exc:
        raise HarnessError(
            "engine timed out after {0}s: {1}".format(
                timeout, " ".join(argv))) from exc
    if proc.returncode != 0:
        raise HarnessError(
            "engine exited {0} for {1!r}: {2}".format(
                proc.returncode, reading, _preview(proc.stderr)))
    return _parse_stdout(proc.stdout, argv)


def start_stream(binary, model, config: Config, beam: int,
                 nbest: int) -> subprocess.Popen:
    """Start one stdin engine (model loaded once, compact JSONL output)."""
    argv = engine_argv(binary, model, config, beam, nbest)
    try:
        proc = subprocess.Popen(
            argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL, text=True, encoding="utf-8", bufsize=1)
    except FileNotFoundError as exc:
        raise HarnessError(
            "engine binary not found: {0}".format(argv[0])) from exc
    if proc.stdin is None or proc.stdout is None:
        raise HarnessError("stdin engine pipes are not available")
    return proc


def convert_line(proc: subprocess.Popen, reading: str) -> Tuple[dict, int]:
    """Write one reading to a stream engine and read one JSON line.

    Returns ``(parsed_obj, elapsed_ns)``. ``elapsed_ns`` covers the
    write→readline span, which is what the warm-latency measurement needs.
    """
    if proc.stdin is None or proc.stdout is None:
        raise HarnessError("stdin stream is not usable")
    start_ns = time.perf_counter_ns()
    try:
        proc.stdin.write(reading + "\n")
        proc.stdin.flush()
    except (BrokenPipeError, ValueError) as exc:
        raise HarnessError(
            "stdin engine closed before accepting a line") from exc
    line = proc.stdout.readline()
    elapsed_ns = time.perf_counter_ns() - start_ns
    if line == "":
        raise HarnessError(
            "stdin engine closed without output (exit {0})".format(
                proc.poll()))
    return _parse_stdout(line, ["<stdin>"]), elapsed_ns


def close_stream(proc: subprocess.Popen, timeout: float = 120.0) -> None:
    """Close stdin, drain stdout, and require a clean exit."""
    if proc.stdin is not None:
        try:
            proc.stdin.close()
        except (BrokenPipeError, ValueError):
            pass
    extra = ""
    if proc.stdout is not None:
        extra = proc.stdout.read()
        proc.stdout.close()
    try:
        returncode = proc.wait(timeout=timeout)
    except subprocess.TimeoutExpired as exc:
        proc.kill()
        proc.wait()
        raise HarnessError("stdin engine did not exit after EOF") from exc
    if returncode != 0:
        raise HarnessError(
            "stdin engine exited {0} after EOF".format(returncode))
    if extra.strip():
        raise HarnessError(
            "stdin engine produced unexpected extra output: {0}".format(
                _preview(extra)))


def terminate_stream(proc: subprocess.Popen) -> None:
    """Best-effort cleanup for a stream engine that already failed."""
    if proc.poll() is None:
        proc.kill()
    try:
        proc.wait(timeout=30.0)
    except subprocess.TimeoutExpired:
        pass
    for stream in (proc.stdin, proc.stdout):
        try:
            if stream is not None:
                stream.close()
        except OSError:
            pass


@dataclass
class Candidates:
    input: str
    normalized: str
    surfaces: List[str]
    morphemes: List[List[str]]
    readings: List[List[str]]
    scores: List[float]


def parse_candidates(obj: dict) -> Candidates:
    """Validate one engine JSON object and split it per candidate."""
    if not isinstance(obj, dict):
        raise HarnessError("engine JSON is not an object")
    raw = obj.get("candidates")
    if not isinstance(raw, list):
        raise HarnessError("engine JSON lacks a candidates list")
    normalized = obj.get("normalized")
    if not isinstance(normalized, str):
        raise HarnessError("engine JSON lacks the normalized field")
    input_text = obj.get("input")
    if not isinstance(input_text, str):
        raise HarnessError("engine JSON lacks the input field")

    surfaces: List[str] = []
    morphemes: List[List[str]] = []
    readings: List[List[str]] = []
    scores: List[float] = []
    for position, candidate in enumerate(raw, start=1):
        if not isinstance(candidate, dict):
            raise HarnessError(
                "candidate {0} is not an object".format(position))
        surface = candidate.get("surface")
        morphs = candidate.get("morphemes")
        reads = candidate.get("readings")
        if not isinstance(surface, str):
            raise HarnessError(
                "candidate {0} has no surface".format(position))
        if not isinstance(morphs, list) or not all(
                isinstance(item, str) for item in morphs):
            raise HarnessError(
                "candidate {0} has invalid morphemes".format(position))
        if not isinstance(reads, list) or not all(
                isinstance(item, str) for item in reads):
            raise HarnessError(
                "candidate {0} has invalid readings".format(position))
        if len(reads) != len(morphs):
            raise HarnessError(
                "candidate {0}: {1} readings for {2} morphemes".format(
                    position, len(reads), len(morphs)))
        surfaces.append(surface)
        morphemes.append(list(morphs))
        readings.append(list(reads))
        scores.append(candidate.get("score"))
    return Candidates(input_text, normalized, surfaces, morphemes, readings,
                      scores)


def normalize_for_check(text: str) -> str:
    """Identity seam: the engine-emitted ``normalized`` is the baseline."""
    return text


def levenshtein(left: str, right: str) -> int:
    """Code-point Levenshtein distance."""
    if left == right:
        return 0
    if not left:
        return len(right)
    if not right:
        return len(left)
    previous = list(range(len(right) + 1))
    for i, left_char in enumerate(left, start=1):
        current = [i]
        for j, right_char in enumerate(right, start=1):
            cost = 0 if left_char == right_char else 1
            current.append(min(
                previous[j] + 1,
                current[j - 1] + 1,
                previous[j - 1] + cost,
            ))
        previous = current
    return previous[-1]


def best_match(text: str, variants: Sequence[str]) -> Tuple[str, int]:
    """Nearest non-empty accepted variant and its code-point distance."""
    candidates = [variant for variant in variants if variant]
    if not candidates:
        raise ValueError("no non-empty accepted variants")
    best = min(candidates,
               key=lambda variant: (levenshtein(text, variant),
                                    len(variant), variant))
    return best, levenshtein(text, best)


def seg_signature(readings: Sequence[str]) -> Tuple[int, ...]:
    """Per-morpheme reading spans as cumulative code-point endpoints."""
    spans: List[int] = []
    total = 0
    for reading in readings:
        total += len(reading)
        spans.append(total)
    return tuple(spans)


def span_class(reference: Sequence[int], other: Sequence[int]) -> str:
    return "same" if tuple(reference) == tuple(other) else "diff"


def constraint_violations(obj: dict) -> int:
    """Candidates whose concatenated readings differ from ``normalized``."""
    parsed = parse_candidates(obj)
    baseline = normalize_for_check(parsed.normalized)
    violations = 0
    for readings in parsed.readings:
        if "".join(readings) != baseline:
            violations += 1
    return violations


def _atomic_write(path, text: str) -> None:
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temp_path = tempfile.mkstemp(
        prefix=path.name + ".", suffix=".tmp", dir=str(path.parent))
    try:
        with os.fdopen(descriptor, "w", encoding="utf-8",
                       newline="\n") as handle:
            handle.write(text)
        os.chmod(temp_path, 0o644)
        os.replace(temp_path, path)
    except BaseException:
        try:
            os.unlink(temp_path)
        except OSError:
            pass
        raise


def write_json(path, data) -> None:
    _atomic_write(path, json.dumps(data, ensure_ascii=False, indent=2) + "\n")


def write_csv(path, header: Sequence[str], rows) -> None:
    buffer = io.StringIO()
    writer = csv.writer(buffer, lineterminator="\n")
    writer.writerow(list(header))
    for row in rows:
        writer.writerow(list(row))
    _atomic_write(path, buffer.getvalue())


def write_markdown(path, text: str) -> None:
    if not text.endswith("\n"):
        text += "\n"
    _atomic_write(path, text)


def parse_config_ids(text: str) -> List[Config]:
    ids = [part.strip() for part in text.split(",") if part.strip()]
    if not ids:
        raise ValueError("--configs is empty")
    if len(set(ids)) != len(ids):
        raise ValueError("--configs contains duplicate ids: {0}".format(text))
    configs: List[Config] = []
    for config_id in ids:
        if config_id not in CONFIGS_BY_ID:
            raise ValueError(
                "unknown config id {0!r} (choose from {1})".format(
                    config_id, ", ".join(CONFIGS_BY_ID)))
        configs.append(CONFIGS_BY_ID[config_id])
    return configs


def parse_beams(text: str) -> List[int]:
    beams: List[int] = []
    for part in text.split(","):
        part = part.strip()
        if not part:
            continue
        try:
            beam = int(part)
        except ValueError as exc:
            raise ValueError(
                "invalid beam width {0!r}".format(part)) from exc
        if beam < 1:
            raise ValueError("beam widths must be positive: {0}".format(part))
        beams.append(beam)
    if not beams:
        raise ValueError("--beams is empty")
    if len(set(beams)) != len(beams):
        raise ValueError("--beams contains duplicates: {0}".format(text))
    return beams


def parse_args_common(argv: Optional[Sequence[str]] = None,
                      parser: Optional[argparse.ArgumentParser] = None
                      ) -> argparse.Namespace:
    """Shared CLI surface of the evaluation scripts (§2.1)."""
    if parser is None:
        parser = argparse.ArgumentParser(
            description="IMPLPLAN-19 evaluation harness")
    parser.add_argument("--binary", default=DEFAULT_BINARY,
                        help="engine binary (default: %(default)s)")
    parser.add_argument("--model", default=DEFAULT_MODEL,
                        help="model path (default: %(default)s)")
    parser.add_argument("--data", default=DEFAULT_DATA,
                        help="dataset directory (default: %(default)s)")
    parser.add_argument("--out", default=DEFAULT_OUT,
                        help="artifact directory (default: %(default)s)")
    parser.add_argument("--configs",
                        default=",".join(config.id for config in CONFIGS),
                        help="comma-separated config ids")
    parser.add_argument("--beams",
                        default=",".join(str(beam) for beam in BEAMS),
                        help="comma-separated beam widths")
    parser.add_argument("--nbest", type=int, default=DEFAULT_NBEST)
    parser.add_argument("--oracle-nbest", type=int, default=ORACLE_NBEST)
    args = parser.parse_args(list(argv) if argv is not None else None)
    if args.nbest < 1:
        parser.error("--nbest must be positive")
    if args.oracle_nbest < args.nbest:
        parser.error("--oracle-nbest must be at least --nbest")
    try:
        args.config_list = parse_config_ids(args.configs)
        args.beam_list = parse_beams(args.beams)
    except ValueError as exc:
        parser.error(str(exc))
    return args
