# §9 Memoization / Performance Measurement Report

Status: measurement COMPLETE (2026-12-10). This closes the "§9 memoization —
measure after Phase 3" deferred item (TASKS.md) and grounds the following
implementation unit's design.

Probes (all persisted with run logs):
- `docs/phase3/probes/probe_latency.cpp` + `probe_latency_run.log` — decode()
  wall-clock on the §17.4 inputs + 2 long scaling probes, §13 defaults
  (beam 64 / nbest 10), warm, budgeted loops, CountingScorer for step volume.
  Compiled `-O3 -DNDEBUG` (production flags; note: the Eigen kernels live in
  prebuilt `libjpp_rnn.a`, so probe-TU flags barely affect kernel cost).
- `docs/phase3/probes/probe_batch.cpp` + `probe_batch_run.log` — batching
  bit-exactness + per-component cost split.

## F1 — §19 latency targets: current state FAILS on medium/long inputs

Warm, 2-core CPU, beam 64, nbest 10, α=1.0 (design §3 defaults):

| input | cps | mean ms | steps/decode | finishes (=Σ beam widths of reruns) | verdict (§19) |
|---|---|---|---|---|---|
| はし | 2 | 3.6 | 953 | 64 | PASS |
| ほんをよんだ | 6 | 17.5 | 4,688 | 64 | PASS |
| コンピューター | 7 | 8.6 | 2,279 | 64 | PASS |
| とうきょうだいがく | 9 | 219.8 | 58,328 | 192 (64+128) | FAIL |
| きょうはいしゃにいく | 10 | 87.0 | 23,605 | 64 | FAIL |
| てすとようみとうろくご | 11 | 82.1 | 22,478 | 64 | FAIL |
| にわにはにわにわとりがいる | 13 | 243.8 | 65,954 | 192 (64+128) | FAIL |
| きょうはいしゃにいってからほんをよんだ | 19 | 390.4 | 102,826 | 192 | FAIL |
| (40-cp synthetic long) | 40 | 4889.5 | 1,212,400 | 960 (64+128+256+512) | FAIL |

Short verdicts assume "短文" ≈ ≤6 cps; 8–13 cps inputs are the borderline
band ("一般的な短文" is plausibly up to ~10 cps — several of these FAIL the
50 ms line either way; §19 explicitly reserves target revision to measurement).

## F2 — per-step cost is ~96% the transition matvec; suspected hotspots cleared

Component micro-benchmarks (probe_batch `[split]` + probe_latency `[micro]`):
- RnnScorer::step 1-row total: ~3.5–3.8 µs.
- **Transition kernel alone (computeNewParCtx, 1-row): ~3.3–3.5 µs** — Eigen
  GEMV `nnWeight.transpose() * ctx` (96×96) + sigmoid + emb add. This is the
  cost. Score kernel (applyParallel 1-row, raw): ~65 ns.
- Adapter overhead (normalize + views + copies): ~0.3–0.4 µs.
- **normalize() per call: ~149 ns = ~3–4% of a step — NOT a hotspot.** The
  deferred "per-step normalize caching" idea is NOT worth a unit by itself.

Step volume = Σ_positions survivors × |transitions(position)| (per-position
expand is already computed once; every (hypothesis, transition) pair is scored).
Volumes grow super-linearly with input length (more positions × longer
readings): 23.6K steps at 10 cps → ~80K per 64-wide run at 40 cps.

## F3 — widen-on-starvation is a latency multiplier (up to 15×)

`finishes` = Σ beam widths of the reruns exposes the Unit-9 §2.11 widen policy:
64+128 = 3× a single run; 64+128+256+512 = 15×. Widening fires when unique
surfaces < nbest after dedupe. At long inputs the top beam collapses onto few
distinct surfaces (each alternative morpheme costs multiple nats at α=1.0), so
the 40-cp input starved at EVERY width — 4 unique candidates after 4 reruns,
4889 ms total. The widening bought nothing: unique count did not grow with
width. Note the design mandates only that widening be "試みる" (§10.3) — a
stop-on-diminishing-returns rule is policy latitude, not a spec change.

## F4 — batching the RNN step is BIT-EXACT for every relevant shape

probe_batch (baseline = the public §17.2-gated 1-row chain):
- Hidden-state transition (computeNewParCtx): **bit-exact at N = 2, 7, 64,
  300, 1000** (memcmp of all 96 floats, zero diffs) — Eigen GEMM(GEMV→GEMM)
  does not reorder accumulation for this matrix size.
