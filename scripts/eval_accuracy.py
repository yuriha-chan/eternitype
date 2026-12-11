#!/usr/bin/env python3
"""Reading→surface accuracy sweep for IMPLPLAN-19 (§4.5).

For every configuration × beam the script runs one accuracy pass
(``--nbest 10``) and one oracle pass (``--nbest 1000``) over the dataset,
computes the §2.3 metrics, checks the §6.2 invariants, and writes
``accuracy.json`` / ``accuracy.csv`` / ``accuracy.md``. ``--self-test``
corrupts sentence 1's gold in a temporary copy under ``/tmp/opencode/`` and
requires the metrics to fail there (§6.4).
"""

from __future__ import annotations

import argparse
import shutil
import sys
import tempfile
from datetime import datetime, timezone
from pathlib import Path
from typing import List, Sequence

sys.path.insert(0, str(Path(__file__).resolve().parent))

import eval_common as ec
from eval_gold import load_example

SCHEMA = "eternitype.eval.accuracy.v1"
SELF_TEST_VARIANT = "絶対に存在しない候補"
SENTENCE_FIELDS = (
    "rank", "top1_hit", "top5_hit", "top10_hit", "oracle_hit", "cer",
    "top1_surface", "segmentation",
)
CSV_COLUMNS = (
    "config", "beam", "sentences", "evaluable", "gold_missing", "top1",
    "top5", "top10", "oracle", "cer_mean", "constraint_violations",
    "ranking_failures", "same_seg_errors", "diff_seg_errors",
)


def _timestamp() -> str:
    return datetime.now(timezone.utc).isoformat(
        timespec="seconds").replace("+00:00", "Z")


def _fraction(hits: int, denominator: int) -> float:
    if denominator == 0:
        return 0.0
    return round(hits / denominator, 6)


def _run_pass(binary, model, inputs: Sequence[str], config: ec.Config,
              beam: int, nbest: int) -> List[dict]:
    proc = ec.start_stream(binary, model, config, beam, nbest)
    results: List[dict] = []
    try:
        for reading in inputs:
            obj, _ = ec.convert_line(proc, reading)
            if obj.get("input") != reading:
                raise ec.HarnessError(
                    "engine echoed {0!r} for input {1!r}".format(
                        obj.get("input"), reading))
            results.append(obj)
    except BaseException:
        ec.terminate_stream(proc)
        raise
    ec.close_stream(proc)
    if len(results) != len(inputs):
        raise ec.HarnessError(
            "engine returned {0} results for {1} inputs".format(
                len(results), len(inputs)))
    return results


def _oracle_proxy_readings(oracle: ec.Candidates,
                           accepted: Sequence[str]):
    for surface, readings in zip(oracle.surfaces, oracle.readings):
        if surface in accepted:
            return readings
    return None


