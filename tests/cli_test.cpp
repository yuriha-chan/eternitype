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

// Unit 14 (Phase 4): CLI core tests (design §14). BINDING spec:
// docs/phase4/SPEC-RED-14-cli.md; plan: docs/phase4/IMPLPLAN-14-cli.md (§6
// case matrix). R-case expectations come from in-test engine.convert()
// comparisons (faithful relay); rankings/surfaces/scores are never pinned.
#include "eternitype/cli.h"
#include "eternitype/engine.h"
#include "eternitype/normalize.h"

#include "catch.hpp"

#include <cstddef>
#include <initializer_list>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace jime = eternitype;

// Catch2 v2 runs cases sequentially, so this lazy singleton loads the engine
// exactly once (memory-only index: cache_path == ""), like engine_test.
struct SharedFixture {
  jime::ConversionEngine eng;
  bool loaded = false;

  SharedFixture() {
    const jime::ModelConfig config{ETERNITYPE_TEST_MODEL, "", 3.0f};
    loaded = jime::ConversionEngine::load(config, &eng).isOk();
  }

  const jime::ConversionEngine& engine() const { return eng; }
};

SharedFixture& shared() {
  static SharedFixture fixture;
  return fixture;
}

jumanpp::Status parseArgs(std::initializer_list<const char*> tokens,
                          jime::CliArgs* args) {
  std::vector<const char*> argv;
  argv.reserve(tokens.size() + 1);
  argv.push_back("eternitype");
  for (const char* token : tokens) {
    argv.push_back(token);
  }
  return jime::parseCliArgs(static_cast<int>(argv.size()), argv.data(), args);
}

// Plain output is one surface per newline-terminated line (§2.4), so an empty
// stream carries zero lines and a lone "\n" carries one empty line.
std::vector<std::string> splitLines(const std::string& text) {
  std::vector<std::string> lines;
  size_t pos = 0;
  while (pos < text.size()) {
    const size_t nl = text.find('\n', pos);
    if (nl == std::string::npos) {
      lines.push_back(text.substr(pos));
      break;
    }
    lines.push_back(text.substr(pos, nl - pos));
    pos = nl + 1;
  }
  return lines;
}

std::string trim(const std::string& text) {
  auto isSpace = [](char ch) {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
  };
  size_t begin = 0;
  size_t end = text.size();
  while (begin < end && isSpace(text[begin])) {
    ++begin;
  }
  while (end > begin && isSpace(text[end - 1])) {
    --end;
  }
  return text.substr(begin, end - begin);
}

size_t countOccurrences(const std::string& haystack,
                        const std::string& needle) {
  size_t count = 0;
  size_t pos = 0;
  while ((pos = haystack.find(needle, pos)) != std::string::npos) {
    ++count;
    pos += needle.size();
  }
  return count;
}

jime::CliArgs singleShot(const std::string& input) {
  jime::CliArgs args;
  args.model_path = "unused";
  args.has_input = true;
  args.input = input;
  return args;
}

}  // namespace

TEST_CASE("Unit14 case 1: full flag set parses verbatim", "[cli]") {
  jime::CliArgs args;
  const jumanpp::Status status =
      parseArgs({"--model",          "M",
                 "--beam",           "32",
                 "--nbest",          "5",
                 "--json",           "--cache",
                 "C",                "--unknown-penalty",
                 "2.5",              "--rnn-weight",
                 "0.5",              "--linear-weight",
                 "1.5",              "--local-weight",
                 "0.75",             "READING"},
                &args);

  REQUIRE(status.isOk());
  CHECK(args.model_path == "M");
  CHECK(args.cache_path == "C");
  CHECK(args.unknown_penalty == 2.5f);
  CHECK(args.options.beam_width == 32u);
  CHECK(args.options.nbest == 5u);
  CHECK(args.options.rnn_weight == 0.5f);
  CHECK(args.options.linear_weight == 1.5f);
  CHECK(args.options.local_weight == 0.75f);
  CHECK(args.json);
  CHECK(args.has_input);
  CHECK(args.input == "READING");
}

TEST_CASE("Unit14 case 2: defaults apply with only model and input", "[cli]") {
  jime::CliArgs args;
  const jumanpp::Status status = parseArgs({"--model", "M", "READING"}, &args);

  REQUIRE(status.isOk());
  CHECK(args.model_path == "M");
  CHECK(args.options.beam_width == 64u);
  CHECK(args.options.nbest == 10u);
  CHECK(args.options.rnn_weight == jime::kStockRnnWeight);
  CHECK(args.options.linear_weight == 1.0f);
  CHECK(args.options.local_weight == 1.0f);
  CHECK(args.unknown_penalty == 3.0f);
  CHECK(args.cache_path.empty());
  CHECK_FALSE(args.json);
  CHECK(args.has_input);
  CHECK(args.input == "READING");
}

