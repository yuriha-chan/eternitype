# Consultation Ledger — eternitype

Potential questions for the User, unresolved assumptions, and established answers.
Affected work is annotated as blocked (B) or proceeding (P).

## Open items

### C-5 [B] Scoring calibration and engine default weights
Measured (Unit 19, docs/phase5/eval/accuracy.md): RNN-only (design §3 defaults alpha=1
beta=0) scores Top-1 0.00; stock-like weighting (alpha=0.0176, beta=1.0, gamma=1.0) scores
Top-1 0.29 (0.43 at beam 256) and is the best measured config. Cause is structural: the
per-step score is an unnormalized NCE logit (positive values for frequent auxiliaries), so
summing logits across segmentations with different step counts is not length-comparable —
the user's observed "scoring is broken" (着れいな preferred over きれいな mid-path).
Changing engine default weights was reserved to the User (pending since Unit 15);
per-step normalisation was measured to invert the correct choice and is not proposed.

### C-6 [B] Beam diversity under score ties
At width 512, one position held only 7 distinct reading segmentations; 512 slots were
filled by record variants (same reading/surface, different baseform/pos or unkId) that
score identically. Design §9 forbids merging hypotheses that differ in surface/reading/
linear history, and §10 dedupes surfaces only at completion — so width is spent before a
competing segmentation survives (gold きれいな chain reached rank 475 at that position).
User requirement (m1742): beams must not be saturated by one segmentation. Mechanism
(per-position exact-surface cap vs per-segmentation cap, K value) is a search-side policy
decision pending; scoring unchanged by it.

### C-2 [P] Scope of "implement"
Design defines MVP = Phase 4 (§21) and phases 5–8 beyond. Proceeding in phase order;
0–4 committed first. No user clarification requested yet — phase order is itself specified.

## Resolved

### C-4 [RESOLVED 2026-12-10] Where §11 unknown-fallback transitions integrate
Ruling (Lead, at the §11 unit's IMPLPLAN as scheduled): option (A) refined — a NEW
composite Constraint class (exact-reading dictionary transitions ∪ fallback transitions;
e.g. ExactReadingWithFallbackConstraint) per §23 "new input modes = new Constraint
classes". NO decoder change (§10.2's pseudocode keeps the constraint as sole transition
source; it stays 擬似コード-labeled but is honored); scoring uses
the EXISTING stock unknown handling in RnnScorer (resolveUnknownId + unkId exception —
§11 "既存モデルの未知語処理を使用する"). Fallback morphemes = synthetic ids ≥ dic.size()
with fragments owned by an UnknownMorphemeGenerator side table (surface = reading =
input fragment, is_unknown), passed to ProductionScorer/DictionarySurfaces as an optional
third construction argument (nullptr = dictionary-only mode; existing tests unaffected).
Option (B) (separate generator merged by the decoder) REJECTED: adds a new mechanism to
the search component and breaks the §10.2 sole-source shape, contra §23.
Penalty plumbing CORRECTED (design-verbatim): §3 defines S_local as the surface-choice/unknown-handling additional score and §3 note says additional scores are zero EXCEPT unknown handling — the unknown penalty is the per-morpheme LOCAL score on the adapter's unknown path (γ-scaled, reported in Candidate.local_score), NOT §8's Transition.penalty (which stays 0.0 and remains reserved for §16 constraints, per Unit 8's note). Unit 9's fixed op order already reserves the γ·local slot; decoder.h's Candidate comment says "local_score = 0.0 until §11 wiring" — this unit wires it. RnnStepResult gains an additive local_score field (default 0.0f; fakes unaffected).
Penalty default: §11 mandates deciding after investigating the dictionary score
distribution — probe at docs/phase3/probes/probe_unkdist.cpp over the 7 §17.4
inputs (n=1845 dic transitions): 1-cp unk exception −6.4048 vs dic p50 −9.15 /
p75 −7.15 → unpenalized unknowns would OUTSCORE the typical dictionary step.
Default = 3.0 (1-cp unknown ≈ −9.40, just below the dic median band; whole-span
unknown chains lose to any reasonable dic parse while remaining available when
no dic parse exists). Configurable (§11 設定可能) via the ProductionScorer
constructor; a scoring parameter belongs to the scoring component (§23).
Kana-run single-unknown transitions (§11 "必要に応じて" = optional) deferred with
rationale; 1-char fallback from every position is the mandated minimum.

### C-1 [RESOLVED 2026-12-10] Real-model runtime constraints — RAM is NOT a blocker
Measured with stock binary on the pinned model (docs/phase0/REPORT-E-stock-runtime.md):
peak RSS 67MB (model is mmap'd read-only, demand-faulted, page-cache backed) with >1.6GB
headroom; model load ≈30ms warm; ≈0.35ms/sentence warm. Design §19 latency targets are
comfortable at stock scale; our beam search adds cost to be measured in Phase 3/4.

### C-3 [RESOLVED 2026-12-10] Juman++ patch policy — build-system-only patch, validated
Design §2 (minimal Juman++ changes) + §22 (patch artifact) satisfied: ZERO upstream
feature-code changes; the only artifact is a CMake-only integration patch enabling
add_subdirectory use: docs/patches/jumanpp-2.0.0-rc4-add-subdirectory.patch (10 files,
174 diff lines: CMAKE_SOURCE_DIR→CMAKE_CURRENT_SOURCE_DIR ×2; quoted protobuf if();
JPP_ENABLE_TESTS gating + 11 unguarded test-target references wrapped ×8 files).
Validated end-to-end: consumer trial (/tmp/opencode/jpp-subdir-trial) configures (exit 0),
builds 23/23 targets, links jpp_core+jpp_rnn, constructs jumanpp::core::JumanppEnv;
patch dry-run exit 0 + applied copy byte-identical 10/10 files vs working tree.
Pending User review of the patch at delivery (§22).

## Established answers
(none yet)