def _evaluate_row(config: ec.Config, beam: int, inputs: Sequence[str],
                  entries, accuracy_objects: Sequence[dict],
                  oracle_objects: Sequence[dict]) -> dict:
    per_sentence: List[dict] = []
    evaluable_count = 0
    violations = 0
    same_seg_errors = 0
    diff_seg_errors = 0
    ranking_failures = 0
    cer_values: List[float] = []

    for offset, (reading, entry, accuracy_obj, oracle_obj) in enumerate(
            zip(inputs, entries, accuracy_objects, oracle_objects)):
        accuracy = ec.parse_candidates(accuracy_obj)
        oracle = ec.parse_candidates(oracle_obj)
        violations += ec.constraint_violations(accuracy_obj)
        violations += ec.constraint_violations(oracle_obj)

        accepted = entry.accepted_variants()
        evaluable = entry.evaluable and bool(accepted)
        top1_surface = accuracy.surfaces[0] if accuracy.surfaces else ""
        rank = None
        top1_hit = top5_hit = top10_hit = oracle_hit = False
        cer = None
        segmentation = "gold_missing"
        status = "ok" if evaluable else "gold_missing"

        if evaluable:
            evaluable_count += 1
            for position, surface in enumerate(accuracy.surfaces, start=1):
                if surface in accepted:
                    rank = position
                    break
            top1_hit = rank == 1
            top5_hit = rank is not None and rank <= 5
            top10_hit = rank is not None and rank <= 10
            oracle_hit = any(surface in accepted for surface in oracle.surfaces)
            variant, distance = ec.best_match(top1_surface, accepted)
            cer = distance / len(variant)
            cer_values.append(cer)
            if top1_hit:
                segmentation = "hit"
            elif oracle_hit:
                proxy_readings = _oracle_proxy_readings(oracle, accepted)
                proxy_signature = ec.seg_signature(proxy_readings or ())
                top1_signature = ec.seg_signature(
                    accuracy.readings[0] if accuracy.readings else ())
                label = ec.span_class(top1_signature, proxy_signature)
                segmentation = "proxy-" + label
                if label == "same":
                    same_seg_errors += 1
                else:
                    diff_seg_errors += 1
            else:
                segmentation = "no-oracle"
            if oracle_hit and not top1_hit:
                ranking_failures += 1

        per_sentence.append({
            "index": entry.index,
            "input": reading,
            "gold": accepted,
            "status": status,
            "candidate_count": len(accuracy.surfaces),
            "rank": rank,
            "top1_hit": top1_hit,
            "top5_hit": top5_hit,
            "top10_hit": top10_hit,
            "oracle_hit": oracle_hit,
            "cer": cer,
            "top1_surface": top1_surface,
            "segmentation": segmentation,
        })

    def hits(field: str) -> int:
        return sum(1 for item in per_sentence if item[field])

    top1_hits = hits("top1_hit")
    top5_hits = hits("top5_hit")
    top10_hits = hits("top10_hit")
    oracle_hits = hits("oracle_hit")
    cer_mean = round(sum(cer_values) / len(cer_values), 6) if cer_values else 0.0

    return {
        "config": config.id,
        "beam": beam,
        "sentences": len(per_sentence),
        "evaluable": evaluable_count,
        "gold_missing": len(per_sentence) - evaluable_count,
        "top1": _fraction(top1_hits, evaluable_count),
        "top5": _fraction(top5_hits, evaluable_count),
        "top10": _fraction(top10_hits, evaluable_count),
        "oracle": _fraction(oracle_hits, evaluable_count),
        "cer_mean": cer_mean,
        "constraint_violations": violations,
        "ranking_failures": ranking_failures,
        "same_seg_errors": same_seg_errors,
        "diff_seg_errors": diff_seg_errors,
        "per_sentence": per_sentence,
    }


def _check_row_invariants(row: dict) -> None:
    label = "config={0} beam={1}".format(row["config"], row["beam"])
    if row["constraint_violations"] != 0:
        raise ec.HarnessError(
            "{0}: {1} constraint violations (expected 0)".format(
                label, row["constraint_violations"]))
    if row["gold_missing"] != 0:
        raise ec.HarnessError(
            "{0}: gold_missing={1} (expected 0)".format(
                label, row["gold_missing"]))
    if len(row["per_sentence"]) != row["sentences"]:
        raise ec.HarnessError(
            "{0}: per_sentence length mismatch".format(label))
    counts = {
        field: sum(1 for item in row["per_sentence"] if item[field])
        for field in ("top1_hit", "top5_hit", "top10_hit", "oracle_hit")
    }
    if not (counts["top1_hit"] <= counts["top5_hit"] <=
            counts["top10_hit"] <= counts["oracle_hit"]):
        raise ec.HarnessError(
            "{0}: top1/top5/top10/oracle not monotonic: {1}".format(
                label, counts))
    for item in row["per_sentence"]:
        if item["top10_hit"] and not item["oracle_hit"]:
            raise ec.HarnessError(
                "{0}: sentence {1} is a Top-10 hit but absent from the "
                "oracle list".format(label, item["index"]))


def _write_wrong_gold(source_dir, target_dir: Path) -> None:
    source_dir = ec.resolve_path(source_dir)
    target_dir.mkdir(parents=True, exist_ok=True)
    input_text = (source_dir / "input").read_text(encoding="utf-8")
    (target_dir / "input").write_text(
        input_text, encoding="utf-8", newline="\n")
    lines = (source_dir / "gold").read_text(
        encoding="utf-8").splitlines(keepends=True)
    replaced = False
    output: List[str] = []
    for line in lines:
        body = line.rstrip("\r\n")
        suffix = line[len(body):]
        if (not replaced and body.strip()
                and not body.lstrip().startswith("#")):
            output.append(SELF_TEST_VARIANT + suffix)
            replaced = True
        else:
            output.append(line)
    if not replaced:
        raise ec.HarnessError("self-test: no gold data line to corrupt")
    (target_dir / "gold").write_text(
        "".join(output), encoding="utf-8", newline="\n")