TEST_CASE("Unit14 case 3: missing model is rejected with a model diagnostic",
          "[cli]") {
  jime::CliArgs args;
  const jumanpp::Status status = parseArgs({"READING"}, &args);

  REQUIRE_FALSE(status.isOk());
  CHECK(status.message().str().find("model") != std::string::npos);
}

TEST_CASE("Unit14 case 4: bad invocations are rejected without aborting",
          "[cli]") {
  const auto rejects = [](std::initializer_list<const char*> tokens) {
    jime::CliArgs args;
    return !parseArgs(tokens, &args).isOk();
  };

  {
    INFO("unknown flag");
    CHECK(rejects({"--model", "M", "--wat"}));
  }
  {
    INFO("bare double dash");
    CHECK(rejects({"--model", "M", "--"}));
  }
  {
    INFO("missing flag value");
    CHECK(rejects({"--model", "M", "--beam"}));
  }
  {
    INFO("bad integer");
    CHECK(rejects({"--model", "M", "--beam", "x"}));
  }
  {
    INFO("beam zero");
    CHECK(rejects({"--model", "M", "--beam", "0"}));
  }
  {
    INFO("nbest zero");
    CHECK(rejects({"--model", "M", "--nbest", "0"}));
  }
  {
    INFO("non-finite weight");
    CHECK(rejects({"--model", "M", "--rnn-weight", "nan"}));
  }
  {
    INFO("two positionals");
    CHECK(rejects({"--model", "M", "A", "B"}));
  }
}

TEST_CASE("Unit14 case 5: repeated beam flag keeps the last value", "[cli]") {
  jime::CliArgs args;
  const jumanpp::Status status = parseArgs(
      {"--model", "M", "--beam", "8", "--beam", "24", "READING"}, &args);

  REQUIRE(status.isOk());
  CHECK(args.options.beam_width == 24u);
}

TEST_CASE("Unit14 case 6: single-shot plain relays candidates", "[cli]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::CliArgs args = singleShot("きょうはいしゃにいく");
  std::istringstream in;
  std::ostringstream out;
  std::ostringstream err;

  REQUIRE(jime::runCli(args, eng, in, out, err) == 0);

  const std::vector<jime::Candidate> cands =
      eng.convert(args.input, args.options);
  const std::vector<std::string> lines = splitLines(out.str());
  REQUIRE(lines.size() == cands.size());
  for (size_t i = 0; i < cands.size(); ++i) {
    INFO("line " << i);
    CHECK(lines[i] == cands[i].surface);
  }
}

TEST_CASE("Unit14 case 7: single-shot JSON carries candidates and scores",
          "[cli]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::CliArgs args = singleShot("きょうはいしゃにいく");
  args.json = true;
  std::istringstream in;
  std::ostringstream out;
  std::ostringstream err;

  REQUIRE(jime::runCli(args, eng, in, out, err) == 0);

  const std::string output = trim(out.str());
  REQUIRE(output.size() >= 2);
  CHECK(output.front() == '{');
  CHECK(output.back() == '}');

  const std::vector<jime::Candidate> cands =
      eng.convert(args.input, args.options);
  CHECK(countOccurrences(output, "\"input\":") == 1u);
  CHECK(countOccurrences(output, "\"surface\":") == cands.size());
  CHECK(countOccurrences(output, "\"score\":") == cands.size());
  CHECK(output.find("\"morphemes\": [") != std::string::npos);

  // Unit 19 (IMPLPLAN-19 §4.2): per-candidate readings arrays plus the
  // engine's normalized input echo for the harness's constraint check.
  // The needle is safe unescaped: the input contains no JSON-escapable
  // characters and normalizes to itself.
  const std::string normalized = jime::toUtf8(jime::normalize(args.input));
  CHECK(countOccurrences(output, "\"readings\":") == cands.size());
  CHECK(countOccurrences(output, "\"normalized\":") == 1u);
  CHECK(output.find("\"normalized\": \"" + normalized + "\"") !=
        std::string::npos);
}

TEST_CASE("Unit14 case 8: stdin plain relays one block per input line",
          "[cli]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::CliArgs args;
  args.model_path = "unused";
  args.has_input = false;
  std::istringstream in("はし\nきょうはいしゃにいく\n");
  std::ostringstream out;
  std::ostringstream err;

  REQUIRE(jime::runCli(args, eng, in, out, err) == 0);

  std::vector<std::string> expected;
  for (const jime::Candidate& c : eng.convert("はし", args.options)) {
    expected.push_back(c.surface);
  }
  for (const jime::Candidate& c :
       eng.convert("きょうはいしゃにいく", args.options)) {
    expected.push_back(c.surface);
  }

  const std::vector<std::string> lines = splitLines(out.str());
  REQUIRE(lines.size() == expected.size());
  for (size_t i = 0; i < expected.size(); ++i) {
    INFO("line " << i);
    CHECK(lines[i] == expected[i]);
  }
}

