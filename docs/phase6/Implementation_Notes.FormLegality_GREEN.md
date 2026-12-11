# Implementation Notes — Form Legality GREEN (Unit 21, Phase 6)

Task: `docs/phase6/SPEC-GREEN-21-form-legality.md`; binding plan
`docs/phase6/IMPLPLAN-21-form-legality.md`.

Status: **STOPPED at GREEN verification.** The source implementation is
faithful to IMPLPLAN-21 §4, the generated table reproduces the pinned
counts and passes `--check`, and the form-legality/decoder suites are green.
Two frozen behaviours fail, and both are reported here instead of being
worked around:

1. `FL-LIVE` (`tests/engine_test.cpp:763`, `REQUIRE(bad != nullptr)`) — the
   `切れ(63236) → い(58)` chain is pruned from the beam by its own intended
   host penalty, so it is not among the returned candidates. SEARCH FINDING.
2. `E-C18` (`tests/engine_test.cpp:515`) — a pre-existing stem-penalised
   candidate entered the top 10 because form penalties shifted other
   candidates down; its accumulated decoder `score` differs from
   `expectedScore()` in the last bits. Existing-test regression.

No test or plan file was edited. No git commit was made.

---

## 1. Files changed

- `src/dictionary/form_legality.cpp` — full §4.1 implementation.
- `src/dictionary/form_table_data.cpp` — regenerated from
  `docs/phase5/illegit-forms.json` (never hand-edited).
- `scripts/gen_form_table.py` — new generator (§3.6/§4.9).
- `src/decoder/adapters.cpp` — `DictionaryCells::cell` (§4.6).
- `src/decoder/beam_decoder.cpp` — transition accounting (§4.4) and
  completion charge (§4.5); `runSearch` receives the optional pointers.
- `src/engine/engine.cc` — construct `FormLegality` + `DictionaryCells`,
  pass them to the decoder (§4.7).

Not changed in this phase (already correct from the skeleton): `CMakeLists.txt`,
`include/eternitype/form_legality.h`, `include/eternitype/decoder.h`,
`include/eternitype/adapters.h`. §4.8 needed no CMake change: every
`beam_decoder.cpp` target already lists both new sources and
`eternitype_form_legality_test` already exists.

## 2. Generated table

`python3 scripts/gen_form_table.py` output:

```
records: 2488
host_rows: 29
host_attachments: 632
licences: 144
```

`python3 scripts/gen_form_table.py --check` exits 0.

The generator validates schema `eternitype.illegit.v1`, 100 lexemes, 2488
non-host records, 29 `id == -1` host rows, 632 attached records, verdict
counts 2217/18/182/71, 32 licence-bearing rows, 144 licences with verdict
counts 143 `legit` / 1 `suppressed`, unique lexeme triples/record ids/licence
surfaces, non-empty host classes on every host lexeme, and agreement of every
JSON `conjType`/`conjForm` id/name pair with the committed
`jumandic_ids.cc` table. It aborts on any of the 19 host-class strings other
than the closed expansion set.

Ordering/format: records ascending numeric id; licences grouped by record id
and sorted by UTF-8 surface bytes; host rows indexed by ascending
`(baseform, pos, subpos)` UTF-8 order; host classes sorted by
`(pos, conjType, conjForm, acceptsSplitTe)`; attachments ascending record id;
fixed `u` suffixes, LF newlines, no timestamps/environment/model access.

## 3. Implementation notes / judgment calls

- `classPenalty` returns 0/2/4/10 for legit/discouraged/suppressed/illegit and
  `kIllegitPenalty` for unreachable enum values.
- `record()` binary-searches `kRecords` by id and overlays `hostRow` from a
  second binary search over `kHostAttachments`. Misses return a default
  `FormRecordView{}`. `hostRow()` returns `HostRowView{}` out of range.
- `hostMatches()` applies the exact-`て` split fallback only to classes with
  `acceptsSplitTe`; otherwise it matches `pos`, `kAnyConjType`-or-equal
  `conjType`, and exact `conjForm`.
- Decoder accounting follows §4.4 exactly: entry charge for
  non-licence-bearing candidates; host charge only for host-row candidates
  with a previous morpheme; deferred predecessor resolved by candidate
  **surface** bytes (synthetic ids included); the `local` term fed into the
  existing op order `((total + α·rnn) + β·linear) + γ·local − tr.penalty`.
- Completion (§4.5) charges a deferred final row once, without checking its
  licences. Judgment call: the plan's pseudo-code reassigns
  `candidate.score = hyp.total + gamma * finalLocal`; I wrote the equivalent
  additive form (`candidate.local_score += finalLocal; candidate.score +=
  gamma * finalLocal;` only when `finalLocal != 0`). This is arithmetically
  identical for the non-zero case and keeps the null-pointer path
  byte-identical (avoids a `-0.0f + 0.0f` sign edge).
- `DictionaryCells::cell` copies `Morpheme::pos/conjType/conjForm`; synthetic
  ids return `MorphemeCell{}`.
