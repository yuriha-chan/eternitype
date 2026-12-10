#!/usr/bin/env bash
# Copyright 2026 Yuriha
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# Unit 14 (Phase 4): engine-only RSS measurement (design §18 metric) +
# smoke test for the eternitype binary (§14).
#
# /usr/bin/time -v does NOT exist in this environment; python3's
# resource.getrusage(RUSAGE_CHILDREN).ru_maxrss is the kernel-exact
# replacement (IMPLPLAN-14 §4.5 amendment, recorded 2026-12-10).
set -uo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(dirname "$HERE")"
BIN="$ROOT/build/eternitype/eternitype"
MODEL="$ROOT/third_party/jumanpp/model/jumandic.jppmdl"

if [ ! -x "$BIN" ]; then
  echo "FAIL: binary missing: $BIN (build first)" >&2
  exit 1
fi
if [ ! -f "$MODEL" ]; then
  echo "FAIL: model missing: $MODEL" >&2
  exit 1
fi

OUT="$(mktemp /tmp/opencode/jppime_rss_XXXXXX.out)"
trap 'rm -f "$OUT"' EXIT

if ! METRICS=$(python3 - "$BIN" "$MODEL" "$OUT" <<'PYEOF'
import resource, subprocess, sys, time

binary, model, out_path = sys.argv[1:4]
reading = "\u304d\u3087\u3046\u306f\u3044\u3057\u3083\u306b\u3044\u304f"  # きょうはいしゃにいく
start = time.monotonic()
with open(out_path, "wb") as out:
    proc = subprocess.run(
        [binary, "--model", model, "--beam", "64", "--nbest", "10", reading],
        stdout=out)
elapsed_ms = (time.monotonic() - start) * 1000.0
# ru_maxrss (Linux) = KB, high-water mark over waited children.
rss_kb = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
print("exit={}".format(proc.returncode))
print("process_wall_ms={:.1f}".format(elapsed_ms))
print("peak_rss_mb={:.1f}".format(rss_kb / 1024.0))
sys.exit(proc.returncode)
PYEOF
); then
  echo "FAIL: conversion run failed (binary exited nonzero)" >&2
  exit 1
fi

LINES=$(wc -l < "$OUT")
if [ "$LINES" -lt 1 ]; then
  echo "FAIL: empty stdout (no candidates printed)" >&2
  exit 1
fi

echo "stdout_lines=$LINES"
cat "$OUT"
echo "$METRICS"
