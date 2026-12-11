# Consultation Ledger — eternitype

Potential questions for the User, unresolved assumptions, and established answers.
Affected work is annotated as blocked (B) or proceeding (P).

## Open items

### C-5 [B] Conversion scoring cannot rank surface realizations (user requirement m1742)
User requirement (m1742): "sequence 着れい is not natural Japanese, regardless of
subsequent morphemes. scoring is broken for some reason." Diagnosis after Units 19/20:
the engine now GENERATES the gold chain for the problem input (beam diversity fixed that),
but scores it 6th-10th. Two measured causes, neither fixable by weights:

1. The stock RNN's vocabulary key is (baseform, pos): the surface realization is invisible
   to the model, so 着/切れ sentence-initial fragments and きれいな/海 are ranked only by
   lexical-sequence likelihood. Per-step values are unnormalized NCE logits (positive for
   frequent auxiliaries), and rare words take large negative hits (イルカ -7.77), so the
   additive sum is dominated by vocabulary frequency rather than conversion suitability.
2. The linear perceptron scores the CANDIDATE SURFACE text; measured (delegate probe,
   docs/phase5/INVESTIGATE-linear-input.md) it prefers kana-copy segmentations. Stock
   itself has the same property: on the KANA input it selects いるか/うみ as kana surfaces
   (its own linear -0.134 vs -4.042 for the gold sequence). The reading-text variant was
   tested and FALSIFIED: gold moves only rank 10 -> 9/10 on the problem input and no
   input's winner changes.

Weight grid at beam 64 on docs/example (13 (alpha,beta) points): no setting ranks the
problem input's gold first; beta>=0.5 fixes input 1 (矩形) but loses input 6 (親父), and
alpha=1/beta=0 loses input 1. Max measured Top-1 is 2/7 at alpha=0.0176/beta=1.0
(current default). Weight choice is therefore not the remedy; a scoring-side mechanism
(local-quality terms, or a generation-suitability constraint) is a design decision for
the User. Options and evidence are in the report to the User (docs/phase5/REPORT-scoring.md).

### C-6 [RESOLVED 2026-12-11] Beam diversity under score ties
Implemented in Unit 20 Stage B (src/decoder/beam_decoder.cpp): per-position survivor
selection with kSurfaceDiversityCap = 2 and kSegmentationDiversityCap = 8, applied only
when the incoming pool exceeds the width, followed by a best-first fill pass so the beam
never shrinks (keeps §17.3 large-width equivalence). Measured effect: the problem input's
gold is now generated (previously absent), and Top-5/Top-10/oracle rise from
0.43/0.43/0.43-0.57 to 0.43/0.57/0.71 at beam 64. See C-5 for the residual ranking defect.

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