- Engine constructs a per-call `FormLegality` (cheap view over static arrays)
  and `DictionaryCells`, both outliving `decode()`.

## 4. Verification (BUILD_EXIT = 0 gate)

```
python3 scripts/gen_form_table.py                 -> 2488/29/632/144, exit 0
python3 scripts/gen_form_table.py --check         -> exit 0
cmake --build build/eternitype -j 2               -> exit 0
eternitype_form_legality_test                     -> 9/9 cases, 3179 assertions, exit 0
eternitype_decoder_test                           -> 37/37 cases, 274 assertions, exit 0
eternitype_engine_test                            -> 26/28 cases, 1378/1380 assertions, exit 2
ctest --test-dir build/eternitype                 -> 14/15 targets pass, exit 8
eternitype CLI live input                         -> exit 0
```

The only failing `ctest` target is `eternitype_engine_test`.

## 5. STOP findings

### 5.1 FL-LIVE: the bad chain is pruned, so `bad == nullptr`

Failure: `tests/engine_test.cpp:763` `REQUIRE(bad != nullptr)`, i.e. no
returned candidate at beam 512 / nbest 256 contains the adjacent records
`63236 → 58`.

Cause (faithful §4 consequence): record `58` (`い`, `いる` 語幹) is attached
to host row 1 (`テ形 of any verb`, form 14). The predecessor `63236` (`切れ`,
command form) does not match. The transition `切れ → い` therefore pays the
host mismatch `−10` during expansion, so the chain loses 10 nats of running
score and is evicted before completion. It is not a completion-only penalty
that could be inspected after the fact: §4.4/CR-2 apply the host charge at the
transition, and the beam prunes on that running total. The successor `なう`
(`16296`, also host-attached via `ない`) adds a second host mismatch, per
§6.3's optional `い → なう` check.

Evidence from the live input `いるかがおよぐきれいなうみ` at beam 512:

- Gold surface (unsplit `きれいな`), returned rank 40:
  `イルカが泳ぐきれいな海`, morphemes
  `[イルカ, が, 泳ぐ, きれい, な, 海]`,
  `score -1.38668`, `rnn -20.7774`, `linear -1.02099`, `local 0`.
- Split-gold surface, returned rank 59:
  `イルカが泳ぐ切れいな海`, morphemes
  `[イルカ, が, 泳ぐ, 切れ, い, な, 海]` (different `切れ`/`い` records),
  `score -1.72648`, `rnn -28.995`, `linear -1.21617`, `local 0`.
- First returned `切れい` surface, rank 35:
  `イルカが泳ぐ切れい無う味`, `score -1.24719`, `rnn -28.6426`,
  `linear -0.743081`, `local 0`.
- At nbest 2000 (beam 512) **every** returned candidate has
  `local_score == 0`; 167 candidates contain adjacent surfaces `切れ`/`い`,
  but none carries the `63236 → 58` records or any form penalty. This
  confirms the `63236 → 58` chain is pruned rather than merely ranked below
  the n-best cut.

Because no `bad` candidate exists to compare, the intended
`bad->local_score < cleanGold->local_score` assertion cannot be evaluated.
The test's width/n-best was calibrated in RED (CR-14/CR-15) against the
pre-penalty ranking; after the penalty takes effect the target chain is
suppressed. This is a search-coverage finding, not an implementation defect
in the §4 accounting.

### 5.2 E-C18: existing score-composition case regresses

Failure: `tests/engine_test.cpp:515`, input `きょうはいしゃにいく`,
`CHECK(c.score == expectedScore(c, explicitBetaZero))`; the displayed values
are both `-13.26984f` but are not bit-equal. `explicitBetaZero` has
`linear_weight == 0`, so `ConversionEngine::convert` returns the decoder's
accumulated score without the re-rank.

The candidate is `今日は行車に行く` (`[今日, は, 行, 車, に, 行く]`) with the
pre-existing stem `local_score == -3` (`rnn ≈ -10.2698`). Its `score` is the
per-transition accumulation `((… + α·rnn) + γ·local)`; `expectedScore()` is
`α·rnn_score + γ·local_score`. Those associativity orders differ in the last
bits once a local term is non-zero. This candidate is not a table lexeme; it
entered the top 10 only because form penalties pushed other candidates below
it. Verified by temporarily removing the engine wiring: with the two-argument
decoder, `E-C18` passes 167/167; with the §4.7 wiring it fails. Fixing the
equality would require changing the pinned op order or recomputing `score`
on the β = 0 early-return path, both outside §4 and both effectively
test-tailoring, so it is reported instead.

## 6. Outstanding / decisions for Lead

- `FL-LIVE` needs a search-side redesign (e.g. a way to force or retain the
  `63236 → 58` chain for inspection) or the planned CR-12 search finding must
  be accepted; the frozen test cannot observe the suppressed chain.
- `E-C18` needs either a non-table candidate selection/rescope or a decision
  about the β = 0 score path; the format-penalty change merely exposes a
  latent association difference.
- G17 (CR-10) remains provisional and untested: E-Q2's stem `走` id 255838 is
  not a table lexeme, so the stack is still unexercised.
