# IMPLPLAN-20 — Measured default weights + per-position beam diversity

Status: binding plan (lead-authored 2026-12-11). Two staged TDD cycles:
Stage A = C-stock default weights; Stage B = per-position diversity caps.

## 1. Objective and user decisions

The §18 sweep (Unit 19, docs/phase5/eval/accuracy.md) measured:

| config | alpha | beta | gamma | Top-1 @64 | Top-1 @256 |
|---|---|---|---|---|---|
| A (design §3 defaults) | 1.0 | 0.0 | 1.0 | 0.00 | 0.14 |
| B | 0.0 | 1.0 | 1.0 | 0.00 | 0.00 |
| C | 1.0 | 1.0 | 1.0 | 0.14 | 0.14 |
| C-stock | 0.0176 | 1.0 | 1.0 | 0.29 | 0.43 |

Diagnosis (measured, probe_beam + per-step probe): the per-step RNN value is an
unnormalized NCE logit (positive for frequent auxiliaries: れる +1.31, いる
+1.82), so summing logits over segmentations with different step counts is not
length-comparable; at one position of いるかがおよぐきれいなうみ the gold prefix
きれいな scored -16.57 against the fragmented 着れいな -13.67 (gold rank 475 of
512) while unique-surface count at widths 64/128/256 was 1 — record variants of
one segmentation filled the beam.

USER DECISIONS (2026-12-11, question-tool answers):
1. Engine and CLI default weights = C-stock: alpha 0.0176, beta 1.0, gamma 1.0
   (design §3's alpha=1/beta=0 defaults were a hypothesis, superseded by
   measurement; the A configuration remains reachable via flags).
2. Beam diversity = BOTH caps: per-position exact-surface cap and
   per-position segmentation cap.

## 2. Design decisions

- The 0.0176 alpha is the shipped model's own calibration
  (third_party/jumanpp/model/jumandic.conf.in --feature-weight-rnn). It is
  exposed as a named constant `kStockRnnWeight` in decoder.h; no inline
  literal.
- Diversity identity is hash-rolled per hypothesis, NOT materialized strings:
  design §10 mandates backpointer hypotheses ("no full-sequence copies").
  Each Hypothesis carries two 64-bit FNV-1a rollups:
    surfaceHash: continue(parent.surfaceHash, surface bytes of the appended
                 morpheme) — byte-identical surfaces collide only by 2^-64.
    segHash:     continue(continue(parent.segHash, pos), next_state) —
                 identical cumulative boundary sequences share a hash, which
                 is exactly "same reading segmentation" for position-indexed
                 constraints.
  Hashes are only used for POLICY (diversity caps), never for candidate
  identity: completion dedupe still compares real surface strings.
- Caps are applied during survivor selection, not after a bounded cut: a
  per-position candidate pool is sorted by (total DESC, id ASC) and selected
  greedily with per-hash counters until beam_width is reached. Post-hoc
  trimming of a bounded cut cannot restore a hypothesis evicted by a
  saturated family, which is the defect being fixed.
- Policy constants (inline constexpr in decoder.h, public so tests reference
  them instead of repeating literals):
    kSurfaceDiversityCap = 2
    kSegmentationDiversityCap = 8
- Tie-break is preserved exactly: (total DESC, id ASC), where id order is the
  existing drain-order × transition-order insertion order.
- Search-time linear scoring stays 0.0f (Phase A is post-generation re-rank,
  design §12); Stage A only changes the weights used by the existing
  α·rnn + β·linear + γ·local recomputation.

## 3. File-by-file changes

Stage A:
- include/eternitype/decoder.h — `kStockRnnWeight`; ConversionOptions
  defaults 0.0176f / 1.0f / 1.0f; refresh the two stale field comments.
- tests/cli_test.cpp — P-C2 default assertions.
- tests/engine_test.cpp — only the cases that assert behavior under DEFAULT
  options and change under C-stock (delegate determines which; live relays
  stay relays, no score pins).
- README.md — flag table defaults (--rnn-weight 0.0176, --linear-weight 1.0).