- Score (applyParallel): bit-exact at all N for known-rnnId rows. Rows whose
  rnnId == unkId (11) must NOT enter the batch — the unk exception
  (constant + length×penalty) is adapter-side arithmetic (our step() applies
  it; raw applyParallel would score the meaningless `<unk>` vocab word). A
  batched adapter excludes exception rows by construction; state for unk
  items still advances via emb[unkId] and IS batchable.
- Shared-state batch (one survivor × 64 transitions — the decoder's actual
  per-position shape): bit-exact.
- Speed: transition 1-row 3532 ns → 934 ns/item at N=300 (**3.8×**); total
  batched step ~1.0 µs/item vs ~3.5 µs single (**~3.5×**), flat for N ≥ 64.
- Stock corroboration: stock's own lattice batches its beam through the same
  kernels; our 1-row chain matched stock bit-exactly on 39 nodes + EOS
  (§17.2 gate) — the 1-row↔N-row agreement closes the triangle.

## Decision — Unit 12 (perf): batched step seam + widen stop-rule

Design (follows from §9 sharing/batching latitude, §10.3 widen policy
latitude, §19 targets; §23 preserved — all scoring stays in the scorer
component):
1. `RnnScorer::stepBatch` (new public method): one applyParallel +
   one computeNewParCtx over the whole per-position pair list; unkId items
   get the exception score computed directly (excluded from Eigen rows); 
   results materialize into RnnStepResults. Bit-exactness is a RED-able
   test obligation (vs step(), incl. mixed known/unk/shared-state batches).
2. `DecoderScorer::stepBatch` default implementation = loop over step()
   (additive virtual; Unit-9 fakes and the §17.3 oracle are unaffected);
   ProductionScorer overrides with delegation to RnnScorer::stepBatch.
   BeamDecoder collects the per-position (state, morpheme) pairs and calls
   stepBatch once per position.
3. Widen stop-rule: stop widening when the unique-surface count did not
   increase over the previous width (§10.3-conformant "attempt" semantics;
   kills the 15× starvation multiplier).
4. NOT being done (measured/judged out): normalize caching (3–4%); custom
   SIMD kernels (would forfeit Eigen-order bit-exactness); pre-pruning
   pairs before scoring (unsound for n-best); thread-parallel scoring
   (2 cores; single-sentence latency target — revisit only if still short).

Projected post-Unit-12 (3.5× kernel + stop-rule):
きょうはいしゃにいく ≈ 25 ms (PASS); とうきょうだいがく ≈ 63 ms;
にわには… ≈ 70 ms (PASS vs 200 ms long); 19-cp ≈ 111 ms (PASS);
40-cp ≈ 230–280 ms (stop-rule: 3× instead of 15×; borderline vs the 200 ms
long-sentence line — §19 reserves target revision; revisit with real long
sentences in the §18 evaluation).

## F5 — POST-Unit-12 numbers (2026-12-10; probe_latency_run_post12.log)

Same harness/flags/inputs as F1 (`-O3 -DNDEBUG`, warm, beam 64 / nbest 10 /
α=1.0, budget 800 ms). CountingScorer now delegates whole batches (the
timed path IS the batched production path); `pairs/dec` is the scored-pair
volume (was `steps/dec`), `bat/dec` = stepBatch invocations, `fin/dec`
= Σ rerun beam widths (same interpretation as F1).

| input | cps | mean ms | pairs/dec | bat/dec | fin (=Σ widths) | §19 verdict |
|---|---|---|---|---|---|---|
| はし | 2 | 1.36 | 953 | 2 | 64 | PASS |
| ほんをよんだ | 6 | 7.28 | 4,688 | 6 | 64 | PASS |
| コンピューター | 7 | 3.28 | 2,279 | 7 | 64 | PASS |
| きょうはいしゃにいく | 10 | 36.11 | 23,605 | 10 | 64 | PASS (was 87.0 FAIL) |
| てすとようみとうろくご | 11 | 33.72 | 22,478 | 11 | 64 | PASS (was 82.1 FAIL) |
| とうきょうだいがく | 9 | 92.01 | 58,328 | 18 | 192 | over the 50 ms short line (was 219.8) |
| にわにはにわにわとりがいる | 13 | 102.23 | 65,954 | 26 | 192 | over 50; under the 200 ms long line (was 243.8) |
| きょうはいしゃにいってからほんをよんだ | 19 | 159.16 | 102,826 | 38 | 192 | PASS vs 200 ms long (was 390.4 FAIL) |
| (40-cp synthetic long) | 40 | 2061.60 | 1,212,400 | 160 | 960 | FAIL vs 200 ms (was 4889.5) |

