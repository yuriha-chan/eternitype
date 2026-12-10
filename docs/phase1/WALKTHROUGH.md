# Phase 1 Walkthrough — Reading Index (design §6 + §7)

Status: **Phase 1 COMPLETE — all four units closed (design §6 + §7).**

Test totals at Phase 1 close: **50 cases / 366 assertions, ctest 4/4 binaries,
100%** (normalize 14/63, morphemes 12/67, reading index 12/119, cache 12/117
— each observed firsthand in its unit's regression; full-suite ctest ≈45s).

---

## Unit 1 — Normalizer (design §7)

**Requirement.** One normalizer shared by input strings and dictionary readings:
NFC → half→full width → katakana→hiragana; codepoint (not byte) positions; じ/ぢ・ず/づ
must not merge; positions are codepoints. `kNormalizationVersion = 1` feeds the §6.2 cache
identity.

**RED.** 14 Catch2 cases (12 matrix + 2 edge) in `tests/normalize_test.cpp`, written by
delegate against a stub. Observed honest RED: 12 failed / 2 trivial passes.
Audit found one weak case ("mixed real-world" name, duplicated ハシ→はし) — replaced with
a genuine mixed half/full-width fold: ｶﾞﾝダム → がんだむ.

**Ground-truth corrections found during the cycle (both verified against vendored
utf8proc v2.9.0 + Python unicodedata):**
1. う + U+3099 DOES canonically compose to ゔ (U+3094 = <U+3046, U+3099>). The plan's
   "passthrough" claim was wrong; the test asserts composition.
2. Katakana→hiragana is **−0x60** (ア U+30A2 → あ U+3042), range U+30A1..U+30F6, ー excluded.
   The plan's "+0x60" was a sign error.
3. NFKC maps ﾞ/ﾟ to the NON-combining U+309B/U+309C, which would break NFC composition.
   The half-width map therefore overrides FF9E→U+3099 and FF9F→U+309A (combining), so
   カ+ﾞ NFC-composes to ガ. This is why the pipeline uses an explicit 63-entry JIS map
   instead of NFKC.

**GREEN.** `src/util/normalize.cpp` only: decode (total function: invalid byte →
byte-valued codepoint passthrough) → half-width map → in-place NFC
(`utf8proc_normalize_utf32`, STABLE|COMPOSE) → kana fold. Audit passed entry-by-entry
against the Unicode FF61–FF9F block; `static_assert` pins the table size at 63.

**REFACTOR: no edit.** Rationale: stage helpers are single-use, table-driven; extracting a
"pipeline" abstraction would be speculative. Regression observed firsthand: 14/14 cases,
63 assertions.

## Unit 2 — Morpheme struct + dictionary enumeration (design §6.1)

**Requirement.** `Morpheme {id, surface, reading, baseform, pos, subpos, conjType, conjForm,
rnn_id, is_unknown}` populated by enumerating the shipped jumandic model. Design note:
avoid string duplication — reference jpp dictionary storage as much as possible → strings
are stored as 32-bit shared-storage offsets, resolved to `StringPiece` views on access.

**RED.** 12 cases in `tests/morphemes_test.cpp`. The delegate correctly invoked the §7
STOP: probed ground truth disagreed with the plan's expectations. Verification via the
delegate's probe (`/tmp/opencode/probe.cpp`, 1,778,692 records) established:

- 行く has exactly ONE dictionary reading (いく); ゆく is a separate surface. The earlier
  claim "行く has readings いく+ゆく" came from conflating stock ANALYSIS output with
  DICTIONARY records.
- Real multi-record surfaces: 今日 (3 records: きょう ×2 subpos variants, こんにち),
  行った (2 records: いった/行く, おこなった/行う).
- Reading はし: 7 records — nouns 橋/端/箸/ハシ/はし (pos 6) AND verbs はし/走
  (stem readings, pos 2). "All nouns" was overreach.
- pos/subpos/conjType/conjForm raw `features[]` values are STRING-STORAGE POINTERS, not
  ids → converted to external Juman ids inside `load()` via `JumandicIdResolver`
  (from jpp_jumandic; field order pos,subpos,conjType,conjForm matters). Raw pointers
  never leave `load()`.

Observed honest RED after plan amendment: 11 failed / 1 trivial pass (stub load → Ok).

**GREEN.** `src/dictionary/morphemes.cpp` only, following REPORT-B's traversal
workaround (surface string-storage traversal + trie Ok-filter, since jpp has no
enumeration API). 12/12, 67 assertions, `size() == 1,778,692` exact. Audit passed:
resolver initialized once, fields by name (not hardcoded index), Status propagation,
null → InvalidParameter, broken model → non-Ok.

**REFACTOR: no edit.** Rationale: single-responsibility straight-line enumeration,
intentionally parallel to the verified probe. Regression firsthand: ctest 2/2, 12.8s.

## Unit 3 — ReadingIndex trie (design §6.2/§6.3)

**Requirement.** Trie keyed by NORMALIZED reading → morpheme-id lists;
`commonPrefixSearch(u32 input, offset codepoints)`; reading-quality metrics (§6.3);
serializable (§6.2 — deferred to Unit 4).

**Design decisions.** Own char32 trie (not jpp DoubleArray): the design mandates an index
independent of the surface trie, and Unit 4 serializes our own format anyway. Caller-
normalized contract: the index normalizes dictionary readings at build; searches receive
already-normalized input (the §7 one-normalizer rule). Empty readings are never inserted
(counted in metrics). `ReadingMatch {reading, morphemes}` serves §8 constraint transitions
and §17.4 auto-verification.

**RED.** 12 cases in `tests/reading_index_test.cpp` with a shared lazy fixture
(env+dic+index built once — a deliberate deviation from Unit 2's fresh-per-case, since
build costs ~4s). Observed honest RED: 8 failed / 4 trivial, matching the plan's §7
prediction exactly. Audit passed. Ground-truth probes (lead, `probe3.cpp`/`probe3b.cpp`):
1,151,411 distinct normalized readings; readings start with 7,816 distinct non-hiragana
codepoints (Latin, small kana, even Ω/♠) → symbol/ASCII strings are invalid as no-match
probes; the prefix-miss probe uses U+0660 (Arabic-Indic zero, never starts a reading).

**GREEN.** `src/dictionary/reading_index.cpp` only: single-pass build (normalize →
unordered_map child index → id-list chaining in enumeration order → BFS flatten to
sorted contiguous child blocks; leaf convention firstChild=childCount=0, root never
terminal) + `findChild` binary search. Accepted, plan-permitted deviations: hash child
index instead of linear scan (build 4min → 4.06s); duplicateReadingSurface metric via
64-bit FNV-1a grouping (collision ~1e-7, metric-only). 12/12, 119 assertions, ctest 3/3.

**REFACTOR (lead): deduplicated the child-edge binary search.** It was verbatim-repeated
in `commonPrefixSearch` and `exactSearch` (~14 lines each) — extracted into private
`ReadingIndex::findChild(node, cp)` (`kNone = 0xFFFFFFFFu` sentinel). One place now
maintains the "children block is sorted by edge" invariant; Unit 4 serialization reuses
it. First REFACTOR attempt had a const-correctness compile error which was caught ONLY
because the regression was gated on build success (`cmake --build … && echo BUILD-OK && …`)
— a failed ninja build leaves the stale binary, which would have produced a FALSE green.
That gate is now standing practice for every test run.

## Unit 4 — Serialization + cache identity (design §6.2 last ¶) — IN PROGRESS

Requirement (design.md:223-225, verbatim intent): the index must be serializable; the
cache holds the source model identifier, dictionary hash, and normalization-spec version;
on mismatch, rebuild. Because the shipped model has NO checksums (REPORT-A), identity is
synthesized from file size + mtime + JPP_VERSION_STRING + all model parts
(kind/comment/blob sizes), dictionary hash = the Dictionary part comment, normalization
version = `kNormalizationVersion`.

- IMPLPLAN-4 binding: `docs/phase1/IMPLPLAN-4-reading-index-cache.md`
  (§4 byte formats — field-wise LE, never struct memcpy: TrieNode has 3 padding bytes;
  §5 ground truth; §6 12-case matrix C1–C12).
- Skeleton verified (cfg 0, build 0, "No tests ran", ctest 4/4 — units 1–3 unregressed):
  `ReadingIndex::serializeTo/deserializeFrom` stubs, `reading_index_cache.{h,cpp}`
  identity struct + four functions (identity comparators real, functions honest-stubs).
- Layering (§23 spirit): `ReadingIndex` owns only a raw-array codec; cache framing,
  identity comparison, and mismatch→rebuild policy live in the separate
  `reading_index_cache` component.
- loadOrBuild semantics = the design sentence itself: any load failure (missing/corrupt/
  identity-mismatch) → rebuild from the dictionary; a failed optional save never fails
  the call. Behavioral proof without IO peeking: valid cache + EMPTY dictionary →
  nonempty index proves the cache path; empty dictionary + missing cache → empty index
  proves the build path.
- RED complete (observed firsthand: 12 cases | 2 passed | 10 failed, 50 assertions,
  exit 16 — exactly the §7 prediction; every failure is stub semantics, e.g. C1's
  zeroed identity `0 == 1`, `"" == "2.0.0-rc4"`). Lead audit PASSED: behavioral only
  (public API; the cache file is a black box — no byte-format assertions in tests),
  order-independent, exact-value pins where ground truth is established and
  fixture-relative metrics elsewhere. Accepted judgment calls: model-only env for the
  five stub/error cases (avoids the ~10s fixture); C6 saves an empty payload with a
  locally computed identity (identity comparison precedes payload parse, §4.2);
  C12 CHECK severity + a truncation guard that keeps (e) RED-honest (empty file when
  the stub save writes nothing) without weakening GREEN. ctest 3/4 during RED is the
  correct state — the cache binary fails by design; the delegation prompt's
  "ctest 4/4" was a lead error (impossible under honest RED), and the delegate
  correctly refused a WILL_FAIL registration hack.
- GREEN complete (observed firsthand: 12/12 cases, 117 assertions, exit 0;
  ctest 4/4 — units 1–3 unregressed). Lead audit PASSED: §4.1/§4.2 field orders
  exact; atomic parse-then-move with count bounds checked BEFORE allocation
  (hostile counts rejected pre-reserve); identity compared strictly before
  payload parse (C6's basis); loadOrBuild never saves on a hit and discards
  save failures after a build (C12(f)'s basis). Accepted per-plan/permitted
  choices: nodeCount==0⇒pool==0 enforced (§4.1), stat failure → InvalidState
  (§2.11 menu), trailing bytes tolerated, buffer-then-write save with
  short-write detection.
- REFACTOR (lead): the GREEN delegate's two TU-local LE helper sets
  (putU8/U32/U64 + BlobReader in each anonymous namespace — ~85 lines
  duplicated and already feature-drifting: one copy had u8, the other
  readBytes/i64, an edit-scope consequence the delegate correctly flagged)
  were extracted into a shared internal header `src/dictionary/le_bytes.h`
  (`jumanpp::ime::detail`; sibling of both TUs so no CMake change; nothing
  under include/ — no public API change). The framing parser's two manual
  `reader.pos` string-reads now go through `readBytes` (one bounds-check
  site), with an n==0 guard so an empty comment (the RNN part's) can never
  hit `memcpy(nullptr, …, 0)`. Regression gated on BUILD-OK, observed
  firsthand: 12/12 (117 assertions), ctest 4/4, 44.6s.

**Phase 1 close (TDD skill Phase 3):** full suite firsthand — ctest 4/4,
50 cases / 366 assertions, ≈45s; walkthrough finalized (this file).

## Cross-unit lessons (standing practice)

- Gate every test run on build success; Catch2 v2 exit code = failed-assertion count.
- Delegate coding to Senior-Programmer only (Junior's configured model is unavailable in
  this environment — infra, not task failure).
- RED writer ≠ GREEN implementer (fresh sessions).
- Delegates may STOP on suspected wrong ground truth (TDD §7); Unit 2 proved the value of
  this — the probe became the GREEN reference.
- KANA probes against stock output show kana SURFACES; dictionary ground truth requires
  KANJI surface probes (analysis output ≠ dictionary records).
