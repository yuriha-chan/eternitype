// §9 memoization MEASUREMENT probe (deferred from Unit 9; TASKS.md Phase 4
// entry). Measures decode() latency on the §17.4 inputs at §13 defaults
// (beam 64 / nbest 10, warm) against §19 targets (<=50ms short, <=200ms
// long), decomposes per-decode cost into scorer-step share vs residual
// (constraint expand + decoder bookkeeping), and micro-benchmarks the
// suspect hotspots: ProductionScorer::step (normalize-per-call + RNN) vs
// RnnScorer::step direct, and normalize() alone.
//
// Usage: probe_latency <modelPath> [budget_ms_per_input=800]
// Exit 0 on success; stderr for sanity failures.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "core/env.h"

#include "jumanpp_ime/adapters.h"
#include "jumanpp_ime/constraint.h"
#include "jumanpp_ime/decoder.h"
#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/normalize.h"
#include "jumanpp_ime/reading_index.h"
#include "jumanpp_ime/reading_index_cache.h"
#include "jumanpp_ime/rnn_scorer.h"
#include "jumanpp_ime/unknown.h"

using clock_type = std::chrono::steady_clock;

namespace jime = jumanpp::ime;

// Counting wrapper (17.3-style fake seam, delegation only): observes the
// scoring volume per decode without touching production code. Since Unit
// 12 the decoder calls stepBatch; the batch override delegates whole
// batches so the BATCHED production path is what gets timed, while
// counting scored pairs (itemCalls) and batch invocations (batchCalls).
class CountingScorer final : public jime::DecoderScorer {
 public:
  explicit CountingScorer(const jime::DecoderScorer& inner) : inner_(&inner) {}

  jime::RnnState initialState() const override {
    return inner_->initialState();
  }
  jime::RnnStepResult step(const jime::RnnState& from,
                           jime::MorphemeId morpheme) const override {
    ++stepCalls;
    return inner_->step(from, morpheme);
  }
  std::vector<jime::RnnStepResult> stepBatch(
      const std::vector<const jime::RnnState*>& states,
      const std::vector<jime::BatchRequest>& requests) const override {
    ++batchCalls;
    itemCalls += requests.size();
    return inner_->stepBatch(states, requests);
  }
  float finish(const jime::RnnState& from) const override {
    ++finishCalls;
    return inner_->finish(from);
  }

  void reset() {
    stepCalls = finishCalls = 0;
    batchCalls = itemCalls = 0;
  }

  const jime::DecoderScorer* inner_;
  mutable uint64_t stepCalls = 0;
  mutable uint64_t finishCalls = 0;
  mutable uint64_t batchCalls = 0;
  mutable uint64_t itemCalls = 0;
};

static double msBetween(clock_type::time_point a, clock_type::time_point b) {
  return std::chrono::duration<double, std::milli>(b - a).count();
}

static uint64_t readVmHwm() {
  FILE* f = fopen("/proc/self/status", "r");
  if (!f) return 0;
  char line[256];
  uint64_t kb = 0;
  while (fgets(line, sizeof line, f)) {
    if (sscanf(line, "VmHWM: %lu kB", &kb) == 1) break;
  }
  fclose(f);
  return kb;
}

