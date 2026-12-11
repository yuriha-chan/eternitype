# Implementation Notes — IMPLPLAN-19 §4.3 `scripts/eval_gold.py` (GREEN)

Scope: parser stage only. No `eval_common.py` / `eval_accuracy.py` /
`eval_perf.py`; no `src/`, `include/`, `tests/`, CMake or `docs/example/*`
changes. Pure stdlib (Python 3.11), module import has no side effects.

## Gate (recorded run)

```
$ python3 -m py_compile scripts/eval_gold.py && python3 scripts/eval_gold.py
[1] evaluable=True accepted=1 derived=[]
[2] evaluable=True accepted=2 derived=['イルカが泳ぐ綺麗な海']
[3] evaluable=True accepted=1 derived=[]
[4] evaluable=True accepted=1 derived=[]
[5] evaluable=True accepted=1 derived=[]
[6] evaluable=True accepted=4 derived=['ごちゃごちゃ煩い親父', 'ごちゃごちゃ五月蠅い親父']
[7] evaluable=True accepted=1 derived=[]
totals: inputs=7 evaluable=7 gold_complete=True accepted_variants=11 (data=8 derived=3)
```

Matches §6.1 / §5.2: 7 inputs, 7 evaluable, `gold_complete=True`, 11 accepted
variants (8 data-line + 3 derived). Additional assertions confirmed that no
`# vocab` annotation item is accepted, `浮る` (the `・` tail) is not accepted,
`イルカが泳ぐ綺麗な海` is derived for input 2, and input 6 derives exactly
`ごちゃごちゃ煩い親父` and `ごちゃごちゃ五月蠅い親父`.

## Derivation logic

Blank lines are skipped; `#` lines are collected as annotations for the next
data line. Each data line splits on the literal `' / '` into accepted variants.
Two annotation patterns add derived allowances: an `X or Y` occurrence takes the
whitespace token immediately before `or` as `X` and immediately after as `Y`,
and a `surface form selection:` list is truncated at `・` then split on `' / '`
with the first form as `X` and the remaining forms as `Y`. When `X` is a
substring of an accepted data-line variant, `variant.replace(X, Y)` is added for
each `Y`. Everything else in annotations (notably `# vocab` prose and the `・`
negative tail) is ignored, so `浮る` is never accepted. Derived variants are
deduplicated against the data-line variants and against each other.

## Judgment calls

- `GoldEntry.comments` stores each annotation with the leading `#` and
  surrounding whitespace stripped; `variants`/`derived_variants` are the raw
  full-surface strings.
- `parse_gold(path, *, input_count=None, allow_missing_gold=False)` keeps the
  required `parse_gold(path)` call shape while exposing the §4.3
  `--allow-missing-gold` concept as a keyword parameter (the CLI flag belongs to
  a later stage).
- A shortfall of data lines vs input lines raises `ValueError` unless
  `allow_missing_gold=True`, in which case missing indices are appended as
  `GoldEntry(..., variants=[], derived_variants=[], evaluable=False)`. Surplus
  data lines always raise (there is no "missing gold" direction for extras).
- `load_example(data_dir)` reads `input`, passes its line count to `parse_gold`,
  verifies entry indices are 1..N in order, and sets `gold_complete` only when
  every input has an evaluable entry.
- Tokens for the `X or Y` pattern are taken as whitespace-delimited words; this
  is sufficient for the single pinned occurrence (`きれいな海 or 綺麗な海`) and
  avoids scanning arbitrary prose.
- The dry-run's `--data` default resolves `docs/example` relative to the repo
  root via `__file__`, so the script works from any CWD.

## Deviation from §4.3

None. The data does not contradict the §5.2 pins; no forcing was needed.