Stage B:
- include/eternitype/decoder.h — cap constants.
- src/decoder/beam_decoder.cpp — Hypothesis gains surfaceHash/segHash;
  BoundedBeam replaced by per-position vectors with explicit survivor
  selection; hashing in the expansion loop.
- tests/decoder_test.cpp — new cap cases + rescoped expectations.

## 4. Stage A algorithm (RED → GREEN)

1. RED: cli P-C2 expects kStockRnnWeight/1.0/1.0; any engine case that
   legitimately changes under default C-stock is rescoped against a LIVE
   measurement of the new behavior (never a hardcoded stock score).
2. GREEN: header default changes only. `options.linear_weight == 0.0f` early
   return in engine.cc stays (explicit A config still skips the re-rank).
3. Gate: full ctest green; smoke `きょうはいしゃにいく` and
   `いるかがおよぐきれいなうみ` with default flags (observe, no pins).

## 5. Stage B algorithm (RED → GREEN)

Per position pos:
1. incoming = move(beams[pos]); beams[pos] cleared.
2. If empty, continue.
3. Sort incoming by (total DESC, id ASC).
4. Greedy selection into survivors (≤ width), with
   unordered_map<uint64_t,size_t> surfaceCounts, segCounts:
     skip if surfaceCounts[h.surfaceHash] >= kSurfaceDiversityCap;
     skip if segCounts[h.segHash] >= kSegmentationDiversityCap;
     else accept and increment both counters.
5. Expand survivors exactly as today (one stepBatch per position; guard at
   consume time; states.push_back per valid transition).
Expansion loop computes:
   next.surfaceHash = fnvContinue(hyp.surfaceHash, surfaces.surface(tr.morpheme));
   next.segHash = fnvContinue(fnvContinue(hyp.segHash, pos), tr.next_state.value);
Initial hypothesis hashes = FNV offset basis.
Completion, sorting, and completion-level surface dedupe are UNCHANGED.

## 6. Test matrix and predicted RED

Stage B (tests/decoder_test.cpp):
- D-C21 surface cap binds: beam width 3; at the cap position five morpheme ids
  share surface "同" with equal scores, one alternative surface "別" scores
  worse. Without the cap "別" is evicted; with kSurfaceDiversityCap=2 it
  survives and appears in the completed candidates.
- D-C22 segmentation cap binds: beam width 6; one segmentation offers six
  distinct surfaces with high scores, a second segmentation offers one
  distinct surface with a worse score. With kSegmentationDiversityCap=8 the
  second segmentation's surface must appear; a control run at width 6 with
  >= 8 slots per segmentation would evict it. (Design the universe so the
  surface cap cannot explain the result: six distinct surfaces.)
- D-C23 caps do not disturb diversity-rich universes: an existing-style
  universe where every family is below both caps reproduces the pre-change
  candidate list exactly (relay from the fake arithmetic, no pins).
- Existing cases that change (notably widen/expand-count cases D-C19/D-C20
  and any case whose universe has > 2 identical surfaces at a position) are
  rescoped with the same fake arithmetic.
Predicted RED: D-C21, D-C22, and the deliberately rescoped existing cases
fail; D-C23 passes (vacuous under the stub-era behavior? no — it must fail
against the CURRENT implementation only if the current implementation differs;
it is written to pass both before and after by construction: regression).

## 7. Out of scope

- Search-time linear features (Phase B, design §12) — separate measurement.
- User-configurable cap values / new CLI flags.
- Per-morpheme or per-step artificial costs (user m1584).
- Widening-policy changes.
- Generalizing the beam to constraints whose state is not the input position
  (PrefixReadingConstraint, §16) — noted as a latent limitation of the
  front-of-beam state assumption.

## 8. Convergence note

Composition of Stage A and Stage B matters: Stage A flattens the RNN term
(×0.0176) in search, which makes record-variant ties more frequent; Stage B
is what keeps such ties from consuming the beam. The post-landing §18 quick
pass (A/C/C-stock at beam 64) is the acceptance observation, recorded, never
auto-tuned.
