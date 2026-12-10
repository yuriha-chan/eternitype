# Phase 0 Exploration C — RNN language model internals (design §5.3)

Source tree: /workspace/jumanpp-ime/third_party/jumanpp (v2.0.0-rc4). READ-ONLY.
Likely locations: src/rnn/ (mikolov_rnn.{h,cc}, simple_rnn_impl.h, legacy/),
src/core/analysis/ (rnn scorer used during beam analysis — search for Rnn*, rnn,
NgramSkeleton?, NeuralScore?), src/core/analysis/scorer or features_impl usage.

GOAL CONTEXT: we will use the pretrained RNN LM as a standalone scorer over our OWN
generated morpheme sequences (no jumanpp lattice). We must know exactly how to
replicate jumanpp's own scoring so our scores are numerically compatible (§17.2).

## Questions (design.md §5.3 verbatim)

1. RNN vocabulary key construction: how is the key string for a morpheme built
   (surface? reading? normalized form? baseform+POS?)? Cite the exact code that
   builds the key. What type is the key (string, hash)?
2. Conversion morpheme→RNN vocab ID: exact function/API; behavior when the key is
   OOV (unknown word handling — UNK ID? hash bucket? fallback).
3. BOS and EOS handling: special IDs? How does the scorer treat sentence start/end?
4. Hidden state: type, initialization (BOS state), how to COPY a state (copyable
   struct? clone method? plain memcpy of POD?), how states are stored during beam
   search in jumanpp's own code (this tells us how to branch safely).
5. Scoring the next morpheme given a state: exact function; is it non-destructive
   (state in → new state out) or in-place? Inputs and outputs, units (log-prob?
   raw logits? normalized?). SCORE SIGN AND SCALE: find where scores enter the total
   node score (the α combination, any sign flip, any per-length normalization or
   feature scaling). This is critical: we must reproduce exact arithmetic.
6. Batch/multi-candidate evaluation: does the RNN scorer support evaluating multiple
   next-morphemes from one state efficiently (e.g. output layer over full vocab)?
   How does jumanpp's own beam search use it?
7. Modification scope: to score OUR OWN morpheme sequences without running jumanpp's
   analysis pipeline, what is the minimal set of headers/classes to instantiate
   (RNN model object from env + vocab mapping + state ops)? Is there any hard
   coupling to the lattice (e.g. scorer takes Lattice objects) that would need an
   adapter or a small patch? List the coupling points with file:line.

## Report format (≤ 8000 chars total)

Write report to: /workspace/jumanpp-ime/docs/phase0/REPORT-C.md
- Answer each question by number; cite `path:line` for every claim.
- Include exact signatures for: key construction, vocab lookup, state init/copy,
  step scoring. Quote small key code fragments if essential (≤ 10 lines each).
- Explicitly state the score's numeric meaning (log-prob of what, base, sign) as
  far as the source shows; if genuinely unclear, say UNKNOWN and show the arithmetic
  site you found.
