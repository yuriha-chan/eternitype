# REPORT-E — Stock Juman++ sanity check + runtime/memory (Phase 0, Task E)

Binary: `/workspace/jumanpp-ime/build/stock/src/jumandic/jumanpp_v2` (v2.0.0-rc4)
Model: `/workspace/jumanpp-ime/third_party/jumanpp/model/jumandic.jppmdl` (408 MB)
Flags (required; from `model/jumandic.conf.in`):
`--rnn-nce-bias=5.62844432562 --rnn-unk-constant=-3.4748115191 --rnn-unk-length=-2.92994951022 --feature-weight-perceptron=1 --feature-weight-rnn=0.0176`

## Invocation (reproducible)

```sh
cd /workspace/jumanpp-ime
BIN=./build/stock/src/jumandic/jumanpp_v2
MODEL=/workspace/jumanpp-ime/third_party/jumanpp/model/jumandic.jppmdl
FLAGS="--rnn-nce-bias=5.62844432562 --rnn-unk-constant=-3.4748115191 \
 --rnn-unk-length=-2.92994951022 --feature-weight-perceptron=1 \
 --feature-weight-rnn=0.0176"
printf 'はし\n' | $BIN --model=$MODEL $FLAGS
```

stdin-pipe works; no named FIFO used.

## 1. Sanity check (7 inputs) — PASS

One invocation per input, raw stdout saved to
`docs/phase0/stock-outputs/0N-<input>.txt` (UTF-8).

| # | input | segmentation | verdict |
|---|-------|--------------|---------|
|1|はし|はし(橋)/はし(端)/はし(箸)|OK, 3 homograph alts|
|2|きょうはいしゃにいく|今日/は/医者/に/行く (+逝く)|OK|
|3|ほんをよんだ|本/を/よんだ(呼ぶ)|plausible but baseform=呼ぶ, not 読む|
|4|にわにはにわにわとりがいる|庭/に/は/にわにわ(未知語)/鳥/が/居る|OK; classic garden-path, one unknown onomatopoeia (expected)|
|5|とうきょうだいがく|東京/大学 (+大學)|OK|
|6|コンピューター|コンピューター (katakana→reading)|OK|
|7|てすとようみとうろくご|手/す/とよ/海/登録/碁…|nonsense input, arbitrary but well-formed segmentation|

All 7 produced non-empty, well-formed Juman-style output with EOS; no garbling or
unknown-word floods. Only nit: よんだ→呼ぶ (Juman++'s lexicon choice, reproducible).

## 2. Peak memory (VmHWM) — the C-1 question

Method: keep a process alive while sampling `/proc/$PID/status`; verify
`readlink /proc/$PID/exe` = jumanpp_v2 before trusting/killing the exact PID.
Sample `( cat <37-sentence stream>; sleep 40 ) | $BIN ... > out` every 1 s.

Timeline (37 sentences fed, then idle): `t=5 ms HWM=68780 kB`,
then identical `68780 kB` at every 1 s sample through t=19 s; `VmPeak=453000 kB`.

- **Peak RSS (VmHWM) = 68,780 kB ≈ 67.2 MB** for the full 37-sentence workload.
- With only one short sentence: 41,300 kB ≈ 40.3 MB.
- Process survived; no sudden exit/OOM. Killed cleanly by exact verified PID.
- `VmPeak` 443 MB is virtual: the 408 MB model is mmap'd and only touched pages
  are resident. RSS stays flat because untouched model pages live in the OS page
  cache (reclaimable), not in the process.

## 3. Load + latency (single long-lived stream, `date +%s%N`)

- **Model load → first output byte: ~30 ms** (27–41 ms across runs; median 30 ms).
- 37-sentence stream (7 test sentences + 30×
  `とうきょうだいがくのいしょくじけんをすすめている`): total 45–57 ms.
- 1000-sentence throughput run: **353–389 ms total for 1000 sentences**, i.e.
  **warm per-sentence ≈ 0.35 ms** (~2,850–3,000 sentences/s) after subtracting load.
- Same figure from the 37-sentence stream: ~0.4–0.6 ms/sentence.
- Note: this is warm (model in page cache). Cold-disk load was not tested.

## 4. Model info (cache identity)

Captured verbatim: `docs/phase0/stock-outputs/model-info.txt`
Key identity: `Dictionary: [4096-127672320] 20210915-2a1662a`;
`Linear model: [127672320-144453632] K:20210809-0011280 L:20210116-10aab9fb F:20171214-9d125cb`;
`RNN: [144453632-427020288]`; 408 MB total.

## C-1 verdict: FIT, with large margin

Stock engine loads and runs comfortably. Resident peak is only ~67 MB; the 408 MB
model is mmap'd and backed by reclaimable page cache. Machine has 4 GB total /
~1.8 GB `MemAvailable`, so after the engine there is **>1.6 GB headroom** for our
own structures. C-1 is not a constraint for stock; our engine can afford hundreds
of MB of extra structures if it avoids duplicating the full model into anonymous
memory.
