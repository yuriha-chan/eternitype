// Unit 14 (Phase 4): CLI entry point (design §14). Thin by design
// (IMPLPLAN-14 §4.3): parse -> load ONCE -> runCli. The load-once shape
// satisfies §14 line 574 (continuous stdin conversion without model
// reload) by construction. Exit codes: 0 = ok, 1 = usage/parse error,
// 2 = model load failure.
#include "jumanpp_ime/cli.h"

#include <iostream>

namespace jime = jumanpp::ime;

namespace {

void printUsage(std::ostream& err) {
  err << "usage: jumanpp-ime --model PATH [--beam N] [--nbest N] [--json]\n"
      << "                    [--cache PATH] [--unknown-penalty F]\n"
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
    std::cerr << "jumanpp-ime: " << parseStatus.message() << "\n";
    printUsage(std::cerr);
    return 1;
  }
  jime::ConversionEngine engine;
  const auto loadStatus = jime::ConversionEngine::load(
      jime::ModelConfig{args.model_path, args.cache_path,
                        args.unknown_penalty},
      &engine);
  if (!loadStatus.isOk()) {
    std::cerr << "jumanpp-ime: " << loadStatus.message() << "\n";
    return 2;
  }
  return jime::runCli(args, engine, std::cin, std::cout, std::cerr);
}
