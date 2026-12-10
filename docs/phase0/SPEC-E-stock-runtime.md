# Phase 0 Exploration E — Stock jumanpp sanity check + runtime/memory measurement

Executor: general agent. You will RUN commands (builds are done; nothing to compile).

## Environment & verified facts

- Stock Juman++ v2.0.0-rc4 already BUILT at: /workspace/jumanpp-ime/build/stock
  Binary: `/workspace/jumanpp-ime/build/stock/src/jumandic/jumanpp_v2`
- Model: `/workspace/jumanpp-ime/third_party/jumanpp/model/jumandic.jppmdl` (408 MB)
- Required flags (from third_party/jumanpp/model/jumandic.conf.in — model does NOT work
  correctly without them):
  `--rnn-nce-bias=5.62844432562 --rnn-unk-constant=-3.4748115191
   --rnn-unk-length=-2.92994951022 --feature-weight-perceptron=1 --feature-weight-rnn=0.0176`
- VERIFIED WORKING invocation pattern (stdin pipe; do NOT use a named FIFO — it hangs
  pre-exec and the process never loads the model):
  `printf 'きょうはいしゃにいく\n' | ./build/stock/src/jumandic/jumanpp_v2 --model=... <flags>`
  This produced correct Juman-style output (今日/は/医者/に/行く + alt reading 逝く).
- Machine: 2 cores, 4 GB RAM total, ~1.7 GB free (constraint C-1: is the 408 MB model
  loadable at all?). No `ps`, no `free`, no `pgrep`. /proc IS readable.
- WARNING: do NOT kill processes by grepping /proc/*/cmdline for "jumanpp" — your own
  shell's cmdline contains that string and you will kill yourself. Kill ONLY by the
  exact PID you capture, after verifying /proc/$PID/exe points to jumanpp_v2.

## Tasks

1. **Sanity check + reference outputs.** Run these inputs (design.md §17.4 conversion
   test set), one invocation per input is fine:
   `はし` `きょうはいしゃにいく` `ほんをよんだ` `にわにはにわにわとりがいる`
   `とうきょうだいがく` `コンピューター` `てすとようみとうろくご`
   Save each raw output under `/workspace/jumanpp-ime/docs/phase0/stock-outputs/`
   (one file per input, UTF-8). Visually confirm segmentation is linguistically
   plausible; flag anything odd (empty output, garbled text, unknown-word floods).

2. **Peak memory (VmHWM) measurement — the C-1 question.**
   Method: keep a jumanpp_v2 process alive while sampling /proc.
   Suggested: `( printf 'はし\n'; sleep 300 ) | jumanpp_v2 --model=... <flags> > out.log 2>&1 &`
   then capture PID and loop: every 10 s, read /proc/$PID/status → VmHWM + VmRSS,
   until VmHWM is stable across 3 consecutive samples (model load + one analysis done)
   or 5 minutes elapse. Print the timeline. Verify /proc/$PID/exe before trusting PID
   (the pipeline's last element should be jumanpp; if exe is wrong, find the child by
   scanning /proc/*/exe for jumanpp_v2 — exe is a symlink, so `readlink /proc/*/exe`).
   Report: peak RSS in MB (VmHWM/1024), and whether the process survived (no OOM kill:
   a vanished process + dmesg-less check → report "exited unexpectedly at t=Xs").
   Then kill by exact PID.

3. **Load + latency timing.** Using ONE long-lived invocation (stdin continuous mode),
   measure: (a) time from process start to first output line (≈ model load time);
   (b) warm per-sentence latency: feed the 7 test sentences + 30 repetitions of a long
   sentence (e.g. とうきょうだいがくのいしょくじけんをすすめている) in one stream and
   divide elapsed analysis time by sentence count (subtract load time). Millisecond
   precision via `date +%s%N` is fine.

4. **Model info for cache identity.** Run `./jumanpp_v2 --model=... <flags> --model-info`
   and capture the full output verbatim into the report (or a file under stock-outputs/).

## Report

Write to: `/workspace/jumanpp-ime/docs/phase0/REPORT-E-stock-runtime.md` (≤ 5000 chars).
Include: exact reproducible shell commands used; the flag set; peak RSS numbers with the
sample timeline summary; load time; warm per-sentence latency; C-1 verdict (does the
stock engine fit in available RAM with margin? how much headroom for our engine's own
structures?); sanity-check verdict; the --model-info output location.
