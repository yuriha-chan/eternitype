// Copyright 2026 Yuriha
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// Unit 14 (Phase 4): CLI core (design §14). main.cpp = parse -> load once
// -> runCli; this header is the testable seam. No disk, no argv here.
// BINDING plan: docs/phase4/IMPLPLAN-14-cli.md (§3 verbatim).
#pragma once

#include <iosfwd>
#include <string>

#include "util/status.hpp"

#include "eternitype/decoder.h"  // ConversionOptions
#include "eternitype/engine.h"

namespace eternitype {

struct CliArgs {
  std::string model_path;          // --model (REQUIRED)
  std::string cache_path;          // --cache ("" = memory-only)
  float unknown_penalty = 3.0f;    // --unknown-penalty
  float stem_penalty = 3.0f;       // --stem-penalty (Unit 16 Stage B)
  ConversionOptions options;       // --beam/--nbest/--{rnn,linear,local}-weight
  bool json = false;               // --json
  bool has_input = false;          // positional single-shot input?
  std::string input;               // the single-shot input if has_input
};

// Parses argv into args. argv[0] is the program name and is never parsed
// (the scan starts at index 1). Errors: missing --model, unknown flag,
// missing flag value, invalid/non-positive beam/nbest, non-finite
// floats, > 1 positional. Last occurrence of a repeated flag wins.
jumanpp::Status parseCliArgs(int argc, const char* const* argv, CliArgs* args);

// §14 conversion loop over an ALREADY-LOADED engine. Single-shot
// (args.has_input): convert once, write, return 0. Otherwise read lines
// from `in` until EOF (continuous mode, no model reload — design §14
// line 574), converting each (empty line included: total-function
// contract). Plain mode: one surface per line. JSON: single-shot pretty
// (IMPLPLAN-14 §2.4), continuous compact JSONL. Returns 0 on success
// (writes never fail the run; diagnostics use `err`).
int runCli(const CliArgs& args, const ConversionEngine& engine,
           std::istream& in, std::ostream& out, std::ostream& err);

}  // namespace eternitype
