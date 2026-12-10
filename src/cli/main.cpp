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

// Unit 14 (Phase 4): CLI entry point (design §14). Thin by design
// (IMPLPLAN-14 §4.3): parse -> load ONCE -> runCli. The load-once shape
// satisfies §14 line 574 (continuous stdin conversion without model
// reload) by construction. Exit codes: 0 = ok, 1 = usage/parse error,
// 2 = model load failure.
#include "eternitype/cli.h"

#include <iostream>

namespace jime = eternitype;

namespace {

void printUsage(std::ostream& err) {
  err << "usage: eternitype --model PATH [--beam N] [--nbest N] [--json]\n"
      << "                    [--cache PATH] [--unknown-penalty F] "
         "[--stem-penalty F]\n"
      << "                    [--rnn-weight F] [--linear-weight F] "
         "[--local-weight F]\n"
      << "                    [READING]\n"
      << "  READING absent -> continuous stdin mode (one input per line, "
         "model loaded once)\n";
}

}  // namespace

int main(int argc, char** argv) {
  jime::CliArgs args;
  const auto parseStatus = jime::parseCliArgs(argc, argv, &args);
  if (!parseStatus.isOk()) {
    std::cerr << "eternitype: " << parseStatus.message() << "\n";
    printUsage(std::cerr);
    return 1;
  }
  jime::ConversionEngine engine;
  const auto loadStatus = jime::ConversionEngine::load(
      jime::ModelConfig{args.model_path, args.cache_path,
                        args.unknown_penalty, args.stem_penalty},
      &engine);
  if (!loadStatus.isOk()) {
    std::cerr << "eternitype: " << loadStatus.message() << "\n";
    return 2;
  }
  return jime::runCli(args, engine, std::cin, std::cout, std::cerr);
}