struct Timings {
  double meanMs = 0.0;
  double minMs = 0.0;
  uint64_t iters = 0;
  uint64_t steps = 0;   // scored pairs (stepBatch items; == step() calls pre-U12)
  uint64_t batches = 0;  // stepBatch invocations
  uint64_t finishes = 0;
};

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s <modelPath> [budget_ms_per_input]\n", argv[0]);
    return 1;
  }
  const std::string modelPath = argv[1];
  const double budgetMs = argc > 2 ? atof(argv[2]) : 800.0;

  // ---- setup (timed once for the record; not part of decode() targets) ----
  const auto t0 = clock_type::now();
  jumanpp::core::JumanppEnv env;
  if (!env.loadModel(modelPath).isOk()) {
    fprintf(stderr, "FAIL: env.loadModel(%s)\n", modelPath.c_str());
    return 1;
  }
  jime::MorphemeDictionary dic;
  if (!jime::MorphemeDictionary::load(&env, &dic).isOk()) {
    fprintf(stderr, "FAIL: MorphemeDictionary::load\n");
    return 1;
  }
  jime::RnnScorer rnn;
  if (!jime::RnnScorer::load(&env, &rnn).isOk()) {
    fprintf(stderr, "FAIL: RnnScorer::load\n");
    return 1;
  }
  jime::RnnVocabStats vocabStats;
  if (!rnn.buildVocabMap(&dic, &vocabStats).isOk()) {
    fprintf(stderr, "FAIL: buildVocabMap\n");
    return 1;
  }
  jime::ReadingIndexIdentity identity;
  if (!jime::computeReadingIndexIdentity(env, modelPath, &identity).isOk()) {
    fprintf(stderr, "FAIL: computeReadingIndexIdentity\n");
    return 1;
  }
  jime::ReadingIndex index;
  const std::string cachePath = "/tmp/opencode/reading_index.cache";
  if (!jime::loadOrBuildReadingIndex(cachePath, identity, dic, &index).isOk()) {
    fprintf(stderr, "FAIL: loadOrBuildReadingIndex\n");
    return 1;
  }
  const auto t1 = clock_type::now();
  fprintf(stderr, "[setup] env+dic+rnn+vocab+index: %.1f ms (dic %zu recs, "
          "index %zu readings, cache %s)\n",
          msBetween(t0, t1), dic.size(), index.numReadings(),
          "loadOrBuild");

  // ---- micro-benchmarks over the suspect components ----
  // Adapter step (normalize + RNN delegate) vs direct RnnScorer::step vs
  // normalize() alone. Dictionary path, BOS state, cycling ids 0..19999.
  const jime::ProductionScorer adapter(rnn, dic);
  const jime::RnnState bos = rnn.initialState();
  {
    const size_t N = 20000, M = 200000;
    std::vector<jime::RnnState> states(M);
    // adapter step cost
    auto a0 = clock_type::now();
    for (size_t k = 0; k < M; ++k) {
      const size_t id = k % N;
      auto r = adapter.step(bos, (jime::MorphemeId)id);
      states[k].lastId = r.state.lastId;
    }
    auto a1 = clock_type::now();
    // direct rnn step cost (no normalize, prebuilt input)
    std::vector<jime::RnnStepInput> inputs(N);
    for (size_t id = 0; id < N; ++id) {
      inputs[id].rnnId = dic.at(id).rnnId;
      inputs[id].numCodepoints = 4;
    }
    auto r0 = clock_type::now();
    volatile float sink = 0.0f;
    for (size_t k = 0; k < M; ++k) {
      const size_t id = k % N;
      auto r = rnn.step(bos, inputs[id]);
      sink += r.score;
    }
    auto r1 = clock_type::now();
    // normalize() alone over the same readings
    std::vector<std::string_view> readings(N);
    for (size_t id = 0; id < N; ++id) {
      auto sp = dic.reading(id);
      readings[id] = std::string_view(sp.data(), sp.size());
    }
    auto n0 = clock_type::now();
    volatile size_t sink2 = 0;
    for (size_t k = 0; k < M; ++k) {
      const size_t id = k % N;
      sink2 += jime::normalize(readings[id]).size();
    }
    auto n1 = clock_type::now();
    // batched adapter cost (the Unit-12 decode shape: one survivor state
    // x B requests per position; same id cycle as the per-item loop above)
    const size_t B = 64;
    std::vector<const jime::RnnState*> oneState{&bos};
    std::vector<jime::BatchRequest> reqs;
    reqs.reserve(B);
    for (size_t k = 0; k < B; ++k) {
      reqs.push_back({0u, (jime::MorphemeId)(k % N)});
    }
    auto b0 = clock_type::now();
    for (size_t k = 0; k < M / B; ++k) {
      auto v = adapter.stepBatch(oneState, reqs);
      sink += v.front().score;
    }
    auto b1 = clock_type::now();
    fprintf(stderr,
            "[micro] ProductionScorer::step : %7.0f ns/call (%zu calls)\n"
            "[micro] RnnScorer::step direct  : %7.0f ns/call\n"
            "[micro] normalize(reading)     : %7.0f ns/call\n"
            "[micro] stepBatch (B=%zu)      : %7.0f ns/item\n",
            msBetween(a0, a1) * 1e6 / (double)M, (size_t)M,
            msBetween(r0, r1) * 1e6 / (double)M,
            msBetween(n0, n1) * 1e6 / (double)M,
            B, msBetween(b0, b1) * 1e6 / (double)M);
  }

  // ---- decode() timing per input (budgeted loop, warm) ----
  struct Case {
    const char* utf8;
    const char* label;
    double targetMs;  // §19: short <=50, long <=200
  };
  const std::vector<Case> cases = {
      {"はし", "はし", 50.0},
      {"ほんをよんだ", "ほんをよんだ", 50.0},
      {"きょうはいしゃにいく", "きょうはいしゃにいく", 50.0},
      {"とうきょうだいがく", "とうきょうだいがく", 50.0},
      {"コンピューター", "コンピューター", 50.0},
      {"てすとようみとうろくご", "てすとようみとうろくご", 50.0},
      {"にわにはにわにわとりがいる", "にわにはにわにわとりがいる", 50.0},
      {"きょうはいしゃにいってからほんをよんだ",
       "きょうはいしゃにいってからほんをよんだ(long)", 200.0},
      {"とうきょうだいがくのだいがくいんせいはみんなでほんをよんでがっこう"
       "へかえってねる",
       "…がっこうへかえってねる(long)", 200.0},
  };

  jime::ConversionOptions options;  // §13 defaults: beam 64, nbest 10
  fprintf(stderr,
          "[config] beam_width=%zu nbest=%zu alpha=%.2f budget=%.0f ms/input\n",
          options.beam_width, options.nbest, options.rnn_weight, budgetMs);

  printf("%-40s %4s %6s %9s %9s %11s %8s %8s  %s\n", "input", "cps", "nbest",
         "mean_ms", "min_ms", "pairs/dec", "bat/dec", "fin/dec", "top1");

  for (const auto& c : cases) {
    const std::u32string input = jime::normalize(c.utf8);
    jime::UnknownMorphemeGenerator gen(input, (jime::MorphemeId)dic.size());
    jime::ExactReadingWithFallbackConstraint constraint(index, input, gen);
    const jime::ProductionScorer production(rnn, dic, &gen);
    const jime::DictionarySurfaces surfaces(dic, &gen);
    CountingScorer counting(production);
    const jime::BeamDecoder decoder(counting, surfaces);

    // warmup
    for (int w = 0; w < 3; ++w) {
      auto v = decoder.decode(constraint, options);
      if (v.empty()) {
        fprintf(stderr, "FAIL: decode returned empty for %s\n", c.utf8);
        return 1;
      }
    }
    counting.reset();

    Timings tm;
    double best = 1e18;
    clock_type::time_point loopStart = clock_type::now();
    const uint64_t maxIters = 100000;
    std::string top1;
    for (uint64_t it = 0;; ++it) {
      auto d0 = clock_type::now();
      auto cands = decoder.decode(constraint, options);
      auto d1 = clock_type::now();
      const double ms = msBetween(d0, d1);
      if (ms < best) best = ms;
      if (it == 0 && !cands.empty()) top1 = cands.front().surface;
      tm.steps = counting.itemCalls;  // scored pairs (== step() calls pre-U12)
      tm.batches = counting.batchCalls;
      tm.finishes = counting.finishCalls;
      counting.reset();
      const double total = msBetween(loopStart, clock_type::now());
      if (total >= budgetMs || it >= maxIters) {
        tm.meanMs = total / (double)(it + 1);
        tm.minMs = best;
        tm.iters = it + 1;
        break;
      }
    }

    // sanity: re-decode once, candidates nonempty, print top-1
    auto cands = decoder.decode(constraint, options);
    if (cands.empty()) {
      fprintf(stderr, "FAIL: final decode empty for %s\n", c.utf8);
      return 1;
    }
    const bool pass = tm.meanMs <= c.targetMs;
    printf("%-40s %4zu %6zu %9.3f %9.3f %11lu %8lu %8lu  %s%s\n", c.label,
           input.size(), cands.size(), tm.meanMs, tm.minMs,
           (unsigned long)tm.steps, (unsigned long)tm.batches,
           (unsigned long)tm.finishes,
           top1.c_str(), pass ? "" : "  <-- OVER TARGET");
  }

  printf("[rss] VmHWM = %lu kB (%.1f MB)\n",
         (unsigned long)readVmHwm(), readVmHwm() / 1024.0);
  return 0;
}
