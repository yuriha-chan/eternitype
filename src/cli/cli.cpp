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

// Unit 14 (Phase 4): CLI core (design §14) — argv parsing and the
// conversion loop over an already-loaded engine.
// BINDING plan: docs/phase4/IMPLPLAN-14-cli.md.
#include "jumanpp_ime/cli.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <istream>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

namespace jumanpp {
namespace ime {
namespace {

Status parsePositiveSize(const std::string& flag, const std::string& text,
                         size_t* out) {
  errno = 0;
  char* end = nullptr;
  const long value = std::strtol(text.c_str(), &end, 10);
  if (end == text.c_str() || *end != '\0' || errno == ERANGE || value < 1) {
    return Status::InvalidParameter()
           << "invalid value for " << flag << ": " << text;
  }
  *out = static_cast<size_t>(value);
  return Status::Ok();
}

Status parseFiniteFloat(const std::string& flag, const std::string& text,
                        float* out) {
  errno = 0;
  char* end = nullptr;
  const double value = std::strtod(text.c_str(), &end);
  const float narrowed = static_cast<float>(value);
  if (end == text.c_str() || *end != '\0' || errno == ERANGE ||
      !std::isfinite(value) || !std::isfinite(narrowed)) {
    return Status::InvalidParameter()
           << "invalid value for " << flag << ": " << text;
  }
  *out = narrowed;
  return Status::Ok();
}

void writeJsonString(std::ostream& out, std::string_view value) {
  out.put('"');
  for (unsigned char ch : value) {
    if (ch == '"') {
      out << "\\\"";
    } else if (ch == '\\') {
      out << "\\\\";
    } else if (ch < 0x20) {
      char escape[7];
      std::snprintf(escape, sizeof(escape), "\\u%04x",
                    static_cast<unsigned>(ch));
      out << escape;
    } else {
      out.put(static_cast<char>(ch));
    }
  }
  out.put('"');
}

void writeJsonMorphemes(std::ostream& out, const ConversionEngine& engine,
                        const std::string& rawInput,
                        const Candidate& candidate) {
  out << '[';
  for (size_t i = 0; i < candidate.morphemes.size(); ++i) {
    if (i != 0) {
      out << ',';
    }
    writeJsonString(out, engine.surfaceOf(rawInput, candidate.morphemes[i]));
  }
  out << ']';
}

void writeJsonPretty(std::ostream& out, const ConversionEngine& engine,
                     const std::string& rawInput,
                     const std::vector<Candidate>& candidates) {
  out << "{\n";
  out << "  \"input\": ";
  writeJsonString(out, rawInput);
  out << ",\n";
  out << "  \"candidates\": [";
  if (!candidates.empty()) {
    out << '\n';
    for (size_t i = 0; i < candidates.size(); ++i) {
      if (i != 0) {
        out << ",\n";
      }
      const Candidate& candidate = candidates[i];
      out << "    {\n";
      out << "      \"surface\": ";
      writeJsonString(out, candidate.surface);
      out << ",\n";
      out << "      \"morphemes\": ";
      writeJsonMorphemes(out, engine, rawInput, candidate);
      out << ",\n";
      out << "      \"score\": " << candidate.score << ",\n";
      out << "      \"rnn_score\": " << candidate.rnn_score << ",\n";
      out << "      \"linear_score\": " << candidate.linear_score << ",\n";
      out << "      \"local_score\": " << candidate.local_score << '\n';
      out << "    }";
    }
    out << '\n';
  }
  out << "  ]\n";
  out << "}\n";
}

void writeJsonCompact(std::ostream& out, const ConversionEngine& engine,
                      const std::string& rawInput,
                      const std::vector<Candidate>& candidates) {
  out << "{\"input\":";
  writeJsonString(out, rawInput);
  out << ",\"candidates\":[";
  for (size_t i = 0; i < candidates.size(); ++i) {
    if (i != 0) {
      out << ',';
    }
    const Candidate& candidate = candidates[i];
    out << "{\"surface\":";
    writeJsonString(out, candidate.surface);
    out << ",\"morphemes\":";
    writeJsonMorphemes(out, engine, rawInput, candidate);
    out << ",\"score\":" << candidate.score;
    out << ",\"rnn_score\":" << candidate.rnn_score;
    out << ",\"linear_score\":" << candidate.linear_score;
    out << ",\"local_score\":" << candidate.local_score;
    out << '}';
  }
  out << "]}\n";
}

void writeBlock(std::ostream& out, const ConversionEngine& engine,
                const std::string& rawInput,
                const std::vector<Candidate>& candidates, bool json,
                bool pretty) {
  if (!json) {
    for (const Candidate& candidate : candidates) {
      out << candidate.surface << '\n';
    }
    return;
  }
  if (pretty) {
    writeJsonPretty(out, engine, rawInput, candidates);
  } else {
    writeJsonCompact(out, engine, rawInput, candidates);
  }
}

}  // namespace

Status parseCliArgs(int argc, const char* const* argv, CliArgs* args) {
  bool has_model = false;
  bool has_positional = false;
  for (int i = 1; i < argc; ++i) {
    const std::string token = argv[i];
    if (token == "--model" || token == "--cache" || token == "--beam" ||
        token == "--nbest" || token == "--unknown-penalty" ||
        token == "--rnn-weight" || token == "--linear-weight" ||
        token == "--local-weight") {
      if (i + 1 >= argc) {
        return Status::InvalidParameter() << "missing value for " << token;
      }
      const std::string value = argv[++i];
      if (token == "--model") {
        args->model_path = value;
        has_model = true;
      } else if (token == "--cache") {
        args->cache_path = value;
      } else if (token == "--beam") {
        Status status =
            parsePositiveSize(token, value, &args->options.beam_width);
        if (!status.isOk()) {
          return status;
        }
      } else if (token == "--nbest") {
        Status status =
            parsePositiveSize(token, value, &args->options.nbest);
        if (!status.isOk()) {
          return status;
        }
      } else if (token == "--unknown-penalty") {
        Status status =
            parseFiniteFloat(token, value, &args->unknown_penalty);
        if (!status.isOk()) {
          return status;
        }
      } else if (token == "--rnn-weight") {
        Status status =
            parseFiniteFloat(token, value, &args->options.rnn_weight);
        if (!status.isOk()) {
          return status;
        }
      } else if (token == "--linear-weight") {
        Status status =
            parseFiniteFloat(token, value, &args->options.linear_weight);
        if (!status.isOk()) {
          return status;
        }
      } else {
        Status status =
            parseFiniteFloat(token, value, &args->options.local_weight);
        if (!status.isOk()) {
          return status;
        }
      }
    } else if (token == "--json") {
      args->json = true;
    } else if (token.size() >= 2 && token[0] == '-' && token[1] == '-') {
      return Status::InvalidParameter() << "unknown flag: " << token;
    } else {
      if (has_positional) {
        return Status::InvalidParameter()
               << "unexpected extra positional argument: " << token;
      }
      args->has_input = true;
      args->input = token;
      has_positional = true;
    }
  }
  if (!has_model) {
    return Status::InvalidParameter() << "missing required --model";
  }
  return Status::Ok();
}

int runCli(const CliArgs& args, const ConversionEngine& engine,
           std::istream& in, std::ostream& out, std::ostream& err) {
  (void)err;
  if (args.has_input) {
    const std::vector<Candidate> candidates =
        engine.convert(args.input, args.options);
    writeBlock(out, engine, args.input, candidates, args.json, args.json);
    out.flush();
    return 0;
  }
  std::string line;
  while (std::getline(in, line)) {
    const std::vector<Candidate> candidates =
        engine.convert(line, args.options);
    writeBlock(out, engine, line, candidates, args.json, false);
    out.flush();
  }
  return 0;
}

}  // namespace ime
}  // namespace jumanpp