TEST_CASE("Unit14 case 9: stdin JSON emits one compact object per line",
          "[cli]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::CliArgs args;
  args.model_path = "unused";
  args.has_input = false;
  args.json = true;
  std::istringstream in("はし\nきょうはいしゃにいく\n");
  std::ostringstream out;
  std::ostringstream err;

  REQUIRE(jime::runCli(args, eng, in, out, err) == 0);

  const std::vector<std::string> lines = splitLines(out.str());
  REQUIRE(lines.size() == 2u);
  for (size_t i = 0; i < lines.size(); ++i) {
    INFO("JSONL line " << i);
    CHECK(lines[i].rfind("{", 0) == 0);
    CHECK((!lines[i].empty() && lines[i].back() == '}'));
  }
}

TEST_CASE("Unit14 case 10: empty stdin line yields one empty surface line",
          "[cli]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::CliArgs args;
  args.model_path = "unused";
  args.has_input = false;
  std::istringstream in("\n");
  std::ostringstream out;
  std::ostringstream err;

  REQUIRE(jime::runCli(args, eng, in, out, err) == 0);

  const std::vector<jime::Candidate> cands =
      eng.convert("", args.options);
  REQUIRE(cands.size() == 1u);
  CHECK(cands[0].surface.empty());
  CHECK(out.str() == "\n");
}

TEST_CASE("Unit14 case 11: JSON escapes quote, backslash, and tab", "[cli]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();

  {
    jime::CliArgs args = singleShot("\"");
    args.json = true;
    std::istringstream in;
    std::ostringstream out;
    std::ostringstream err;
    REQUIRE(jime::runCli(args, eng, in, out, err) == 0);
    REQUIRE(out.str().find("\\\"") != std::string::npos);
  }
  {
    jime::CliArgs args = singleShot("\\");
    args.json = true;
    std::istringstream in;
    std::ostringstream out;
    std::ostringstream err;
    REQUIRE(jime::runCli(args, eng, in, out, err) == 0);
    REQUIRE(out.str().find("\\\\") != std::string::npos);
  }
  {
    jime::CliArgs args = singleShot("a\tb");
    args.json = true;
    std::istringstream in;
    std::ostringstream out;
    std::ostringstream err;
    REQUIRE(jime::runCli(args, eng, in, out, err) == 0);
    REQUIRE(out.str().find('\t') == std::string::npos);
  }
}

TEST_CASE("Unit14 case 12: invalid UTF-8 stdin is a total function", "[cli]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::CliArgs args;
  args.model_path = "unused";
  args.has_input = false;
  std::istringstream in("\xff\xfe\x80\n");
  std::ostringstream out;
  std::ostringstream err;

  REQUIRE(jime::runCli(args, eng, in, out, err) == 0);

  const std::vector<std::string> lines = splitLines(out.str());
  REQUIRE_FALSE(lines.empty());
}

TEST_CASE("Unit14 case 13: nbest option bounds single-shot output", "[cli]") {
  const SharedFixture& fx = shared();
  REQUIRE(fx.loaded);

  const jime::ConversionEngine& eng = fx.engine();
  jime::CliArgs args = singleShot("きょうはいしゃにいく");
  args.options.nbest = 2;
  std::istringstream in;
  std::ostringstream out;
  std::ostringstream err;

  REQUIRE(jime::runCli(args, eng, in, out, err) == 0);

  const std::vector<jime::Candidate> cands =
      eng.convert(args.input, args.options);
  const std::vector<std::string> lines = splitLines(out.str());
  REQUIRE(lines.size() == cands.size());
  CHECK(cands.size() <= 2u);
}

TEST_CASE("Unit16 case CLI-Q1: --stem-penalty parses a finite float", "[cli]") {
  jime::CliArgs args;
  const jumanpp::Status status = parseArgs(
      {"--model", "M", "--stem-penalty", "2.5", "READING"}, &args);

  REQUIRE(status.isOk());
  CHECK(args.stem_penalty == 2.5f);
  CHECK(args.input == "READING");
}

TEST_CASE("Unit16 case CLI-Q2: stem penalty defaults to 3.0 and last flag wins",
          "[cli]") {
  {
    jime::CliArgs args;
    const jumanpp::Status status = parseArgs({"--model", "M", "READING"}, &args);
    REQUIRE(status.isOk());
    CHECK(args.stem_penalty == 3.0f);
  }
  {
    jime::CliArgs args;
    const jumanpp::Status status =
        parseArgs({"--model", "M", "--stem-penalty", "1.0",
                   "--stem-penalty", "2.0", "READING"},
                  &args);
    REQUIRE(status.isOk());
    CHECK(args.stem_penalty == 2.0f);
  }
}

TEST_CASE("Unit16 case CLI-Q3: --stem-penalty rejects non-finite values",
          "[cli]") {
  jime::CliArgs args;
  const jumanpp::Status status =
      parseArgs({"--model", "M", "--stem-penalty", "nan", "READING"}, &args);

  CHECK_FALSE(status.isOk());
}
