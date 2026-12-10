# Phase 0 Exploration D — Linear model features (design §5.4)

Source tree: /workspace/jumanpp-ime/third_party/jumanpp (v2.0.0-rc4). READ-ONLY.
Likely locations: src/core/features_api.{h,cc}, src/core/analysis/features_impl.*,
src/core/analysis/scorer/*, src/core/spec/ (feature spec), training/ (how features
were defined), and perceptron weights storage in model.

GOAL CONTEXT: Phase 5 will re-rank fixed morpheme sequences with the existing linear
(perceptron) model WITHOUT re-running jumanpp's lattice analysis (design §12 Phase A).
We need the feature taxonomy to know which features are computable on our own
generated sequences.

## Questions (design.md §5.4 verbatim)

1. Where are features computed (function/class), and how is the feature→weight
   mapping applied (feature hashing? explicit IDs? FNV/other hash into weight table)?
   Give exact code sites.
2. Classify the features into three categories (cite each with file:line):
   (a) depend only on the morpheme's own attributes (surface, baseform, POS, ...);
   (b) depend on relations BETWEEN morphemes (prev/next surface, POS n-grams, ...);
   (c) depend on the RAW INPUT surface string and input position (raw text features,
       char-type/position features).
3. For category (c): confirm design.md's warning — these features would be WRONG if
   fed kana input as the raw surface. Identify exactly which features read the raw
   input text or positions.
4. Is there an API to compute features for a GIVEN sequence of morphemes (not from
   jumanpp's lattice)? E.g. feature computation taking nodes we construct ourselves?
   If yes, cite it. If no, name the closest entry point and the minimal adaptation.
5. Where are the linear model weights stored after model load (class, container)?
6. Any documented feature list/spec (codegen? spec/*.proto? training scripts) worth
   citing as the authoritative feature list?

## Report format (≤ 6000 chars total)

Write report to: /workspace/jumanpp-ime/docs/phase0/REPORT-D.md
- Answer by number; cite `path:line` for every claim.
- The 3-way classification should list feature GROUPS with representative names,
  not necessarily every individual feature.
- UNKNOWN + what you checked, for anything unresolved.
