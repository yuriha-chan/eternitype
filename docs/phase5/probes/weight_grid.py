"""Ad-hoc weight grid at beam 64 on docs/example (measurement only).

Reuses the committed harness helpers (scripts/eval_common.py, eval_gold.py).
Prints, per (alpha, beta): per-input top-1 surface and hit flags, plus counts.
"""
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
import eval_common as ec  # noqa: E402
import eval_gold as eg  # noqa: E402

BINARY = str(ROOT / "build/eternitype/eternitype")
MODEL = str(ROOT / "third_party/jumanpp/model/jumandic.jppmdl")
BEAM = 64
NBEST = 10


@dataclass(frozen=True)
class Cfg:
    id: str
    rnn_weight: float
    linear_weight: float
    local_weight: float


GRID = [Cfg("a{0:g}-b{1:g}".format(a, b), a, b, 1.0) for a, b in (
    (1.0, 0.0), (1.0, 0.05), (1.0, 0.1), (1.0, 0.2), (1.0, 0.5), (1.0, 1.0),
    (0.5, 1.0), (0.2, 1.0), (0.1, 1.0), (0.05, 1.0), (0.0176, 1.0),
)]


def main() -> int:
    readings, entries, complete = eg.load_example(str(ROOT / "docs/example"))
    accepted = [e.accepted_variants() for e in entries]
    print("inputs:", len(readings), "gold_complete:", complete)
    summary = []
    for cfg in GRID:
        proc = ec.start_stream(BINARY, MODEL, cfg, BEAM, NBEST)
        try:
            rows = []
            for i, reading in enumerate(readings):
                obj, _ = ec.convert_line(proc, reading)
                surfaces = ec.parse_candidates(obj).surfaces
                rank = None
                for idx, surface in enumerate(surfaces):
                    hit = surface in accepted[i]
                    if hit:
                        rank = idx + 1
                        break
                rows.append((surfaces[0] if surfaces else "", rank))
        finally:
            ec.close_stream(proc)
        top1 = sum(1 for r in rows if r[1] == 1)
        top5 = sum(1 for r in rows if r[1] is not None and r[1] <= 5)
        top10 = sum(1 for r in rows if r[1] is not None)
        summary.append((cfg.id, top1, top5, top10))
        print("==", cfg.id, "top1={0} top5={1} top10={2}".format(top1, top5, top10))
        for i, (surface, rank) in enumerate(rows):
            print("   [{0}] rank={1} {2}".format(i + 1, rank, surface))
    print("\nSUMMARY")
    for row in summary:
        print("{0:14s} top1={1} top5={2} top10={3}".format(*row))
    return 0


if __name__ == "__main__":
    sys.exit(main())
