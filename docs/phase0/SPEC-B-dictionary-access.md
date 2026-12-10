# Phase 0 Exploration B — Dictionary access (design §5.2)

Source tree: /workspace/jumanpp-ime/third_party/jumanpp (v2.0.0-rc4). READ-ONLY.
Likely locations: src/core/dic/, src/core/analysis/ (dictionary impl during analysis),
src/jumandic/ (jumandic-specific dictionary). Also check how the analysis pipeline
fetches dictionary entries (src/core/analysis/*, e.g. nodes built from dic).

## Questions (design.md §5.2 verbatim topics)

We need to build a reading index over ALL dictionary entries (reading → morpheme
candidate list). For that, determine how to, USING EXISTING APIs/structures:

1. Enumerate ALL dictionary entries (full scan over the loaded dictionary).
   Is there an API to walk the trie / all entries? Where is the raw entry storage?
2. For each entry obtain: entry ID; surface (表層); reading (読み — is 読み stored
   separately from surface? which field; how stored for jumandic); baseform
   (代表表記); POS/subpos/conjugation type+form; whether it is an unknown/defect entry.
3. Multiple entries sharing the same surface: how are they enumerated
   (commonPrefixSearch / trie lookup API on the dictionary)?
4. CRITICAL: if the dictionary internally aggregates several morphemes into one trie
   node/entry (e.g. same surface+features grouped), how do we recover the DISTINCT
   readings? Identify the actual storage: is reading part of the entry key, a separate
   column, or inside a feature string? Cite exact struct fields.
5. Where do special/unusual items live (tokens for BOS/EOS, unk handling definitions,
   黙単語/special IDs)? We must know what to EXCLUDE from our reading index.
6. How does jumanpp get readings for RNN vocab keys — is there an existing
   surface→reading mapping we can reuse?

## Report format (≤ 7000 chars total)

Write report to: /workspace/jumanpp-ime/docs/phase0/REPORT-B.md
- Answer each question by number; cite `path:line` for every claim.
- Give exact class/struct/function signatures for the enumeration + field access.
- If an operation is NOT exposed by existing API, say so explicitly and name the
  closest internal structure we'd need to touch (but do not design the patch).
- Mark anything uncertain as UNKNOWN + what you checked.