def _self_test(args, inputs: Sequence[str], rows: Sequence[dict]) -> None:
    baseline = None
    for row in rows:
        first = row["per_sentence"][0]
        if all(first[field] for field in
               ("top1_hit", "top5_hit", "top10_hit", "oracle_hit")):
            baseline = row
            break
    if baseline is None:
        raise ec.HarnessError(
            "self-test: no row has sentence 1 as a Top-1/5/10 and oracle "
            "hit, so an aggregate drop of one sentence cannot be verified")

    config = ec.CONFIGS_BY_ID[baseline["config"]]
    beam = baseline["beam"]
    print("self-test: baseline row config={0} beam={1} (sentence 1 hits "
          "top1/top5/top10/oracle)".format(config.id, beam))

    temp_root = Path("/tmp/opencode")
    temp_root.mkdir(parents=True, exist_ok=True)
    temp_dir = Path(tempfile.mkdtemp(
        prefix="eval_accuracy_selftest_", dir=str(temp_root)))
    try:
        _write_wrong_gold(args.data, temp_dir)
        wrong_inputs, wrong_entries, wrong_complete = load_example(temp_dir)
        if list(wrong_inputs) != list(inputs):
            raise ec.HarnessError(
                "self-test: temporary input copy differs from the source")
        if not wrong_complete:
            raise ec.HarnessError(
                "self-test: temporary gold is not complete")
        wrong_accuracy = _run_pass(
            args.binary, args.model, wrong_inputs, config, beam, args.nbest)
        wrong_oracle = _run_pass(
            args.binary, args.model, wrong_inputs, config, beam,
            args.oracle_nbest)
        wrong_row = _evaluate_row(
            config, beam, wrong_inputs, wrong_entries,
            wrong_accuracy, wrong_oracle)

        first = wrong_row["per_sentence"][0]
        still_hit = [
            field for field in
            ("top1_hit", "top5_hit", "top10_hit", "oracle_hit")
            if first[field]
        ]
        if still_hit:
            raise ec.HarnessError(
                "self-test: sentence 1 still hits {0} under impossible "
                "gold".format(", ".join(still_hit)))

        for before, after in zip(baseline["per_sentence"][1:],
                                 wrong_row["per_sentence"][1:]):
            for field in SENTENCE_FIELDS:
                if before[field] != after[field]:
                    raise ec.HarnessError(
                        "self-test: sentence {0} changed with irrelevant "
                        "gold ({1}: {2!r} -> {3!r})".format(
                            after["index"], field, before[field],
                            after[field]))

        for metric, field in (
                ("top1", "top1_hit"), ("top5", "top5_hit"),
                ("top10", "top10_hit"), ("oracle", "oracle_hit")):
            before_count = sum(
                1 for item in baseline["per_sentence"] if item[field])
            after_count = sum(
                1 for item in wrong_row["per_sentence"] if item[field])
            if before_count - after_count != 1:
                raise ec.HarnessError(
                    "self-test: aggregate {0} dropped by {1} hits, expected "
                    "exactly 1".format(metric, before_count - after_count))

        print("self-test: OK — sentence 1 top1/top5/top10/oracle all false; "
              "aggregates drop by exactly one; sentences 2-7 unchanged")
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


