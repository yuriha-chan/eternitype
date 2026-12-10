// §9 batching probe: is an N-item ParallelStepData/ParallelContextData
// batch BIT-IDENTICAL to N single-row RnnScorer::step calls, and how much
// faster? Decides the memoization/perf unit design (TASKS.md Phase 4
// deferred item; measured after probe_latency).
//
// Baseline = the PUBLIC RnnScorer chain (§17.2-gate-verified bit-exact vs
// stock). Batch side = a minimal own-loaded MikolovRnn over the same model
// blobs, driven exactly like MikolovRnnImplParallel does for multi-row
// lattice batches. Compares scores + full 96-float hidden states bitwise.
//
// Usage: probe_batch <modelPath>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "core/env.h"
#include "core/impl/model_format.h"
#include "rnn/mikolov_rnn.h"
#include "util/array_slice.h"
#include "util/serialization.h"
#include "util/sliceable_array.h"

#include "jumanpp_ime/morphemes.h"
#include "jumanpp_ime/reading_index.h"
#include "jumanpp_ime/rnn_scorer.h"

using clock_type = std::chrono::steady_clock;
namespace jm = jumanpp::rnn::mikolov;
namespace jime = jumanpp::ime;

// Mirror of RnnHeaderMirror (src/scorer/rnn_scorer.cpp; serialized layout is
// binding). Copied so this probe never touches production internals.
struct HdrMirror {
  jumanpp::core::analysis::rnn::RnnInferenceConfig config;
  jumanpp::i32 unkIdx = 0;
  std::vector<jumanpp::u32> fields;
  jm::MikolovRnnModelHeader rnnHeader{};
};

template <typename Arch>
void Serialize(Arch& a, HdrMirror& o) {
  a & o.config.nceBias;
  a & o.config.unkConstantTerm;
  a & o.config.unkLengthPenalty;
  a & o.config.perceptronWeight;
  a & o.config.rnnWeight;
  a & o.config.eosSymbol;
  a & o.config.unkSymbol;
  a & o.config.rnnFields;
  a & o.config.fieldSeparator;
  a & o.unkIdx;
  a & o.fields;
  a & o.rnnHeader.layerSize;
  a & o.rnnHeader.maxentOrder;
  a & o.rnnHeader.maxentSize;
  a & o.rnnHeader.vocabSize;
  a & o.rnnHeader.nceLnz;
}

// 64-byte aligned batch buffers (Eigen::Map<Aligned64> requirement).
constexpr size_t kMaxN = 1024;
constexpr size_t kMaxCtx = 8;
alignas(64) static float g_ctx[kMaxN * 96];
alignas(64) static float g_emb[kMaxN * 96];
alignas(64) static float g_nce[kMaxN * 96];
alignas(64) static float g_newCtx[kMaxN * 96];
alignas(64) static float g_scores[kMaxN];
alignas(64) static jumanpp::i32 g_ctxIds[kMaxCtx * kMaxN];
alignas(64) static jumanpp::i32 g_rightIds[kMaxN];