Micro: `ProductionScorer::stepBatch` (B=64, shared state) **1229 ns/item**
vs per-item `ProductionScorer::step` 5288 ns/call → **4.3×** at the adapter
level; vs direct `RnnScorer::step` 3827 ns → **3.1×** on the kernel path
(normalize prep is per-request and unbachable; probe_batch's 3.5× was the
kernel-only figure). Batched speedup on real decodes: **2.4–2.7×** (the
residual is constraint expand + decoder bookkeeping + normalize per pair).

### Correction to F3 (widen behavior of the 40-cp input)

The F3 inference "the 40-cp input starved at EVERY width (4 candidates at
every width)" was wrong: the pre-probe only observed the FINAL candidate
count, not per-run unique counts. The post run's fin/dec = 960 with a
final count of 4 shows the unique count GREW on each rerun (1→2→3→4 up to
the cap) — the stop-rule correctly never fired (it stops only on
non-growth). That input is cap-bound, not stall-bound; its cost is
inherent to the unique-surface scarcity at α=1.0. The stop-rule's real
protection is the stalled class (D-C19's universe: 4 runs → 2) and the
inputs that satisfy on a rerun (192 = 64+128, satisfying rerun wins first:
とうきょう…, にわには…, 19-cp — all three previously ran to 192 too, so
their gain is pure batching).

### §19 status after Unit 12

All ≤11-cp §17.4 inputs except とうきょうだいがく now pass the 50 ms line
(pair-volume-bound at 58K pairs/decode; 92 ms). The 19-cp long sentence
passes 200 ms. The synthetic 40-cp probe (≈3× a realistic long sentence)
remains over the line — cap-bound widen cascade + 1.2M pair volume;
§19 explicitly reserves target revision to measurement, to be revisited
with real long sentences in the §18 evaluation. No further perf units are
planned before the CLI (§14) so §19 can be assessed end-to-end.

## Caveats / follow-ups
- VmHWM in probe_latency is INFLATED by the probe's own micro-bench
  (200K RnnState vectors ≈ 80 MB) and the index-load transient state in
  the same process (pre 803 MB; post run 986 MB). A clean engine-only RSS
  measurement belongs to the CLI unit (§18 peak-RSS metric); stock
  reference = 67 MB (mmap'd model).
- Setup (cold): model+dic+vocab+index-cache-load ≈ 1.5–1.8 s; index
  build+save ≈ 4.5 s when the cache is absent (one-time per
  model/normalization version).

## §F6 — Engine-only peak RSS + CLI smoke (Unit 14 close-out, 2026-12-10)

Vehicle: scripts/measure_rss.sh (python3 getrusage(RUSAGE_CHILDREN)
.ru_maxrss around one single-shot binary run — /usr/bin/time is absent
in this environment; kernel high-water mark, no polling race).
Invocation: `jumanpp-ime --model third_party/jumanpp/model/jumandic.jppmdl
--beam 64 --nbest 10 きょうはいしゃにいく`.

- peak_rss_mb = 545.5 — engine-only COLD single-shot (model mmap load +
  memory-only index build + one conversion); the honest §18 figure.
- process_wall_ms = 6413.1 — dominated by the ≈4 s memory-only index
  build; the warm conversion itself is the F5 number (36 ms).
- exit=0, stdout_lines=10 (nbest honored). Smoke evidence, never a pin:
  top-1 = 今日は医者に行く.
- Resolves the §F5 VmHWM caveat: probe-inflated 803/986 MB → clean
  545.5 MB. Stock reference = 67 MB (mmap-only keyed lookup, no
  enumeration/index materialization). The ~8× gap is the design cost of
  resident constrained-generation structures: full-dictionary
  MorphemeDictionary (~1.78M records), reading trie (1.15M readings),
  vocab map. Headroom vs C-1's ~1.7 GB available ≈ 3× — RAM remains a
  non-blocker.
- CLI stream contract rides the same run: single-shot plain output,
  flush per block; stdin mode is exercised by R-C3..R-C7 in
  ime_cli_test.
