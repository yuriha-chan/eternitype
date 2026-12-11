#!/usr/bin/env python3
"""Gold dataset parser for the IMPLPLAN-19 evaluation harness (IMPLPLAN-19 §4.3).

``parse_gold(path)`` reads a gold file whose data lines are full-surface
accepted variants split by the literal ``' / '``; preceding ``#`` lines are
annotations attached to the next data line. ``load_example(data_dir)`` pairs
the gold entries with the input readings and reports whether the gold is
complete. Both functions are side-effect free, so this module is importable.

The module is not a test; acceptance is the recorded dry-run under
``if __name__ == "__main__":``.
"""

from __future__ import annotations

import argparse
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, List, Optional, Tuple

VARIANTS_SEPARATOR = " / "
SURFACE_SELECTION_MARKER = "surface form selection:"
DERIVED_STOP = "・"


@dataclass
class GoldEntry:
    index: int
    comments: List[str]
    variants: List[str]
    derived_variants: List[str]
    evaluable: bool

    def accepted_variants(self) -> List[str]:
        return list(self.variants) + list(self.derived_variants)


def _strip_comment_marker(line: str) -> str:
    text = line.lstrip()
    if text.startswith("#"):
        text = text[1:]
    return text.strip()


def _or_allowances(text: str, variants: Iterable[str]) -> List[str]:
    derived: List[str] = []
    for match in re.finditer(r"\bor\b", text):
        left = text[: match.start()].rstrip()
        right = text[match.end() :].lstrip()
        x_tokens = left.split()
        y_tokens = right.split()
        if not x_tokens or not y_tokens:
            continue
        x = x_tokens[-1]
        y = y_tokens[0]
        if not x or not y:
            continue
        for variant in variants:
            if x in variant:
                derived.append(variant.replace(x, y))
    return derived


def _surface_selection_allowances(text: str, variants: Iterable[str]) -> List[str]:
    if SURFACE_SELECTION_MARKER not in text:
        return []
    selected = text.split(SURFACE_SELECTION_MARKER, 1)[1]
    selected = selected.split(DERIVED_STOP, 1)[0]
    forms = [part.strip() for part in selected.split(VARIANTS_SEPARATOR)]
    forms = [form for form in forms if form]
    if len(forms) < 2:
        return []
    x = forms[0]
    derived: List[str] = []
    for y in forms[1:]:
        for variant in variants:
            if x in variant:
                derived.append(variant.replace(x, y))
    return derived


def _derive_variants(comments: Iterable[str], variants: Iterable[str]) -> List[str]:
    variants = list(variants)
    derived: List[str] = []
    for comment in comments:
        derived.extend(_or_allowances(comment, variants))
        derived.extend(_surface_selection_allowances(comment, variants))
    seen = set(variants)
    unique: List[str] = []
    for candidate in derived:
        if candidate not in seen:
            seen.add(candidate)
            unique.append(candidate)
    return unique


def _read_gold_entries(path: Path) -> List[GoldEntry]:
    entries: List[GoldEntry] = []
    pending_comments: List[str] = []
    index = 0
    with path.open("r", encoding="utf-8") as handle:
        for raw_line in handle:
            line = raw_line.rstrip("\n")
            if not line.strip():
                continue
            if line.lstrip().startswith("#"):
                pending_comments.append(_strip_comment_marker(line))
                continue
            index += 1
            variants = [part.strip() for part in line.split(VARIANTS_SEPARATOR)]
            variants = [variant for variant in variants if variant]
            derived = _derive_variants(pending_comments, variants)
            entries.append(
                GoldEntry(
                    index=index,
                    comments=list(pending_comments),
                    variants=variants,
                    derived_variants=derived,
                    evaluable=bool(variants),
                )
            )
            pending_comments = []
    return entries


def parse_gold(
    path,
    *,
    input_count: Optional[int] = None,
    allow_missing_gold: bool = False,
) -> List[GoldEntry]:
    """Parse a gold file into ordered :class:`GoldEntry` records (IMPLPLAN-19 §4.3).

    ``input_count`` enables the data-line/input-line count check used by
    ``load_example``. A shortfall is an error unless ``allow_missing_gold`` is
    true, in which case the absent entries are appended as ``evaluable=False``.
    Surplus data lines are always an error.
    """
    entries = _read_gold_entries(Path(path))
    if input_count is not None and len(entries) != input_count:
        if len(entries) < input_count and allow_missing_gold:
            for missing_index in range(len(entries) + 1, input_count + 1):
                entries.append(
                    GoldEntry(
                        index=missing_index,
                        comments=[],
                        variants=[],
                        derived_variants=[],
                        evaluable=False,
                    )
                )
        else:
            raise ValueError(
                "gold/input line count mismatch: {0} gold data lines, "
                "{1} input lines".format(len(entries), input_count)
            )
    return entries


def _read_inputs(path: Path) -> List[str]:
    inputs: List[str] = []
    with path.open("r", encoding="utf-8") as handle:
        for raw_line in handle:
            line = raw_line.rstrip("\n")
            if line.strip():
                inputs.append(line.strip())
    return inputs


def load_example(
    data_dir,
    *,
    allow_missing_gold: bool = False,
) -> Tuple[List[str], List[GoldEntry], bool]:
    """Load ``input`` and ``gold`` from ``data_dir`` (IMPLPLAN-19 §4.3).

    Returns ``(inputs, gold_entries, gold_complete)``. Ordering is cross-checked
    against the input line count; ``gold_complete`` is true only when every
    input has an evaluable gold entry.
    """
    data_dir = Path(data_dir)
    inputs = _read_inputs(data_dir / "input")
    entries = parse_gold(
        data_dir / "gold",
        input_count=len(inputs),
        allow_missing_gold=allow_missing_gold,
    )
    for expected, entry in enumerate(entries, start=1):
        if entry.index != expected:
            raise ValueError(
                "gold ordering mismatch at position {0}: index {1}".format(
                    expected, entry.index
                )
            )
    gold_complete = len(entries) == len(inputs) and all(
        entry.evaluable for entry in entries
    )
    return inputs, entries, gold_complete


def _default_data_dir() -> Path:
    return Path(__file__).resolve().parent.parent / "docs" / "example"


def _main(argv: Optional[Iterable[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description="Dry-run the IMPLPLAN-19 gold parser against docs/example."
    )
    parser.add_argument(
        "--data",
        default=str(_default_data_dir()),
        help="directory containing input and gold (default: docs/example)",
    )
    parser.add_argument(
        "--allow-missing-gold",
        action="store_true",
        help="treat inputs without gold data lines as non-evaluable",
    )
    args = parser.parse_args(list(argv) if argv is not None else None)

    inputs, entries, gold_complete = load_example(
        args.data, allow_missing_gold=args.allow_missing_gold
    )

    total_accepted = 0
    total_data = 0
    total_derived = 0
    evaluable = 0
    for entry in entries:
        accepted = len(entry.variants) + len(entry.derived_variants)
        total_accepted += accepted
        total_data += len(entry.variants)
        total_derived += len(entry.derived_variants)
        if entry.evaluable:
            evaluable += 1
        print(
            "[{0}] evaluable={1} accepted={2} derived={3}".format(
                entry.index,
                entry.evaluable,
                accepted,
                entry.derived_variants,
            )
        )

    print(
        "totals: inputs={0} evaluable={1} gold_complete={2} "
        "accepted_variants={3} (data={4} derived={5})".format(
            len(inputs),
            evaluable,
            gold_complete,
            total_accepted,
            total_data,
            total_derived,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(_main())