def _render_markdown(document: dict) -> str:
    lines: List[str] = []
    lines.append("# Accuracy evaluation (IMPLPLAN-19 §22)")
    lines.append("")
    lines.append("- schema: `{0}`".format(document["schema"]))
    lines.append("- generated_at: `{0}`".format(document["generated_at"]))
    lines.append("- binary: `{0}`".format(document["binary"]))
    lines.append("- model: `{0}`".format(document["model"]))
    data = document["data"]
    lines.append(
        "- data: input `{0}`, gold `{1}` (sentences={2}, "
        "gold_complete={3}, accepted_variants={4})".format(
            data["input"], data["gold"], data["sentences"],
            str(data["gold_complete"]).lower(), data["accepted_variants"]))
    lines.append(
        "- accuracy nbest={0}, oracle nbest={1}, beams {2}".format(
            document["nbest"], document["oracle_nbest"],
            ", ".join(str(beam) for beam in document["beams"])))
    lines.append("")
    lines.append(
        "Top-1/5/10 and oracle are fractions of evaluable sentences. CER is "
        "code-point Levenshtein between Top-1 and the nearest accepted "
        "variant, divided by that variant's length. `seg` uses the first "
        "oracle-list candidate with an accepted surface as the proxy path.")
    lines.append("")
    lines.append("## Rows")
    lines.append("")
    lines.append(
        "| config | beam | evaluable | gold_missing | top1 | top5 | top10 | "
        "oracle | cer_mean | violations | ranking_fail | same_seg | "
        "diff_seg |")
    lines.append(
        "|---|---|---|---|---|---|---|---|---|---|---|---|---|")
    for row in document["rows"]:
        lines.append(
            "| {0} | {1} | {2} | {3} | {4:.4f} | {5:.4f} | {6:.4f} | "
            "{7:.4f} | {8:.4f} | {9} | {10} | {11} | {12} |".format(
                row["config"], row["beam"], row["evaluable"],
                row["gold_missing"], row["top1"], row["top5"], row["top10"],
                row["oracle"], row["cer_mean"], row["constraint_violations"],
                row["ranking_failures"], row["same_seg_errors"],
                row["diff_seg_errors"]))
    lines.append("")
    lines.append("## Per sentence")
    lines.append("")
    lines.append(
        "| config | beam | # | status | candidates | rank | top1 | top5 | "
        "top10 | oracle | cer | top1_surface | seg |")
    lines.append("|---|---|---|---|---|---|---|---|---|---|---|---|---|")
    for row in document["rows"]:
        for item in row["per_sentence"]:
            cer = "-" if item["cer"] is None else "{0:.3f}".format(item["cer"])
            rank = "-" if item["rank"] is None else str(item["rank"])
            lines.append(
                "| {0} | {1} | {2} | {3} | {4} | {5} | {6} | {7} | {8} | "
                "{9} | {10} | {11} | {12} |".format(
                    row["config"], row["beam"], item["index"],
                    item["status"], item["candidate_count"], rank,
                    int(item["top1_hit"]), int(item["top5_hit"]),
                    int(item["top10_hit"]), int(item["oracle_hit"]), cer,
                    item["top1_surface"], item["segmentation"]))
    lines.append("")
    return "\n".join(lines)


def _run(args) -> int:
    data_dir = ec.resolve_path(args.data)
    inputs, entries, gold_complete = load_example(data_dir)
    accepted_variants = sum(
        len(entry.accepted_variants()) for entry in entries)

    rows: List[dict] = []
    total = len(args.config_list) * len(args.beam_list)
    completed = 0
    for config in args.config_list:
        for beam in args.beam_list:
            accuracy_objects = _run_pass(
                args.binary, args.model, inputs, config, beam, args.nbest)
            oracle_objects = _run_pass(
                args.binary, args.model, inputs, config, beam,
                args.oracle_nbest)
            row = _evaluate_row(
                config, beam, inputs, entries, accuracy_objects,
                oracle_objects)
            _check_row_invariants(row)
            rows.append(row)
            completed += 1
            print(
                "row {0}/{1} config={2} beam={3} top1={4:.4f} top5={5:.4f} "
                "top10={6:.4f} oracle={7:.4f} violations={8}".format(
                    completed, total, config.id, beam, row["top1"],
                    row["top5"], row["top10"], row["oracle"],
                    row["constraint_violations"]),
                file=sys.stderr)

    document = {
        "schema": SCHEMA,
        "generated_at": _timestamp(),
        "binary": args.binary,
        "model": args.model,
        "data": {
            "input": str(Path(args.data) / "input"),
            "gold": str(Path(args.data) / "gold"),
            "sentences": len(inputs),
            "gold_complete": gold_complete,
            "accepted_variants": accepted_variants,
        },
        "beams": list(args.beam_list),
        "nbest": args.nbest,
        "oracle_nbest": args.oracle_nbest,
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
    ec.write_json(out_dir / "accuracy.json", document)
    csv_rows = []
    for row in rows:
        csv_rows.append([
            row["config"], row["beam"], row["sentences"], row["evaluable"],
            row["gold_missing"], row["top1"], row["top5"], row["top10"],
            row["oracle"], row["cer_mean"], row["constraint_violations"],
            row["ranking_failures"], row["same_seg_errors"],
            row["diff_seg_errors"],
        ])
    ec.write_csv(out_dir / "accuracy.csv", CSV_COLUMNS, csv_rows)
    ec.write_markdown(out_dir / "accuracy.md", _render_markdown(document))

    print(
        "wrote {0} rows to {1} (schema={2})".format(
            len(rows), out_dir, SCHEMA))

    if args.self_test:
        _self_test(args, inputs, rows)
    return 0


def _main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="IMPLPLAN-19 accuracy/oracle sweep (design §22).")
    parser.add_argument(
        "--self-test", action="store_true",
        help="corrupt sentence 1's gold in a temporary copy and require the "
             "metrics to fail (§6.4)")
    args = ec.parse_args_common(argv, parser)
    try:
        return _run(args)
    except ec.HarnessError as exc:
        print("eval_accuracy: harness error: {0}".format(exc),
              file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(_main())
