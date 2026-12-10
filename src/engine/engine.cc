// Unit 13 (Phase 4): ConversionEngine public API (design §13).
// BINDING plan: docs/phase4/IMPLPLAN-13-conversion-engine.md.
#include "eternitype/engine.h"

// JumanppEnv must be complete where ConversionEngine's destructor is
// instantiated (unique_ptr member) and where load() constructs it.
#include "core/env.h"

#include "eternitype/adapters.h"
#include "eternitype/constraint.h"
#include "eternitype/normalize.h"
#include "eternitype/reading_index_cache.h"
#include "eternitype/unknown.h"

using jumanpp::Status;
using jumanpp::StringPiece;
namespace core = jumanpp::core;

namespace eternitype {

ConversionEngine::ConversionEngine() = default;
ConversionEngine::~ConversionEngine() = default;

Status ConversionEngine::load(const ModelConfig& config,
                               ConversionEngine* result) {
  if (result == nullptr) {
    return Status::InvalidParameter() << "result must not be null";
  }
  if (config.model_path.empty()) {
    return Status::InvalidParameter() << "model_path must not be empty";
  }
  result->env_ = std::make_unique<core::JumanppEnv>();
  JPP_RETURN_IF_ERROR(result->env_->loadModel(
      StringPiece{config.model_path.data(), config.model_path.size()}));
  result->dic_ = std::make_unique<MorphemeDictionary>();
  JPP_RETURN_IF_ERROR(
      MorphemeDictionary::load(result->env_.get(), result->dic_.get()));
  result->rnn_ = std::make_unique<RnnScorer>();
  // RnnLoadConfig defaults == jumandic.conf.in (shipped invocation).
  JPP_RETURN_IF_ERROR(
      RnnScorer::load(result->env_.get(), result->rnn_.get()));
  JPP_RETURN_IF_ERROR(result->rnn_->buildVocabMap(result->dic_.get(), nullptr));
  StemRule stemRule;
  JPP_RETURN_IF_ERROR(resolveStemRule(*result->env_, *result->dic_,
                                      config.stem_penalty, &stemRule));
  result->stemPenalty_ = stemRule.penalty;
  result->stemPosId_ = stemRule.posId;
  result->stemConjFormId_ = stemRule.conjFormId;
  ReadingIndexIdentity identity;
  JPP_RETURN_IF_ERROR(computeReadingIndexIdentity(
      *result->env_, config.model_path, &identity));
  result->index_ = std::make_unique<ReadingIndex>();
  JPP_RETURN_IF_ERROR(loadOrBuildReadingIndex(
      config.cache_path, identity, *result->dic_, result->index_.get()));
  result->unknownPenalty_ = config.unknown_penalty;
  result->loaded_ = true;
  return Status::Ok();
}

std::vector<Candidate> ConversionEngine::convert(
    std::string_view reading, const ConversionOptions& options) const {
  if (!loaded_) return {};
  if (options.beam_width == 0 || options.nbest == 0) return {};
  std::u32string norm = normalize(reading);
  UnknownMorphemeGenerator gen{norm, static_cast<MorphemeId>(dic_->size())};
  ExactReadingWithFallbackConstraint constraint{*index_, norm, gen};
  ProductionScorer scorer{*rnn_, *dic_, &gen, unknownPenalty_,
                          StemRule{stemPenalty_, stemPosId_, stemConjFormId_}};
  DictionarySurfaces surfaces{*dic_, &gen};
  BeamDecoder decoder{scorer, surfaces};
  return decoder.decode(constraint, options);
}

std::string ConversionEngine::surfaceOf(std::string_view rawReading,
                                        MorphemeId id) const {
  if (!loaded_) return {};
  if (id < dic_->size()) {
    auto sp = dic_->surface(id);
    return std::string(sp.data(), sp.size());
  }
  std::u32string norm = normalize(rawReading);
  size_t p = static_cast<size_t>(id) - dic_->size();
  if (p >= norm.size()) return {};
  return toUtf8(norm.substr(p, 1));
}

std::u32string ConversionEngine::readingOf(std::string_view rawReading,
                                            MorphemeId id) const {
  if (!loaded_) return {};
  if (id < dic_->size()) {
    auto sp = dic_->reading(id);
    return normalize(std::string_view(sp.data(), sp.size()));
  }
  std::u32string norm = normalize(rawReading);
  size_t p = static_cast<size_t>(id) - dic_->size();
  if (p >= norm.size()) return {};
  return norm.substr(p, 1);
}

size_t ConversionEngine::dictionarySize() const {
  return loaded_ ? dic_->size() : 0;
}

float ConversionEngine::unknownPenalty() const { return unknownPenalty_; }

// Echo of the configured stem penalty (resolved by load(); disabled = 0).
float ConversionEngine::stemPenalty() const { return stemPenalty_; }

}  // namespace eternitype
