# SPEC-INVESTIGATE-badreading (read-only investigation)

## Context
- Repo /workspace/eternitype (engine "eternitype"), model third_party/jumanpp/model/jumandic.jppmdl (1,778,692 records).
- Reported failure: input きしゃのきしゃ produced candidate ２−３木者の記者 — segmentation ２−３木(き)+者(しゃ)+の+記者(きしゃ). ２−３木 is a genuine jumandic record (id 1296876, entryPtrRaw 34905536, pos 名詞/普通名詞, stock prints comment 自動獲得:Wikipedia) whose reading き is not a plausible reading of the full surface.
- User directive (verbatim): "we can just detect wrong reading entries mechanically like 2-3木 reading き" — replaces the earlier "no mechanism" ruling with a data-grounded detection rule.

## Objective
Survey candidate mechanical detection rules over the live model; quantify each; recommend the best rule (or combination) and the disposition.

## Legit classes that must survive (or be cleanly separable)
- Verb stem readings 走:はし (resolved pos == 動詞, ext id 2, AND conjForm == 語幹, ext id 1; 20,268 records; separately penalized in Unit 16B — flagging them here is tolerable only if a pos/conjForm gate separates them).
- Single-kanji common nouns: 木:き, 日:ひ, 火:ひ, 本:ほん.
- Katakana/latin surfaces (ハシ, コンピューター) — no kanji, must never be flagged by kanji-based rules.
- Conjugated/suffix readings: いった, った, ない forms.
- 形容詞 stems (8,730 records; e.g. 静か-class — verify actual surface/reading form from data).
- Use JumandicIdResolver (jpp_jumandic lib, include "jumandic/shared/jumandic_id_resolver.h") for external pos/conjForm ids; never hardcode raw storage pointers. Known: 名詞 ext 6, 動詞 ext 2, 語幹 ext 1 (verify from resolver behavior, don't trust blindly).

## Candidate rules (quantify ALL; add your own if clearly better)
- R1: surface codepoints ≥ 2 AND reading codepoints ≤ 1.
- R2: surface contains kanji AND reading codepoints < (number of kanji + number of digit/symbol runs) in the surface — in a plausible FULL reading, every non-kana run contributes ≥1 kana. (２−３木 → 4 runs vs 1 kana → flag; 木:き → 1 run vs 1 kana → pass; 東京大学:とうきょうだいがく → 1 run vs 8 → pass.)
- R3: reading equals a reading of exactly one single-kanji record (single-kanji surfaces harvested from the dictionary itself) while the surface is multi-char and its remaining chars are all non-kana (digits/symbols).
- R4: comment field contains 自動獲得 AND surface/reading length ratio ≥ threshold (tune from data).
- R5 (optional): reading is a strict suffix/prefix of a sibling record's reading for a related surface.

## Deliverable
docs/phase5/INVESTIGATE-badreading.md (≤150 lines):
1. Rule table: flagged count, catches ２−３木? (Y/N), 5 sample flags, 5 sample FALSE POSITIVES (records a human would call legitimate), verdict.
2. Recommendation: rule(s) + exact predicate; estimated false-positive risk with reasoning.
3. Disposition analysis: exclude-from-ReadingIndex vs S_local penalty — (a) confirm the 7 §17.4 gate inputs' stock top-1 nodes would NOT be flagged (gate must stay green); (b) index-contents change ⇒ reading_index_cache identity must change (note where: docs/phase1/IMPLPLAN-4-reading-index-cache.md identity fields); (c) score_compat node-matching risk if a gated node's reading were filtered.
4. Open questions.

## Tooling
- Standalone probe compile (working recipe, mirror production flags):
  g++ -std=c++17 -O2 -ffast-math -Iinclude -Ithird_party/jumanpp/src -Ithird_party/utf8proc -Ibuild/eternitype/jpp/src/core/cfg -o /tmp/opencode/p p.cpp src/dictionary/morphemes.cpp src/util/normalize.cpp [src/dictionary/reading_index.cpp] -Wl,--start-group build/eternitype/jpp/src/core/libjpp_core.a build/eternitype/jpp/src/jumandic/libjpp_jumandic.a build/eternitype/jpp/src/rnn/libjpp_rnn.a build/eternitype/jpp/src/util/libjpp_util.a build/eternitype/jpp/libs/pathie-cpp/libpathie.a build/eternitype/libutf8proc_static.a -Wl,--end-group -lpthread
- Our MorphemeDictionary (src/dictionary/morphemes.cpp) enumerates all records: surface/reading views (StringPiece, zero-copy) + resolved pos ids. The comment field is NOT exposed by Morpheme — access it raw via coreHolder()->dic().fields() by NAME (verify the actual field name in src/jumandic/jumandic_spec.cc first; stock prints 自動獲得:Wikipedia so the string exists in the model).
- Persist probes as docs/phase5/probes/probe_badreading*.cpp + run logs (same dir as probe_stem*).
- Model load + full enumeration takes tens of seconds; 2 CPU cores — budget accordingly. Redirect build/run output to log files, never observe through `| tail` or `| head` (masks exit codes).

## Constraints
- READ-ONLY except: docs/phase5/INVESTIGATE-badreading.md + docs/phase5/probes/probe_badreading*. Do not edit source, tests, CMake, ledgers, or existing docs. Do not touch git.
- STOP and report (do not guess) if: the comment field does not exist / has another name that changes R4's shape; or NO rule catches ２−３木 without mass-flagging a legitimate class — report the best numbers achieved and stop.