static double msBetween(clock_type::time_point a, clock_type::time_point b) {
  return std::chrono::duration<double, std::milli>(b - a).count();
}

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s <modelPath>\n", argv[0]);
    return 1;
  }
  const std::string modelPath = argv[1];
  const size_t L = 96;

  jumanpp::core::JumanppEnv env;
  if (!env.loadModel(modelPath).isOk()) {
    fprintf(stderr, "FAIL: loadModel\n");
    return 1;
  }

  // Public baseline scorer.
  jime::RnnScorer rnn;
  if (!jime::RnnScorer::load(&env, &rnn).isOk()) {
    fprintf(stderr, "FAIL: RnnScorer::load\n");
    return 1;
  }
  jime::MorphemeDictionary dic;
  if (!jime::MorphemeDictionary::load(&env, &dic).isOk()) {
    fprintf(stderr, "FAIL: MorphemeDictionary::load\n");
    return 1;
  }
  if (!rnn.buildVocabMap(&dic, nullptr).isOk()) {
    fprintf(stderr, "FAIL: buildVocabMap\n");
    return 1;
  }

  // Batch-side minimal loader (mirrors RnnScorer::load minus the tries).
  auto mi = env.modelInfoCopy();
  const auto* part = mi.firstPartOf(jumanpp::core::model::ModelPartKind::Rnn);
  if (part == nullptr || part->data.size() != 7) {
    fprintf(stderr, "FAIL: RNN part shape\n");
    return 1;
  }
  HdrMirror hdr{};
  {
    jumanpp::util::serialization::Loader l{part->data[0]};
    if (!l.load(&hdr)) {
      fprintf(stderr, "FAIL: header parse\n");
      return 1;
    }
  }
  const size_t lsz = static_cast<size_t>(hdr.rnnHeader.layerSize);
  const size_t vsz = static_cast<size_t>(hdr.rnnHeader.vocabSize);
  const size_t msz = static_cast<size_t>(hdr.rnnHeader.maxentSize);
  if (lsz != L) {
    fprintf(stderr, "FAIL: unexpected layerSize %zu\n", lsz);
    return 1;
  }
  jumanpp::util::ArraySlice<float> rnnMatrix{
      reinterpret_cast<const float*>(part->data[3].data()), lsz * lsz};
  jumanpp::util::ArraySlice<float> maxentW{
      reinterpret_cast<const float*>(part->data[6].data()), msz};
  jm::MikolovRnn batchRnn;
  if (!batchRnn.init(hdr.rnnHeader, rnnMatrix, maxentW).isOk()) {
    fprintf(stderr, "FAIL: MikolovRnn::init\n");
    return 1;
  }
  // Same C-chain as RnnScorer::load: init -> load-quirk -> CLI override.
  if (hdr.config.rnnWeight.defined()) {
    batchRnn.setNceConstant(hdr.config.rnnWeight.value());
  }
  batchRnn.setNceConstant(5.62844432562f);
  const float* embData = reinterpret_cast<const float*>(part->data[4].data());
  const float* nceData = reinterpret_cast<const float*>(part->data[5].data());
  const size_t ctxLen = hdr.rnnHeader.maxentOrder > 1
                            ? static_cast<size_t>(hdr.rnnHeader.maxentOrder - 1)
                            : 1;
  if (ctxLen > kMaxCtx) {
    fprintf(stderr, "FAIL: ctxLen %zu\n", ctxLen);
    return 1;
  }
  fprintf(stderr, "[setup] layerSize=%zu vocabSize=%zu ctxLen=%zu maxentOrder=%u\n",
          lsz, vsz, ctxLen, hdr.rnnHeader.maxentOrder);

  // Distinct from-states: a 1000-step chain through known vocab ids.
  // NOTE: the hardcoded vocab ids below are RHS rnnIds (4104=きょう etc.).
  // The LHS values select dictionary records whose OWN rnnId must be known
  // (≠ unkIdx 11) — picked at runtime below so unk-exception items never
  // contaminate the Eigen-bit-comparison (they are excluded from batches by
  // construction in a batched adapter).
  std::vector<jime::MorphemeId> knownRecords;  // records with rnnId != unkId
  for (jime::MorphemeId idx = 0; knownRecords.size() < 16 && idx < 4000;
       ++idx) {
    if (dic.at(idx).rnnId != static_cast<uint32_t>(rnn.unkId())) {
      knownRecords.push_back(idx);
    }
  }
  if (knownRecords.size() < 16) {
    fprintf(stderr, "FAIL: not enough known records\n");
    return 1;
  }
  std::vector<jime::RnnState> states(kMaxN);
  states[0] = rnn.initialState();
  for (size_t i = 1; i < kMaxN; ++i) {
    const jime::MorphemeId mid = knownRecords[(i - 1) % knownRecords.size()];
    jime::RnnStepInput in;
    in.rnnId = dic.at(mid).rnnId;
    in.numCodepoints = 4;
    states[i] = rnn.step(states[i - 1], in).state;
  }

  // Batch items: item i = (states[i], known rnnId cycle, 4 cps).
  std::vector<jime::MorphemeId> itemRecs(knownRecords.begin(),
                                         knownRecords.begin() + 8);

  const size_t sizes[] = {2, 7, 64, 300, 1000};
  bool allExact = true;

  for (size_t N : sizes) {
    // ---- build the batch buffers ----
    for (size_t i = 0; i < N; ++i) {
      const uint32_t rid = dic.at(itemRecs[i % itemRecs.size()]).rnnId;
      std::memcpy(g_ctx + i * L, states[i].hidden.data(), L * sizeof(float));
      std::memcpy(g_emb + i * L, embData + (size_t)rid * L, L * sizeof(float));
      std::memcpy(g_nce + i * L, nceData + (size_t)rid * L, L * sizeof(float));
      for (size_t j = 0; j < ctxLen; ++j) {
        g_ctxIds[i * ctxLen + j] = states[i].lastId;
      }
      g_rightIds[i] = static_cast<jumanpp::i32>(rid);
    }
    std::memset(g_newCtx, 0, sizeof g_newCtx);
    std::memset(g_scores, 0, sizeof g_scores);

    jumanpp::util::ConstSliceable<jumanpp::i32> ctxIdsSl{
        jumanpp::util::ArraySlice<jumanpp::i32>{g_ctxIds, ctxLen * N}, ctxLen,
        N};
    jumanpp::util::ArraySlice<jumanpp::i32> rightSl{g_rightIds, N};
    jumanpp::util::ConstSliceable<float> ctxSl{
        jumanpp::util::ArraySlice<float>{g_ctx, L * N}, L, N};
    jumanpp::util::ConstSliceable<float> embSl{
        jumanpp::util::ArraySlice<float>{g_emb, L * N}, L, N};
    jumanpp::util::ConstSliceable<float> nceSl{
        jumanpp::util::ArraySlice<float>{g_nce, L * N}, L, N};
    jumanpp::util::Sliceable<float> newCtxSl{
        jumanpp::util::MutableArraySlice<float>{g_newCtx, L * N}, L, N};
    jumanpp::util::MutableArraySlice<float> scoreSl{g_scores, N};

    // ---- baseline: N public single-step calls ----
    std::vector<float> baseScore(N);
    std::vector<std::vector<float>> baseHidden(N);
    for (size_t i = 0; i < N; ++i) {
      jime::RnnStepInput in;
      in.rnnId = static_cast<uint32_t>(g_rightIds[i]);
      in.numCodepoints = 4;
      auto r = rnn.step(states[i], in);
      baseScore[i] = r.score;
      baseHidden[i] = r.state.hidden;
    }

    // ---- batched call (score, then transition) ----
    jm::ParallelStepData psd{ctxIdsSl, rightSl, ctxSl, nceSl, scoreSl};
    batchRnn.applyParallel(&psd);
    jm::ParallelContextData pcd{ctxSl, embSl, newCtxSl};
    batchRnn.computeNewParCtx(&pcd);

    // ---- bitwise comparison + diff quantification ----
    size_t scoreExact = 0, hiddenExact = 0;
    float maxScoreAbsDiff = 0.0f;
    for (size_t i = 0; i < N; ++i) {
      if (std::memcmp(&baseScore[i], &g_scores[i], sizeof(float)) == 0) {
        ++scoreExact;
      } else {
        const float a = baseScore[i], b = g_scores[i];
        const float d = a - b;
        const float ad = d < 0 ? -d : d;
        if (ad > maxScoreAbsDiff) maxScoreAbsDiff = ad;
        if (i < 2 || N == 64) {
          fprintf(stderr,
                  "  diff item %zu (rid=%d lastId=%d): base %a batch %a\n", i,
                  g_rightIds[i], states[i].lastId, a, b);
        }
      }
      if (std::memcmp(baseHidden[i].data(), g_newCtx + i * L,
                      L * sizeof(float)) == 0) {
        ++hiddenExact;
      }
    }
    const bool exact = scoreExact == N && hiddenExact == N;
    allExact = allExact && exact;
    fprintf(stderr,
            "[N=%4zu] score exact %zu/%zu (maxAbsDiff %.3e), hidden exact "
            "%zu/%zu -> %s\n",
            N, scoreExact, N, maxScoreAbsDiff, hiddenExact, N,
            exact ? "BIT-EXACT" : "DIFFERS");
    if (!exact) {
      for (size_t i = 0; i < N && i < 3; ++i) {
        fprintf(stderr, "  item %zu: base score %.8f batch %.8f\n", i,
                baseScore[i], g_scores[i]);
        float maxAbs = 0;
        for (size_t j = 0; j < L; ++j) {
          const float d = baseHidden[i][j] - g_newCtx[i * L + j];
          const float a = d < 0 ? -d : d;
          if (a > maxAbs) maxAbs = a;
        }
        fprintf(stderr, "  item %zu: hidden maxAbsDiff %.3e\n", i, maxAbs);
      }
    }

    // ---- component split: score-only and transition-only, both paths ----
    if (N == 300) {
      const int reps = 500;
      // 1-row transition (computeNewParCtx, N=1 buffers via slices of 1)
      jumanpp::util::ConstSliceable<float> ctx1{
          jumanpp::util::ArraySlice<float>{g_ctx, L}, L, 1};
      jumanpp::util::ConstSliceable<float> emb1{
          jumanpp::util::ArraySlice<float>{g_emb, L}, L, 1};
      jumanpp::util::Sliceable<float> out1{
          jumanpp::util::MutableArraySlice<float>{g_newCtx, L}, L, 1};
      auto t0 = clock_type::now();
      for (int r = 0; r < reps * 100; ++r) {
        jm::ParallelContextData pcd1{ctx1, emb1, out1};
        batchRnn.computeNewParCtx(&pcd1);
      }
      auto t1 = clock_type::now();
      // batch transition N=300
      auto t2 = clock_type::now();
      for (int r = 0; r < reps; ++r) {
        jm::ParallelContextData pcdN{ctxSl, embSl, newCtxSl};
        batchRnn.computeNewParCtx(&pcdN);
      }
      auto t3 = clock_type::now();
      // 1-row score (applyParallel N=1)
      jumanpp::util::ConstSliceable<jumanpp::i32> ctxIds1{
          jumanpp::util::ArraySlice<jumanpp::i32>{g_ctxIds, ctxLen}, ctxLen, 1};
      jumanpp::util::ArraySlice<jumanpp::i32> right1{g_rightIds, 1};
      jumanpp::util::ConstSliceable<float> nce1{
          jumanpp::util::ArraySlice<float>{g_nce, L}, L, 1};
      jumanpp::util::MutableArraySlice<float> score1{g_scores, 1};
      auto t4 = clock_type::now();
      for (int r = 0; r < reps * 100; ++r) {
        jm::ParallelStepData psd1{ctxIds1, right1, ctx1, nce1, score1};
        batchRnn.applyParallel(&psd1);
      }
      auto t5 = clock_type::now();
      // batch score N=300
      auto t6 = clock_type::now();
      for (int r = 0; r < reps; ++r) {
        jm::ParallelStepData psdN{ctxIdsSl, rightSl, ctxSl, nceSl, scoreSl};
        batchRnn.applyParallel(&psdN);
      }
      auto t7 = clock_type::now();
      const double tr1 = msBetween(t0, t1) * 1e6 / (reps * 100.0);
      const double trN = msBetween(t2, t3) * 1e6 / (reps * (double)N);
      const double sc1 = msBetween(t4, t5) * 1e6 / (reps * 100.0);
      const double scN = msBetween(t6, t7) * 1e6 / (reps * (double)N);
      fprintf(stderr,
              "[split] transition 1-row %6.0f ns vs batch(N=300) %6.0f ns/item "
              "(%.1fx)\n[split] score     1-row %6.0f ns vs batch(N=300) "
              "%6.0f ns/item (%.1fx)\n",
              tr1, trN, tr1 / trN, sc1, scN, sc1 / scN);
    }

    // ---- timing: batch once vs N single calls (score+transition) ----
    const int reps = 200;
    auto b0 = clock_type::now();
    for (int r = 0; r < reps; ++r) {
      jm::ParallelStepData psd2{ctxIdsSl, rightSl, ctxSl, nceSl, scoreSl};
      batchRnn.applyParallel(&psd2);
      jm::ParallelContextData pcd2{ctxSl, embSl, newCtxSl};
      batchRnn.computeNewParCtx(&pcd2);
    }
    auto b1 = clock_type::now();
    auto s0 = clock_type::now();
    for (int r = 0; r < reps; ++r) {
      for (size_t i = 0; i < N; ++i) {
        jime::RnnStepInput in;
        in.rnnId = static_cast<uint32_t>(g_rightIds[i]);
        in.numCodepoints = 4;
        auto r2 = rnn.step(states[i], in);
        // keep results alive (read score) so the call is not dead
        g_scores[i < kMaxN ? 0 : 0] = r2.score;
      }
    }
    auto s1 = clock_type::now();
    const double batchNs = msBetween(b0, b1) * 1e6 / (reps * (double)N);
    const double singleNs = msBetween(s0, s1) * 1e6 / (reps * (double)N);
    fprintf(stderr,
            "[N=%4zu] batch %7.0f ns/item, single %7.0f ns/item -> speedup "
            "%.1fx\n",
            N, batchNs, singleNs, singleNs / batchNs);
  }

  // Shared-state batch: one survivor state × many transitions (the decoder's
  // actual per-position shape). N=64 items all from states[0], distinct rids.
  {
    const size_t N = 64;
    for (size_t i = 0; i < N; ++i) {
      const uint32_t rid = dic.at(itemRecs[i % itemRecs.size()]).rnnId;
      std::memcpy(g_ctx + i * L, states[0].hidden.data(), L * sizeof(float));
      std::memcpy(g_emb + i * L, embData + (size_t)rid * L, L * sizeof(float));
      std::memcpy(g_nce + i * L, nceData + (size_t)rid * L, L * sizeof(float));
      for (size_t j = 0; j < ctxLen; ++j) {
        g_ctxIds[i * ctxLen + j] = states[0].lastId;
      }
      g_rightIds[i] = static_cast<jumanpp::i32>(rid);
    }
    std::vector<float> baseScore(N);
    std::vector<std::vector<float>> baseHidden(N);
    for (size_t i = 0; i < N; ++i) {
      jime::RnnStepInput in;
      in.rnnId = static_cast<uint32_t>(g_rightIds[i]);
      in.numCodepoints = 4;
      auto r = rnn.step(states[0], in);
      baseScore[i] = r.score;
      baseHidden[i] = r.state.hidden;
    }
    jumanpp::util::ConstSliceable<jumanpp::i32> ctxIdsSl{
        jumanpp::util::ArraySlice<jumanpp::i32>{g_ctxIds, ctxLen * N}, ctxLen,
        N};
    jumanpp::util::ArraySlice<jumanpp::i32> rightSl{g_rightIds, N};
    jumanpp::util::ConstSliceable<float> ctxSl{
        jumanpp::util::ArraySlice<float>{g_ctx, L * N}, L, N};
    jumanpp::util::ConstSliceable<float> embSl{
        jumanpp::util::ArraySlice<float>{g_emb, L * N}, L, N};
    jumanpp::util::ConstSliceable<float> nceSl{
        jumanpp::util::ArraySlice<float>{g_nce, L * N}, L, N};
    jumanpp::util::Sliceable<float> newCtxSl{
        jumanpp::util::MutableArraySlice<float>{g_newCtx, L * N}, L, N};
    jumanpp::util::MutableArraySlice<float> scoreSl{g_scores, N};
    jm::ParallelStepData psd{ctxIdsSl, rightSl, ctxSl, nceSl, scoreSl};
    batchRnn.applyParallel(&psd);
    jm::ParallelContextData pcd{ctxSl, embSl, newCtxSl};
    batchRnn.computeNewParCtx(&pcd);
    size_t scoreExact = 0, hiddenExact = 0;
    for (size_t i = 0; i < N; ++i) {
      if (std::memcmp(&baseScore[i], &g_scores[i], sizeof(float)) == 0) {
        ++scoreExact;
      }
      if (std::memcmp(baseHidden[i].data(), g_newCtx + i * L,
                      L * sizeof(float)) == 0) {
        ++hiddenExact;
      }
    }
    const bool exact = scoreExact == N && hiddenExact == N;
    allExact = allExact && exact;
    fprintf(stderr,
            "[shared-state N=64] score exact %zu/%zu, hidden exact %zu/%zu "
            "-> %s\n",
            scoreExact, N, hiddenExact, N, exact ? "BIT-EXACT" : "DIFFERS");
  }

  fprintf(stderr, "%s\n", allExact ? "VERDICT: ALL BATCH SIZES BIT-EXACT"
                                   : "VERDICT: BATCHING DIFFERS BITWISE");
  return allExact ? 0 : 2;
}
