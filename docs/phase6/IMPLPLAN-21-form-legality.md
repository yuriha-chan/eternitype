# IMPLPLAN-21 — Conjugation-legality table in the decoder's local score

Status: **FINAL** (lead-ruled 2026-12-11). This document is the binding plan
for a later TDD cycle. It does not change `src/`, `tests/`, or `CMakeLists.txt`.
The only file written by this task is this document.

Inputs read for this plan:

- `docs/phase5/illegit-forms.json` — closed conjugation table (100 lexemes,
  2488 dictionary records, 29 host rows).
- `docs/phase5/illegit-forms.md` — table narrative and counts.
- `include/eternitype/decoder.h`, `src/decoder/beam_decoder.cpp`.
- `include/eternitype/adapters.h`, `src/decoder/adapters.cpp`.
- `include/eternitype/morphemes.h`, `include/eternitype/constraint.h`,
  `include/eternitype/rnn_scorer.h`, `include/eternitype/engine.h`,
  `src/engine/engine.cc`, `CMakeLists.txt`.
- `third_party/jumanpp/src/jumandic/shared/jumandic_ids.cc` for the committed
  jumandic POS/conjType/conjForm id table used by host-class expansion.
- `docs/phase5/INVESTIGATE-pair.md` for the live `切れ` / `いる` evidence.

---

## 1. Objective, scope, and pinned decisions

### 1.1 Objective

Charge the closed-set conjugation table into the decoder's existing `S_local`
term at transition level, so that a candidate sequence containing a table
`discouraged` / `suppressed` / `illegit` cell, or an illicit host attachment,
loses local score, while every record outside the 100 table lexemes scores
exactly as today.

The table is a `verdict` plus per-row `licenses` (the JSON spelling is
`licenses`; C++ below uses the British spelling `licence`). A licence is a
following surface that overrides the row verdict for that bigram. Host rows
(`rule == "host_restriction"`, `id == -1`) encode which previous cell a bound
lexeme may attach to.

### 1.2 Pinned lead decisions (binding; this plan does not redesign them)

1. New pure-lookup component `FormLegality`
   (`include/eternitype/form_legality.h`,
   `src/dictionary/form_legality.cpp`), no jpp dependency. Given a record id,
   return its verdict class and licences. Given a host-row record and the
   previous morpheme's `(pos, conjType, conjForm)`, return whether the host
   matches. Generated data only; unknown ids return `legit`.
2. Data generation: `scripts/gen_form_table.py` reads
   `docs/phase5/illegit-forms.json` and emits a committed generated source
   (`src/dictionary/form_table_data.cpp`) with sorted arrays. The script is
   deterministic, re-runnable, and its output is never hand-edited. Host-class
   strings are expanded at generation time into concrete
   `(pos id/name, conjType-name prefix, conjForm id)` tuples, using the live
   model's conjType/conjForm id names captured in the JSON. The expansion rules
   for every occurring host-class string must be documented.
3. Penalty magnitudes are named constants:
   `kDiscouragedPenalty = 2.0f`, `kSuppressedPenalty = 4.0f`,
   `kIllegitPenalty = 10.0f`.
4. Application point is the decoder's local term, transition level. At each
   transition (previous morpheme of the hypothesis → candidate morpheme):
   - add `classPenalty(candidate)` only if the candidate's row is **not** a
     licence-bearing row;
   - add the host penalty for the candidate if it is a host row and the
     previous morpheme's cell does not match its host classes;
   - resolve the previous morpheme's deferred class penalty: charge
     `classPenalty(prev)` unless `(prev, candidate)` matches one of `prev`'s
     licences, in which case charge the licence's verdict penalty instead.
   At completion, charge the final morpheme's class penalty; its licences are
   unchecked at the end (conservative choice).
   Empty candidate: no penalty. `Candidate.local_score` accumulates these raw
   (γ-independent) exactly like the existing unknown/stem penalties.
5. Scope: only the 100 table lexemes are affected; records outside the table
   score exactly as today.

### 1.3 Gaps in the pinned decisions as specified against existing code

These are the places where the pinned text was under-specified by the existing
code/data. They were flagged rather than silently guessed. The “Lead ruling”
column now records the final rulings from §9; the plan is FINAL.

| ID | Pinned text / question | Existing-code or data fact | Resolution / ruling | Status |
|---|---|---|---|---|
| G1 | “add the host penalty for the candidate if it is a host row” | Every host row has `id: -1`; there are 29 such rows, so `-1` is not a unique record id. No field links a dictionary record to its lexeme's host row. In JSON, e.g. `いる`'s host row is at `docs/phase5/illegit-forms.json:230`; the bad live candidate uses `い` id 58, a 語幹 record (`docs/phase5/INVESTIGATE-pair.md:19-20`). | **Ruled:** emit a generated 632-entry record-id → host-row-index map, produced by `gen_form_table.py`; do not traverse the lexeme at runtime and do not hand-copy. G2's host-row array stays. Semantics remain all-records attachment. The engine's current rank-10 “gold” surface is still the split `き + れ + い + な` chain and remains host-penalised; the live test still targets the unsplit single-`きれいな` segmentation. | Ruled (CR-1). |
| G2 | “given a host-row record” | Host rows are rows with `id == -1`; a record is the candidate morpheme id. The table has no unique id for a host row. | Generate a host-row array indexed `0..28`; `FormRecordView.hostRow` is `kNoHostRow` or that index. `hostMatches(hostRowIndex, cell, surface)`. | Ruled: host-row array stays (CR-1). |
| G3 | host match takes “the previous morpheme's `(pos, conjType, conjForm)`”; expansion uses “conjType-name prefix” | `FormLegality` has no jpp dependency and the decoder only has numeric `Morpheme::pos/conjType/conjForm` (`include/eternitype/morphemes.h:59-62`). A name prefix cannot be evaluated from numbers alone. | Expand every host-class name prefix to concrete conjType ids at generation time. `FormLegality` matches numeric `MorphemeCell` with a `kAnyConjType` wildcard for “any”. | Adopted as written (no correction issued). |
| G4 | expansion uses “the live model's conjType/conjForm id names captured in the JSON” | JSON has POS **names** only, lexeme `conjType` as `"id/name"` for the 100 lexemes, and record `conjForm_id/name`. It does not contain POS ids, nor the full 32-conjType table; host classes such as `子音動詞` need all types, including types absent from the top-100. | Script embeds a transcribed table from `third_party/jumanpp/src/jumandic/shared/jumandic_ids.cc` (`posInfo` at line 10, `conjInfo` at line 68) and asserts every JSON `conjType`/`conjForm` pair agrees with it. Alternatively parse that file. | Adopted as written (no correction issued). |
| G5 | previous morpheme's cell at a decoder transition | `BeamDecoder` receives only `DecoderScorer` and `SurfaceLookup` (`include/eternitype/decoder.h:106`; constructor at `src/decoder/beam_decoder.cpp:298-300`). `Morpheme`'s cell fields are only exposed by `MorphemeDictionary` (`include/eternitype/morphemes.h:59-62, 85`); `DictionarySurfaces` exposes only surface (`include/eternitype/adapters.h:117-128`). | Add `MorphemeCellLookup` in `decoder.h`; add `DictionaryCells` in `adapters.h/.cpp` over `MorphemeDictionary`. `BeamDecoder` takes an optional cell lookup. | Adopted as written (no correction issued). |
| G6 | decoder access to `FormLegality` | `BeamDecoder` has no `FormLegality` dependency (`include/eternitype/decoder.h:103-117`). | `BeamDecoder` constructor gains optional `const FormLegality*` and `const MorphemeCellLookup*`; both null means no form penalties and byte-identical old behavior. Both non-null is required for host checks. | Adopted as written (no correction issued). |
| G7 | “matches one of `prev`'s licences” | JSON licences are `bigram` **surface strings** (`さ`, `そう`, `すぎる`, `て`, …), not record ids. E.g. `docs/phase5/illegit-forms.json:77`. | Match by `SurfaceLookup::surface(candidate)` byte-equality against `LicenceView::surface`. This also allows a synthetic candidate whose fragment surface equals the licence. | Adopted as written (no correction issued). |
| G8 | child bullet “add `classPenalty(candidate)` only if … not licence-bearing” plus “resolve the previous morpheme's deferred class penalty” | A literal reading double-charges every non-licence-bearing prev (once at entry, once as prev at the next transition). There is no explicit “only if deferred” qualifier in the pinned text. | No-double-charge reading: non-licence-bearing rows are charged once at entry and contribute zero as prev; licence-bearing rows are charged once when their successor is resolved (or at completion). “Licence-bearing” means `licenceCount > 0`. | Ruled: confirmed as proposed (CR-2). |
| G9 | “At completion, charge the final morpheme's class penalty” | Final survivors are selected from `beams[inputLength]` at `src/decoder/beam_decoder.cpp:231-232` **before** completion builds `Candidate` at 233-249. A completion-only charge cannot affect which hypotheses survive the final beam. | Follow pinned: charge the final morpheme at completion, update `Candidate.local_score` and `Candidate.score`, and document that the final charge does not influence final-beam survivor selection. If Lead wants selection to see it, charge when `tr.next_state == inputLength` during expansion instead (terminal-transition charge). | Ruled: completion-only confirmed (CR-3). |
| G10 | host check on the first morpheme | A hypothesis's first morpheme has no previous cell; `Hypothesis.last` starts as `kNone` (`src/decoder/beam_decoder.cpp:57-69`, initial hypothesis at 156-162). | Do not host-check the first morpheme of a chain (BOS has no cell). Empty candidate: no penalty at all. Alternative: treat BOS as a mismatch and penalise sentence-initial host lexemes. | Ruled: no first-morpheme check (CR-4). |
| G11 | host row verdict vs candidate class penalty | Host rows carry `verdict: illegit` (`docs/phase5/illegit-forms.json:230`). If a host row were also the candidate's class row, a correctly hosted occurrence would pay `-10` plus the host penalty. | Host rows are separate from record rows. A candidate's class penalty uses its real record verdict; the host row verdict only supplies the host-mismatch magnitude. In the data, e.g. `い` id 58 is `legit` (`docs/phase5/illegit-forms.json:212`) while `いる`'s host row is `illegit` (`:230`). | Ruled: host rows never charge class penalty (CR-5). |
| G12 | previous morpheme is synthetic/unknown | Synthetic ids have no dictionary record; `MorphemeCellLookup` has no cell (`include/eternitype/adapters.h:117-128`; `src/decoder/adapters.cpp:191-199`). | Return `MorphemeCell{0,0,0}` for synthetic ids; any real host class then mismatches, charging the host penalty. Alternative: skip host checks when prev is synthetic. | Ruled: conservative mismatch (CR-6). |
| G13 | licence-bearing prev followed by synthetic/unknown candidate | The candidate has no row, but its surface is available (`include/eternitype/adapters.h:117-128`; `src/decoder/adapters.cpp:191-199`). | Licence lookup uses the candidate surface; a synthetic fragment can satisfy a licence (e.g. `て`) and receive the licence verdict, while its own candidate class penalty is zero. | Ruled: surface licences confirmed (CR-7). |
| G14 | penalty sign | Pinned magnitudes are positive; existing `S_local` penalties are negative (`src/decoder/adapters.cpp:140-152`; `include/eternitype/rnn_scorer.h:66-74`). | Decoder subtracts magnitudes into `local_score`; constants stay positive. | Adopted as written (no correction issued). |
| G15 | host-class string aliases | The table uses both `テ形 of any verb` and `連用形テ形 of any verb`, and both `終止形` and `基本形`; `連体形` differs for ナ形容詞 (`ダ列基本連体形` id 3) vs verbs/イ形容詞 (`基本形` id 2). | Treat `テ形` and `連用形テ形` as the same modern テ形 cell (`タ系連用テ形`, id 14, pos 動詞); treat `終止形` as `基本形` id 2; expand `連体形` per conjType. Full table in §3.4. **Ruled addition:** `テ形 of any verb` also accepts a previous surface exactly `て` (split て-particle); `連用形テ形 of any verb` shares the cell but not the fallback. | Ruled: aliases stand; テ形 surface fallback added (CR-8). |
| G16 | host-class membership for `サ変` / `カ変` / `ナ形容詞` / `形容詞` | JSON does not state whether `ザ変動詞` belongs with `サ変`, whether `カ変動詞来` belongs with `カ変`, or whether `タル形容詞` belongs with `ナ形容詞`/`形容詞`. | **Ruled:** `サ変` = conjType 16 + 17; `カ変` = 14 + 15 (来る is 15 in this dictionary); `ナ形容詞` = 21–23; `イ形容詞` = 18–20; generic `形容詞` = 18–24. | Ruled (CR-9). |
| G17 | interaction with the existing verb-stem penalty | `ProductionScorer::localScoreFor` already charges `-stemPenalty` for every record matching the resolved 動詞 + 語幹 signature (`src/decoder/adapters.cpp:140-152`; `StemRule` at `include/eternitype/adapters.h:35-55`). Many top-100 verb 語幹 rows are `illegit` in the table (e.g. `作` id 1118538 at `docs/phase5/illegit-forms.json:3505`). A table stem candidate would receive both the existing `-stemPenalty` and the new `-kIllegitPenalty`. Pinned text does not say whether that stack is intended. | **Ruled:** keep both penalties for now; no dedup. This is deliberately provisional and is to be revisited after the harness sees the effect. | Ruled: provisional (CR-10). |

The two most important consequences of G1/G9 for the live test are recorded in
§6.3 and §9.

---

## 2. API contract

### 2.1 `include/eternitype/form_legality.h`

The GREEN implementation must contain these declarations and doc comments
verbatim (the license header follows the repo convention; it is omitted here for
brevity). No jpp header is included.

```cpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace eternitype {

// Verdict class of one conjugation-table record.
enum class FormVerdict : std::uint8_t {
  kLegit = 0,
  kDiscouraged = 1,
  kSuppressed = 2,
  kIllegit = 3,
};

// Positive S_local magnitudes. The decoder subtracts them; local_score is
// negative, exactly like the unknown/stem penalties.
inline constexpr float kDiscouragedPenalty = 2.0f;
inline constexpr float kSuppressedPenalty = 4.0f;
inline constexpr float kIllegitPenalty = 10.0f;

// Sentinels used by the generated table.
inline constexpr std::uint32_t kNoHostRow = 0xFFFFFFFFu;
inline constexpr std::uint32_t kAnyConjType = 0xFFFFFFFFu;

// The (pos, conjType, conjForm) triple of a morpheme, copied from Morpheme.
struct MorphemeCell {
  std::uint32_t pos = 0;
  std::uint32_t conjType = 0;
  std::uint32_t conjForm = 0;
};

// One licence: the following surface that overrides the row verdict.
struct LicenceView {
  std::string_view surface;
  FormVerdict verdict = FormVerdict::kLegit;
};

// One generated table row for a dictionary record. Unknown record ids are not
// stored; FormLegality::record() returns the default kLegit row for them.
struct FormRecordView {
  std::uint32_t id = 0;
  FormVerdict verdict = FormVerdict::kLegit;
  const LicenceView* licences = nullptr;
  std::uint32_t licenceCount = 0;
  std::uint32_t hostRow = kNoHostRow;
};

// One expanded host class. conjType == kAnyConjType is a wildcard.
// acceptsSplitTe is true only for the `テ形 of any verb` host class: when the
// previous surface is exactly `て`, that class also matches even if the
// previous cell is the split て particle.
struct HostClassView {
  std::uint32_t pos = 0;
  std::uint32_t conjType = kAnyConjType;
  std::uint32_t conjForm = 0;
  bool acceptsSplitTe = false;
};

// One lexeme-level host restriction row.
struct HostRowView {
  FormVerdict verdict = FormVerdict::kIllegit;
  const HostClassView* classes = nullptr;
  std::uint32_t classCount = 0;
};

// One generated record-id -> host-row-index attachment. Sorted by recordId.
struct HostAttachmentView {
  std::uint32_t recordId = 0;
  std::uint32_t hostRow = kNoHostRow;
};

// Read-only view of the committed generated table.
struct FormTableView {
  const FormRecordView* records = nullptr;
  std::size_t recordCount = 0;
  const HostRowView* hostRows = nullptr;
  std::size_t hostRowCount = 0;
  const HostAttachmentView* hostAttachments = nullptr;
  std::size_t hostAttachmentCount = 0;
};

// The table emitted by src/dictionary/form_table_data.cpp.
FormTableView generatedFormTable();

// Positive S_local magnitude for one verdict class.
float classPenalty(FormVerdict verdict);

// Pure lookup over a FormTableView. The default constructor binds the
// committed generated table; the explicit constructor is for tests. The table
// and every array it points to must outlive the object. Out-of-range lookups
// are defensive and never read past the arrays.
class FormLegality {
 public:
  FormLegality();
  explicit FormLegality(const FormTableView& table);

  // Row for recordId. Unknown ids return
  // {0, kLegit, nullptr, 0, kNoHostRow}. For a known record, hostRow is
  // overlaid from the generated record-id -> host-row attachment map; it is
  // not stored in the record row itself.
  FormRecordView record(std::uint32_t recordId) const;

  // Host-row view for hostRow. Out-of-range hostRow returns
  // {kIllegit, nullptr, 0}; callers should use hostMatches() for the
  // out-of-range question.
  HostRowView hostRow(std::uint32_t hostRow) const;

  // True when previous matches at least one class of hostRow. kAnyConjType
  // matches any conjType. Out-of-range hostRow returns false.
  // When previousSurface is exactly UTF-8 "て", a class with
  // acceptsSplitTe == true (only `テ形 of any verb`) also matches even if the
  // previous cell is the split て particle. The decoder may split the fused
  // て-form into a て particle, and the host check must not penalise the
  // split. An empty previousSurface disables this fallback.
  bool hostMatches(std::uint32_t hostRow, const MorphemeCell& previous,
                   std::string_view previousSurface = {}) const;

 private:
  FormTableView table_;
};

}  // namespace eternitype
```

### 2.2 Decoder seam (`include/eternitype/decoder.h`)

`decoder.h` includes `eternitype/form_legality.h`. Add this interface without
changing `DecoderScorer` or `SurfaceLookup`:

```cpp
// Supplies the (pos, conjType, conjForm) triple for a morpheme id.
// Synthetic ids have no dictionary cell; implementations return
// MorphemeCell{} (all zero).
class MorphemeCellLookup {
 public:
  virtual ~MorphemeCellLookup() = default;
  virtual MorphemeCell cell(MorphemeId id) const = 0;
};
```

Change only the `BeamDecoder` constructor and add two private pointers:

```cpp
class BeamDecoder {
 public:
  // The scorer and surfaces references must outlive the decoder and every
  // decode() call. `formLegality` and `cells` are optional and must be both
  // null or both non-null. When either is null, the decoder's local term is
  // byte-identical to the pre-form-legality behavior. When both are non-null,
  // they must also outlive the decoder and every decode() call.
  BeamDecoder(const DecoderScorer& scorer, const SurfaceLookup& surfaces,
              const FormLegality* formLegality = nullptr,
              const MorphemeCellLookup* cells = nullptr);

  // ... decode() unchanged ...

 private:
  const DecoderScorer* scorer_;
  const SurfaceLookup* surfaces_;
  const FormLegality* formLegality_;
  const MorphemeCellLookup* cells_;
};
```

The default arguments keep every existing two-argument construction
source-compatible, including the all-fake decoder tests and the unknown tests.

### 2.3 Production cell lookup (`include/eternitype/adapters.h`)

Add a thin adapter next to `DictionarySurfaces`:

```cpp
// Production MorphemeCellLookup: copies pos/conjType/conjForm from the
// dictionary record. Synthetic ids (>= dic.size()) return MorphemeCell{}.
class DictionaryCells final : public MorphemeCellLookup {
 public:
  explicit DictionaryCells(const MorphemeDictionary& dic);

  MorphemeCell cell(MorphemeId id) const override;

 private:
  const MorphemeDictionary* dic_;
};
```

### 2.4 Semantics that the API fixes

- `record(id)` is a pure binary search over `FormTableView::records`, which are
  sorted by `id`; `hostRow` is then overlaid by a second binary search over
  `FormTableView::hostAttachments`, also sorted by `recordId`. Unknown ids
  (including all synthetic ids) return a default `FormRecordView`: verdict
  `kLegit`, no licences, no host row.
- `hostRow(index)` is an array index, not a dictionary record id. The host-row
  array stays separate from the attachment map (632 entries).
- `hostMatches` is true iff at least one `HostClassView` in the row matches:
  `pos == previous.pos`,
  `conjType == kAnyConjType || conjType == previous.conjType`,
  `conjForm == previous.conjForm`.
  In addition, when `previousSurface == "て"` exactly, a class with
  `acceptsSplitTe == true` (set only for `テ形 of any verb`) matches regardless
  of `previous.pos/conjType` (the split て-particle representation of a テ形
  host). Empty `previousSurface` disables this fallback. `連用形テ形 of any
  verb` is the same cell but does not set the flag (CR-8 names the `テ形 of any
  verb` string only).
- `classPenalty` returns 0 / 2 / 4 / 10 for `kLegit` / `kDiscouraged` /
  `kSuppressed` / `kIllegit`.
- Penalties are stored and accumulated as **negative** values in
  `local_score`. The constants remain positive magnitudes.
- The returned `string_view` licence surfaces point into generated string
  literals (or into test literals); they are valid as long as the
  `FormTableView` is valid.

---

## 3. Data model and generated table

### 3.1 Input facts pinned by the JSON

From `docs/phase5/illegit-forms.json` and
`docs/phase5/illegit-forms.md:20-28`:

| fact | value |
|---|---:|
| lexemes | 100 |
| dictionary records (`id != -1`) | 2488 |
| raw `records` entries including host rows | 2517 |
| host rows (`id == -1`) | 29 |
| dictionary records inheriting a host row (G1 rule, CR-1) | 632 |
| legit records | 2217 |
| discouraged records | 18 |
| suppressed records | 182 |
| illegit records | 71 |
| licence-bearing records | 32 |
| licence entries | 144 |
| licence verdicts | 143 `legit`, 1 `suppressed` |
| distinct host-class strings | 19 |

All licence-bearing records are `illegit`; there are no `legit` rows with
licences. Every host row is `illegit`. The one non-`legit` licence verdict is
`て` on record 16296 (`なう`, `docs/phase5/illegit-forms.json:78`).

The generator must verify these facts and fail loudly on drift; it must not
silently accept a changed table.

### 3.2 Record rows

Emit **all 2488 dictionary records** (not only non-legit rows), sorted by
`id`. Reason: a host lexeme's records include legit records (e.g. `い` id 58),
and those records need `hostRow` even though their class penalty is zero.
Emitting all rows keeps the lookup a single binary search and makes
`record(id).hostRow` available for every table record.

Record-row fields:

- `id` — JSON `id` (positive).
- `verdict` — JSON `verdict` mapped to `FormVerdict`.
- `licences` / `licenceCount` — slice into the flat licence array; empty slice
  for no licences.

`FormRecordView.hostRow` is not stored in `kRecords`; `FormLegality::record()`
overlays it from the generated attachment map below.

Host-row rows (29):

- `verdict` — the host row's `verdict` (all `illegit` in the input).
- `classes` / `classCount` — slice into the flat expanded host-class array.

Host attachment map (632 entries):

- `recordId` — a dictionary record id of a lexeme with non-empty
  `host_classes`.
- `hostRow` — the index of that lexeme's host row.
- Sorted by `recordId`; binary-searched by `FormLegality::record()`.

### 3.3 Host-row attachment rule (G1, ruled)

The generator emits a **632-entry generated record-id → host-row-index map**.
It does not traverse the lexeme at runtime and does not hand-copy the entries.
Every non-host record id of a lexeme with non-empty `host_classes` gets one
entry. The host-row array itself stays separate (G2).

Rationale: the bad live chain contains `い` id 58, a 語幹 record of `いる`
(接尾辞), and `docs/phase5/INVESTIGATE-pair.md:19-20` identifies it as
`動詞性接尾辞 / 語幹`. All-records attachment is what makes that candidate
host-checked; a 基本形-only rule would miss it. The generated map is the
mechanism; the semantics are the ruled all-records rule. See
G1 for the resulting gold-segmentation consequence.

### 3.4 Host-class expansion rules (every occurring string)

The 19 distinct host-class strings and their concrete expansions are below.
`kAny` means `kAnyConjType`. POS ids are from
`third_party/jumanpp/src/jumandic/shared/jumandic_ids.cc:10-66`; conjType ids
are from the same file at line 68 onward.

| host-class string | expansion |
|---|---|
| `未然形 of 子音動詞` | pos 2 (動詞); conjType 2–13 (`子音動詞*`); conjForm 3 (未然形). |
| `サ変未然形` | pos 2; conjType 16 (`サ変動詞`) + 17 (`ザ変動詞`); conjForm 3. G16 ruled. |
| `連用形 of any verb` | pos 2; conjType `kAny`; conjForm 8 (基本連用形). |
| `未然形 of any verb` | pos 2; conjType `kAny`; conjForm 3. |
| `形容詞連用形` | pos 3 (形容詞); conjForm resolved per conjType: 18/19/20 → 7 (基本連用形), 21/22/23 → 7 (ダ列基本連用形), 24 → 3 (基本連用形). Generic 形容詞 = 18–24; イ形容詞 = 18–20; ナ形容詞 = 21–23. |
| `未然形 of 母音動詞` | pos 2; conjType 1 (`母音動詞`); conjForm 3. |
| `カ変未然形` | pos 2; conjType 14 (`カ変動詞`) + 15 (`カ変動詞来`); conjForm 3. G16 ruled (来る is 15 in this dictionary). |
| `テ形 of any verb` | pos 2; conjType `kAny`; conjForm 14 (`タ系連用テ形`); `acceptsSplitTe = true`. Also matches when the previous surface is exactly `て` (split て-particle) regardless of the previous cell; rationale in the note below. G15 alias family. |
| `連用形テ形 of any verb` | same cell as `テ形 of any verb` (pos 2, `kAny`, 14) but `acceptsSplitTe = false`; the CR-8 fallback names only `テ形 of any verb`. G15 alias for cell matching. |
| `終止形 of any verb` | pos 2; conjType `kAny`; conjForm 2 (`基本形`). G15 alias. |
| `形容詞基本形` | pos 3; conjType 18–24; conjForm 2. |
| `連体形 of any verb/adjective` | pos 2, `kAny`, 2; pos 3 with conjType 18–20 → 2; pos 3 with conjType 21–23 → 3 (`ダ列基本連体形`); pos 3 with conjType 24 → 2. |
| `noun` | pos 6 (名詞); conjType `kAny`; conjForm 0. This matches any noun subpos; it does not include 判定詞 (4) or 指示詞 (7). |
| `基本形 of any verb/adjective` | pos 2, `kAny`, 2; pos 3, conjType 18–24, 2. |
| `形容詞語幹` | pos 3; conjType 18–24; conjForm 1. |
| `ナ形容詞語幹` | pos 3; conjType 21–23 (`ナ形容詞`, `ナノ形容詞`, `ナ形容詞特殊`); conjForm 1. G16 ruled. |
| `タ形 of any verb` | pos 2; conjType `kAny`; conjForm 10 (`タ形`). |
| `副詞` | pos 8 (副詞); conjType `kAny`; conjForm 0. |
| `基本形 of any verb` | pos 2; conjType `kAny`; conjForm 2. |

Form-id notes:

- Verb form ids 1/2/3/8/10/14 are the jumandic verb cells 語幹 / 基本形 /
  未然形 / 基本連用形 / タ形 / タ系連用テ形 for conjTypes 1–17
  (`third_party/jumanpp/src/jumandic/shared/jumandic_ids.cc:68` onward).
- Adjective form ids differ by conjType: イ形容詞 18–20 use 7 for 基本連用形
  and 2 for 基本形; ナ形容詞 21–23 use 7 for ダ列基本連用形, 2 for 基本形,
  and 3 for ダ列基本連体形; タル形容詞 24 uses 3 for 基本連用形. Generic
  `形容詞` covers 18–24.
- `連用形 of any verb` deliberately means 基本連用形 id 8, not タ接連用形
  id 9. Hosts such as `たい` follow `泳ぎ` (基本連用形), not `泳い`
  (タ接連用形).
- テ形 surface fallback (G15 ruling in §9, CR-8): stock fuses a て-form into
  one record (`たべて + いる`), but the decoder may split it into
  `たべ + て + いる`. For the `テ形 of any verb` class (`acceptsSplitTe`), a
  previous surface exactly `て` is accepted even though the `て` particle's own
  cell is pos 9 / conjForm 0. Without this, the split form would receive a false
  `-10` host penalty. Only exact `て` is covered; `で` is not part of the
  ruling. `連用形テ形 of any verb` does not set the flag because CR-8 names the
  `テ形 of any verb` string; if the harness later shows the same split bug for
  `みる`/`しまう`/`くれる`, that is a follow-up.

The script must have a closed switch over these 19 strings and must abort on
any other string. It must also assert that the set of strings observed in the
JSON equals this set.

### 3.5 Generated source format

`src/dictionary/form_table_data.cpp` is committed and never hand-edited. Its
shape:

```cpp
// Generated by scripts/gen_form_table.py from docs/phase5/illegit-forms.json.
// Do not edit by hand.
#include "eternitype/form_legality.h"

namespace eternitype {
namespace {

constexpr LicenceView kLicences[] = {
    // {"surface", FormVerdict::k...}
    // ...
};

constexpr HostClassView kHostClasses[] = {
    // {pos, conjType, conjForm, acceptsSplitTe}
    // ...
};

constexpr HostRowView kHostRows[] = {
    // {verdict, classSlice, classCount}
    // ...
};

constexpr HostAttachmentView kHostAttachments[] = {
    // {recordId, hostRow} — exactly 632 entries, sorted by recordId
    // ...
};

constexpr FormRecordView kRecords[] = {
    // {id, verdict, licenceSlice, licenceCount}
    // ...
};

}  // namespace

FormTableView generatedFormTable() {
  return FormTableView{
      kRecords, sizeof(kRecords) / sizeof(kRecords[0]),
      kHostRows, sizeof(kHostRows) / sizeof(kHostRows[0]),
      kHostAttachments,
      sizeof(kHostAttachments) / sizeof(kHostAttachments[0])};
}

}  // namespace eternitype
```

Ordering rules (deterministic):

- `kRecords`: ascending numeric `id`; no `hostRow` field is stored.
- `kLicences`: grouped by record in ascending `id`; within one record, sorted
  by `surface` bytes. `kRecords[i].licences` points at the slice start.
- `kHostRows`: host-row index assigned in ascending `(baseform, pos, subpos)`
  order (UTF-8 byte order); the JSON rank order is not used.
- `kHostClasses`: grouped by host row in index order; within one row, sorted by
  `(pos, conjType, conjForm, acceptsSplitTe)`.
- `kHostAttachments`: exactly 632 entries, sorted by `recordId`; each entry is
  one `(recordId, hostRow)` pair from §3.3.
- Integer suffixes (`u`) and enum spellings are fixed; no timestamps, no
  machine-dependent values, LF newlines, UTF-8.

### 3.6 Generator script algorithm

`scripts/gen_form_table.py`:

1. Parse arguments: `--input` (default
   `docs/phase5/illegit-forms.json`), `--output` (default
   `src/dictionary/form_table_data.cpp`), `--check`.
2. Load JSON as UTF-8. Verify `schema == "eternitype.illegit.v1"`.
3. Verify `len(lexemes) == 100`, non-host records `== 2488`, host rows
   `== 29`, host-attached records `== 632` under the G1 rule (CR-1), verdict counts
   `2217/18/182/71`, licence-bearing rows `== 32`, licences `== 144`, and
   `counts` matches those values.
4. Verify every record id is unique among non-host records and every host row
   is `id == -1`. Verify every host lexeme has non-empty `host_classes`.
   Verify lexeme triples `(baseform, pos, subpos)` are unique. Verify no record
   has two licences with the same `bigram` surface; abort on a duplicate rather
   than pick one arbitrarily.
5. Build the lexeme host map: for each lexeme with `host_classes`, assign a host
   row index in sorted lexeme order.
6. Build host rows and expand every host-class string using the closed table in
   §3.4. Set `acceptsSplitTe = true` only for the `テ形 of any verb` string;
   all other strings set it false. Abort on an unknown string. Assert the
   observed string set is exactly the 19 strings in §3.4.
7. Build the 632-entry attachment map: for every non-host record of a lexeme
   with non-empty `host_classes`, emit `(recordId, hostRow)`. This is generated
   data only; do not emit code that walks the lexeme at runtime.
8. Build record rows for every non-host record: map verdict, collect licences.
   Do not store `hostRow` in the record row.
9. Sort all arrays as in §3.5, including `kHostAttachments` by `recordId`.
10. Render the C++ source with a fixed formatter (no floating point, no
    hashes, no environment-dependent output).
11. If `--check`: compare the rendered bytes with `--output`; print a unified
    diff and exit 1 on mismatch. Otherwise write the file atomically and
    print the record/host/licence/attachment counts.
12. Re-running the script on the same JSON must produce byte-identical output.

The script may embed the jumandic id table from
`third_party/jumanpp/src/jumandic/shared/jumandic_ids.cc` or parse that file;
either way, it must validate the JSON's captured `conjType`/`conjForm` names
against the table. It must not load the `.jppmdl` model at generation time.

---

## 4. File-by-file algorithm

### 4.1 `src/dictionary/form_legality.cpp`

- `classPenalty`: switch over `FormVerdict`; return the three constants and 0.
  Unknown enum values return `kIllegitPenalty` (defensive, should be
  unreachable).
- `FormLegality::FormLegality()`: `table_ = generatedFormTable();`.
- `FormLegality::FormLegality(const FormTableView& table)`: copy the view.
- `FormLegality::record(id)`:
  - binary search `table_.records[0..recordCount)` by `id`;
  - on miss, return `FormRecordView{}` (legit, no licences, no host);
  - on hit, binary search `table_.hostAttachments[0..hostAttachmentCount)` by
    `recordId`; if found, set the returned `hostRow` to the map's `hostRow`,
    otherwise `kNoHostRow`;
  - return the record row with the overlaid `hostRow`.
- `FormLegality::hostRow(index)`:
  - if `index >= table_.hostRowCount`, return `HostRowView{}` (illegit, empty);
  - else return `table_.hostRows[index]`.
- `FormLegality::hostMatches(index, cell, previousSurface)`:
  - `hostRow(index)`; if out of range or `classes == nullptr`, false;
  - if `previousSurface == "て"`, return true for the first class with
    `acceptsSplitTe == true` (split て-particle fallback); otherwise fall
    through to the cell match;
  - loop classes; return true on the first match defined in §2.4;
  - return false.

No jpp include. No allocation beyond the table view.

### 4.2 `src/dictionary/form_table_data.cpp`

Generated exactly as §3.5/§3.6. This file is the only source of the table; no
runtime JSON parsing and no model access.

### 4.3 `include/eternitype/decoder.h`

- Add `#include "eternitype/form_legality.h"`.
- Add `MorphemeCellLookup` as in §2.2.
- Add the two optional constructor parameters and the two private pointers.
- Keep `decode()` and all existing types unchanged.

### 4.4 `src/decoder/beam_decoder.cpp` — exact transition accounting

`runSearch` gains parameters for the optional form table and cell lookup (or
reads them through a small local struct passed from `BeamDecoder::decode`).
`BeamDecoder::decode` must pass `formLegality_` and `cells_` through to
`runSearch`; the free function's existing parameters are unchanged. All
arithmetic below is inside the existing per-transition loop at
`src/decoder/beam_decoder.cpp:197-226`.

At the top of `runSearch`, define once:

```
const bool formEnabled = (formLegality != nullptr && cells != nullptr);
```

Then for each `(hyp, tr)`:

```
const bool hasPrev = (hyp.last != kNone);
float transitionLocal = 0.0f;
const std::string_view candSurface = surfaces.surface(tr.morpheme);

// 1. Candidate entry class penalty: only non-licence-bearing rows.
FormRecordView cand = formEnabled ? formLegality->record(tr.morpheme)
                                  : FormRecordView{};
if (formEnabled && cand.licenceCount == 0) {
  transitionLocal -= classPenalty(cand.verdict);
}

// 2. Candidate host penalty: only host rows, only with a previous cell.
if (formEnabled && cand.hostRow != kNoHostRow && hasPrev) {
  const MorphemeCell prevCell = cells->cell(hyp.last);
  const std::string_view prevSurface = surfaces.surface(hyp.last);
  if (!formLegality->hostMatches(cand.hostRow, prevCell, prevSurface)) {
    transitionLocal -=
        classPenalty(formLegality->hostRow(cand.hostRow).verdict);
  }
}

// 3. Resolve the previous morpheme's deferred class penalty. Only
//    licence-bearing prev rows were deferred at entry.
if (formEnabled && hasPrev) {
  FormRecordView prev = formLegality->record(hyp.last);
  if (prev.licenceCount > 0) {
    FormVerdict charged = prev.verdict;
    for (std::uint32_t i = 0; i < prev.licenceCount; ++i) {
      if (prev.licences[i].surface == candSurface) {
        charged = prev.licences[i].verdict;
        break;
      }
    }
    transitionLocal -= classPenalty(charged);
  }
}
```

Then the existing local arithmetic becomes:

```
const float local = res.local_score + transitionLocal;
const float total = (((hyp.total + alpha * res.score) + beta * linear) +
                     gamma * local) - tr.penalty;
...
next.local = hyp.local + local;
```

This preserves the existing op order: RNN, linear, γ·local, then the
constraint's `tr.penalty`. `tr.penalty` remains the existing §16 hook and is
always 0 for `ExactReadingConstraint` (`include/eternitype/constraint.h:39-46`).
The form penalties are **inside** `local`, so they are γ-scaled exactly like
the existing unknown/stem penalties, and `Candidate.local_score` stores the
raw negative sum.

When either optional pointer is null, `formEnabled` is false,
`transitionLocal == 0`, and the code is byte-identical to today's arithmetic.

#### Why there is no double charge

Define a row as **deferred** iff `licenceCount > 0`.

- A non-deferred (including `legit`) row is charged exactly once, at its entry
  transition (step 1). Step 3 charges only `prev.licenceCount > 0`, so the same
  row is never charged again as a previous morpheme.
- A deferred row is not charged at entry. It is charged exactly once when its
  successor is known: step 3 charges either its row verdict or the matching
  licence verdict. If it is the final morpheme, completion charges it once
  (§4.5).
- The host penalty is paid by the candidate at the transition into it, at most
  once per candidate occurrence. Host-row verdicts are not added as class
  penalties (G11), so a correctly hosted occurrence pays nothing and a
  mismatched one pays one host penalty.
- A parent hypothesis does not prepay its deferred last morpheme. Each child
  pays it when the child is created, which is correct because each child is a
  distinct candidate sequence. A sequence's `local_score` therefore contains
  each morpheme's class penalty exactly once.

Worked examples (γ = 1, no RNN/linear for exposition):

| chain | entry charges | transition resolutions | completion | `local_score` |
|---|---|---:|---:|---:|
| `A(suppressed)` | `A`: -4 | — | `A` non-deferred: 0 | -4 |
| `A(suppressed) → B(legit)` | `A`: -4; `B`: 0 | prev `A` non-deferred: 0 | `B`: 0 | -4 |
| `A(illegit, licence x→legit) → X(surface x, legit)` | `A`: 0 (deferred); `X`: 0 | prev `A` licence x matches: 0 | `X`: 0 | 0 |
| `A(illegit, licence x→legit) → Y(surface y, legit)` | `A`: 0; `Y`: 0 | prev `A` no licence: -10 | `Y`: 0 | -10 |
| `… → A(illegit, licence x→legit)` as final | `A`: 0 | — | final `A` deferred: -10 (licences unchecked) | -10 |
| `A(legit, hostRow, prev cell matches)` | `A`: 0 | host matches: 0 | `A`: 0 | 0 |
| `A(legit, hostRow, prev cell mismatches)` | `A`: 0 | host mismatch: -10 | `A`: 0 | -10 |

### 4.5 Completion

In the completion loop (`src/decoder/beam_decoder.cpp:230-249`), after
`candidate.morphemes` is reconstructed:

```
float finalLocal = 0.0f;
if (formEnabled && !candidate.morphemes.empty()) {
  FormRecordView last = formLegality->record(candidate.morphemes.back());
  if (last.licenceCount > 0) {
    finalLocal -= classPenalty(last.verdict);
  }
}
candidate.local_score = hyp.local + finalLocal;
candidate.score = hyp.total + gamma * finalLocal;
```

- A non-deferred final row was already charged at entry; `finalLocal` is 0.
- A deferred final row is charged here; its licences are intentionally not
  checked (conservative pinned choice).
- Empty candidate: `morphemes.empty()`, `finalLocal = 0`; no penalty (pinned).
- The final charge is applied after `selectSurvivors` at the last position
  (`src/decoder/beam_decoder.cpp:231-232`). It updates the candidate's fields
  and the final `completed` sort, but it cannot change which hypotheses reached
  `beams[inputLength]`. This is the G9 caveat; if Lead chooses the
  terminal-transition alternative, move the charge into expansion when
  `tr.next_state.value == inputLength` and do not charge twice at completion.

### 4.6 `src/decoder/adapters.cpp` / `adapters.h`

Add `DictionaryCells`:

```
DictionaryCells::DictionaryCells(const MorphemeDictionary& dic) : dic_(&dic) {}

MorphemeCell DictionaryCells::cell(MorphemeId id) const {
  if (id >= dic_->size()) return MorphemeCell{};
  const Morpheme& m = dic_->at(id);
  return MorphemeCell{m.pos, m.conjType, m.conjForm};
}
```

No change to `ProductionScorer`, `localScoreFor`, `step`, or `stepBatch`.
Form penalties remain decoder-level, not scorer-level. A record that matches
both the existing `StemRule` (動詞 + 語幹) and a table `illegit` 語幹 row will
carry both `-stemPenalty` and `-kIllegitPenalty` in the sequence's
`local_score`. G17 is ruled **stack, no dedup, deliberately provisional**;
revisit after the harness measures the effect. No code change in this plan.

### 4.7 `src/engine/engine.cc`

In `ConversionEngine::convert`, after constructing `scorer` and `surfaces` and
before constructing the decoder:

```
FormLegality formLegality;          // default binds generatedFormTable()
DictionaryCells cells{*dic_};
BeamDecoder decoder{scorer, surfaces, &formLegality, &cells};
```

`FormLegality` is a cheap view over static generated arrays; constructing it per
call avoids adding engine state. `engine.h` needs no new member. The objects
live until the end of `convert`, which outlives `decode`. When the linear
re-rank recomputes `candidate.score` (`src/engine/engine.cc:107-109`), it uses
the updated `candidate.local_score`, so form penalties survive the re-rank.

### 4.8 `CMakeLists.txt`

Add the two new sources to **every target that links
`src/decoder/beam_decoder.cpp`**, because the decoder now references
`FormLegality::record`, `classPenalty`, and the generated default table even
when its optional pointers are null:

- `eternitype_decoder_test` (line 222)
- `eternitype_adapters_test` (line 239)
- `eternitype_unknown_test` (line 272)
- `eternitype_engine_test` (line 303)
- `eternitype` CLI (line 339)
- `eternitype_cli_test` (line 366)

Add to each target's source list:

```
  src/dictionary/form_legality.cpp
  src/dictionary/form_table_data.cpp
```

Add a new pure test target (no jpp libraries, no model define):

```
add_executable(eternitype_form_legality_test
  tests/test_main.cpp
  tests/form_legality_test.cpp
  src/dictionary/form_legality.cpp
  src/dictionary/form_table_data.cpp
)

target_include_directories(eternitype_form_legality_test PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/jumanpp/libs
)

add_test(NAME eternitype_form_legality_test
         COMMAND eternitype_form_legality_test)
```

No build-time code generation: `form_table_data.cpp` is committed. Optionally
add a non-default `check_form_table` custom target that runs
`python3 scripts/gen_form_table.py --check`; this is useful for CI but not
required for GREEN. If added, keep it out of `all`.

### 4.9 `scripts/gen_form_table.py`

This is the only data-producing executable in the unit. It is not linked into
the build. Its algorithm and exact output format are §3.6 and §3.5:

- read `docs/phase5/illegit-forms.json` only (no `.jppmdl` access);
- validate the schema, counts, unique non-host ids, and 29 host rows;
- expand the 19 host-class strings with the closed table in §3.4, aborting on
  any other string;
- emit the 632-entry generated record-id → host-row-index map (G1), with the
  separate 29-row host array (G2);
- emit the sorted arrays (records, licences, host classes, host rows, host
  attachments) and `generatedFormTable()` into
  `src/dictionary/form_table_data.cpp`;
- support `--check` for byte-identical re-generation and return nonzero on a
  stale committed file.

The script must not read `build/`, the model binary, environment variables, or
the clock. It must use only the JSON plus the embedded/parsed jumandic id table
described in §3.6.

---

## 5. Provenance pins

Every claim about existing code used above, with `file:line`.

| claim | provenance |
|---|---|
| `ConversionOptions.local_weight` is γ | `include/eternitype/decoder.h:42` |
| `Candidate.local_score` is the raw local accumulator | `include/eternitype/decoder.h:59` |
| `Candidate.score` is the final ranked total | `include/eternitype/decoder.h:56` |
| `DecoderScorer`/`SurfaceLookup` are the decoder's only existing seams | `include/eternitype/decoder.h:73-97` |
| `BeamDecoder` currently takes only scorer + surfaces | `include/eternitype/decoder.h:103-117`; `src/decoder/beam_decoder.cpp:298-300` |
| `Hypothesis` has `last`, `total`, `local` | `src/decoder/beam_decoder.cpp:57-69` |
| Initial hypothesis has `last == kNone` by default | `src/decoder/beam_decoder.cpp:57-69, 156-162` |
| `runSearch` is the transition engine | `src/decoder/beam_decoder.cpp:141-145` |
| Transition loop and existing op order | `src/decoder/beam_decoder.cpp:197-226` |
| Existing total formula: α·RNN + β·linear + γ·local − `tr.penalty` | `src/decoder/beam_decoder.cpp:200-204` |
| Existing local accumulation | `src/decoder/beam_decoder.cpp:215` |
| Final survivors are selected before completion | `src/decoder/beam_decoder.cpp:230-249` |
| `Candidate.local_score` is copied from `hyp.local` | `src/decoder/beam_decoder.cpp:244-247` |
| Completion sort and n-best dedupe | `src/decoder/beam_decoder.cpp:251-277` |
| `Transition.penalty` is the §16 hook and is 0 for exact-reading | `include/eternitype/constraint.h:39-46` |
| `Morpheme` carries `pos`, `conjType`, `conjForm` | `include/eternitype/morphemes.h:59-62` |
| `MorphemeDictionary::at` exposes `Morpheme` | `include/eternitype/morphemes.h:84-85` |
| Existing unknown/stem `S_local` is negative | `src/decoder/adapters.cpp:140-152` |
| `step()` writes `local_score` | `src/decoder/adapters.cpp:154-161` |
| `stepBatch()` writes `local_score` | `src/decoder/adapters.cpp:170-183` |
| `kOneMoraUnknownFactor` | `include/eternitype/adapters.h:33` |
| `DictionarySurfaces` handles dictionary + synthetic surfaces | `include/eternitype/adapters.h:117-128`; `src/decoder/adapters.cpp:191-199` |
| `RnnStepResult.local_score` is negative S_local | `include/eternitype/rnn_scorer.h:66-74` |
| Engine constructs the decoder with two arguments today | `src/engine/engine.cc:75-79` |
| Engine re-rank uses `candidate.local_score` | `src/engine/engine.cc:107-109` |
| Engine sorts by `score` after re-rank | `src/engine/engine.cc:111-114` |
| Engine has no form-legality member today | `include/eternitype/engine.h:87-102` |
| JSON schema/model | `docs/phase5/illegit-forms.json:1-3` |
| 100 lexemes / 2488 records / verdict counts | `docs/phase5/illegit-forms.md:20-28` |
| Host rows use `id: -1` and `rule: host_restriction` | `docs/phase5/illegit-forms.json:30` (rank 1), `:64` (rank 2), `:230` (rank 8) |
| `いる` host is `テ形 of any verb` | `docs/phase5/illegit-forms.json:230-232` |
| `なう` licence `て` is `suppressed` | `docs/phase5/illegit-forms.json:78` |
| `な` (8995) has five licences | `docs/phase5/illegit-forms.json:77` |
| Live bad chain `切れ` id 63236 is 命令形; `い` id 58 is いる 語幹 | `docs/phase5/INVESTIGATE-pair.md:19-20` |
| Live split “gold” chain contains `き`/`れ`/`い`/`な` | `docs/phase5/INVESTIGATE-pair.md:23-26`; `docs/phase5/INVESTIGATE-formtable.md:687` (engine candidate 10); `docs/phase5/probes/probe_formtable_run.log:171` |
| jumandic POS ids | `third_party/jumanpp/src/jumandic/shared/jumandic_ids.cc:10-66` |
| jumandic conjType/conjForm ids | `third_party/jumanpp/src/jumandic/shared/jumandic_ids.cc:68-715` |
| Existing targets linking `beam_decoder.cpp` | `CMakeLists.txt:222, 239, 272, 303, 339, 366` |
| Existing exact local-score regression risks | `tests/engine_test.cpp:450` (`local_score == -stemPenalty`); `tests/engine_test.cpp:334` (synthetic unknown, unaffected); `tests/decoder_test.cpp:219, 257, 886` (null form paths, unaffected) |

---

## 6. Test matrix

### 6.1 Synthetic `FormLegality` table test (`tests/form_legality_test.cpp`, new)

Fixture: static arrays for a tiny `FormTableView`, plus the generated table for
spot checks. No model, no jpp.

Suggested synthetic rows:

| id | verdict | licences | hostRow |
|---:|---|---|---:|
| 101 | suppressed | — | `kNoHostRow` |
| 102 | illegit | `x` → legit | `kNoHostRow` |
| 103 | legit | — | 0 (host row 0: pos 2, conjType 1, form 3) |
| 104 | legit | — | `kNoHostRow` |
| 105 | illegit | `z` → suppressed | `kNoHostRow` |
| 106 | discouraged | — | `kNoHostRow` |
| 107 | legit | — | `kNoHostRow` (cell matches host row 0) |
| 108 | legit | — | `kNoHostRow` (y-surface counterpart) |
| 109 | legit | — | `kNoHostRow` (particle `て`, cell 9/0/0) |
| 110 | legit | — | 1 (host row 1: pos 2, `kAnyConjType`, form 14) |

Host row 0 in this fixture is `{pos=2, conjType=1, conjForm=3}`. Host row 1 is
`{pos=2, conjType=kAnyConjType, conjForm=14, acceptsSplitTe=true}` (the
`テ形 of any verb` class used by DC-14). Host row 2 is the same tuple with
`acceptsSplitTe=false` (the `連用形テ形` alias) for the negative FL-9 check.

| case | assertion | predicted RED shape |
|---|---|---|
| FL-1 unknown id | `record(999).verdict == kLegit`, `licenceCount == 0`, `hostRow == kNoHostRow`. | After skeleton: default row is legit, so FL-1 passes trivially; before skeleton: compile error `FormLegality` missing. Keep it as the unknown-contract case. |
| FL-2 verdict mapping | `record(101/106/105/102)` returns suppressed/discouraged/illegit/illegit; `classPenalty` returns 4/2/10/10. | Skeleton `classPenalty` returns 0: first `CHECK` fails on 4 vs 0. |
| FL-3 licence exposure | `record(102)` has one licence `x` with verdict legit; `record(105)` has `z` with suppressed; `record(101)` has none. | Skeleton `record()` returns default: `licenceCount == 0` fails. |
| FL-4 host exact match | `hostMatches(0, {2,1,3}) == true`; `hostMatches(0, {2,1,4}) == false`; `hostMatches(0, {3,1,3}) == false`. | Skeleton `hostMatches` returns false: the true assertion fails. |
| FL-5 host wildcard | A host row with `{pos=2, conjType=kAnyConjType, conjForm=3}` matches any conjType (1, 10, 16) with pos 2/form 3; rejects form 4/pos 3. | Skeleton wildcard is not implemented: the first true assertion fails. |
| FL-6 out-of-range host | `hostMatches(99, {2,1,3}) == false`; `hostRow(99)` is the defensive empty row. | Skeleton may return false already; if `hostRow` is unimplemented, compile/assert. |
| FL-7 generated table spot checks | `record(8995).verdict == kIllegit`, `record(8995).licenceCount == 5`; `record(16296)` has licence `て` suppressed; `record(58).hostRow != kNoHostRow`; every record of a host lexeme (e.g. 58) has the same host row. | Skeleton `generatedFormTable()` is empty: `record(8995).verdict` is legit, first CHECK fails. |
| FL-8 generated record/attachment counts | `generatedFormTable().recordCount == 2488`; `generatedFormTable().hostAttachmentCount == 632`; record ids and attachment `recordId`s strictly ascending. | Skeleton table empty: counts 0 vs 2488/632 fail. |
| FL-9 テ形 split-`て` fallback | With host row 1 `{pos=2, conjType=kAnyConjType, conjForm=14, acceptsSplitTe=true}`, `hostMatches(1, {9,0,0}, "て") == true` (split particle), `hostMatches(1, {2,1,14}, "") == true` (fused cell), `hostMatches(1, {2,1,14}, "たべ") == true`, and `hostMatches(1, {9,0,0}, "で") == false`. With host row 2 (`acceptsSplitTe=false`), `hostMatches(2, {9,0,0}, "て") == false` (alias not covered by CR-8). | Skeleton `hostMatches` returns false: the split-`て` assertion fails. |

FL-3 supplies the licence lookup that the decoder's refund depends on; the
refund arithmetic itself is exercised in §6.2 DC-2 (a synthetic lookup cannot
“refund” without a decoder transition).

### 6.2 Decoder fake-universe accounting (`tests/decoder_test.cpp`, additions)

Add a `FakeCells` implementing `MorphemeCellLookup`, a synthetic
`FormTableView` from §6.1, and a `FormLegality` with the synthetic table. Use
the existing `FakeScorer`, `FakeSurfaces`, and `FakeConstraint`. All cases use
`local_weight = 1.0` unless stated, and zero RNN/linear scores so the local
term is visible.

Fake cells:

| id | cell (pos, conjType, conjForm) |
|---:|---|
| 101 | (2, 1, 3) — matches host row 0 |
| 102 | (14, 1, 1) |
| 103 | (2, 1, 3) — not used as a previous cell |
| 104 | (2, 1, 4) — mismatches host row 0 |
| 105 | (2, 1, 3) |
| 106 | (2, 1, 3) |
| 107 | (2, 1, 3) — matches host row 0 |
| 108 | (2, 1, 4) |
| 109 | (9, 0, 0) — particle て surface |
| 110 | (2, 1, 14) — テ形 cell |

| case | chain / transition | expected `local_score` | predicted RED shape |
|---|---|---:|---|
| DC-1 entry charge, non-licence | length 1: `101` (suppressed) | -4.0 | Skeleton decoder ignores form table: 0.0 vs -4.0. |
| DC-2 deferred + licence refund | length 2: `102` (illegit, licence x→legit) → `104` (surface x, legit) | 0.0 | Skeleton charges `102` at entry (-10): -10 vs 0. This is the load-bearing deferral test. |
| DC-3 deferred, no licence match | length 2: `102` → `108` (surface y) | -10.0 | Entry-charging and deferred implementations both give -10; keep as a companion, not as the deferral proof. |
| DC-4 host match | length 2: `107` (cell (2,1,3)) → `103` (host row 0) | 0.0 | Skeleton ignores host: 0.0 passes; pair with DC-5 to make the distinction. |
| DC-5 host mismatch | length 2: `104` (cell (2,1,4)) → `103` (host row 0) | -10.0 | Skeleton ignores host: 0.0 vs -10.0. |
| DC-6 host row does not class-charge | same as DC-5; `103`'s record verdict is legit, host row verdict is illegit. Assert -10, not -20. | -10.0 | A wrong implementation that adds `classPenalty(hostRow)` as a class penalty gives -20. |
| DC-7 no double charge non-licence prev | length 2: `101` (suppressed) → `104` (legit) | -4.0 | A double-charging implementation gives -8; skeleton gives 0. |
| DC-8 completion charge | length 1: `102` (illegit, licence-bearing) | -10.0 | A deferred implementation that never resolves the final row gives 0; fails. (An entry-charging implementation also gives -10, so DC-2 is what rules entry-charging out.) |
| DC-9 completion charge, suppressed final | length 1: `105` (illegit, licence z→suppressed) | -10.0 (licences unchecked at end) | An implementation that applies the `suppressed` licence at completion would give -4; fails. |
| DC-10 empty candidate | length 0 | 0.0 | Skeleton passes; keep as regression. |
| DC-11 synthetic candidate | length 2: `102` (licence x→legit) → synthetic `999` (surface x, no row) | 0.0 | Skeleton gives 0; a row-only licence lookup would charge `102` -10, failing. |
| DC-12 first morpheme host | length 1: `103` (host row 0) | 0.0 (G10 ruled: no prev, no host check) | A BOS-mismatch implementation gives -10; fails. |
| DC-13 γ scaling | length 1: `101`, `local_weight = 2.0`, `rnn_weight = 0` | `local_score == -4.0`, `score == -8.0` | Skeleton gives 0/0; a γ-ignoring implementation gives -4/-4. |
| DC-14 split テ形 host | length 2: `109` (surface `て`, cell 9/0/0) → `110` (host row 1, `acceptsSplitTe=true`) | 0.0 | Skeleton ignores the surface fallback and charges the host mismatch: -10 vs 0. |

Note on DC-3 and DC-8: the no-match magnitude alone does not prove deferral
because entry-charging also yields -10. DC-2's refund (a licence match must
erase the prev charge) and DC-8's completion (a deferred final must be charged
even though no successor exists) are the load-bearing cases; DC-3 is only a
companion.

### 6.3 Live engine test (`tests/engine_test.cpp`, addition)

Use the existing `SharedFixture` engine and a new lazy live fixture for the
dictionary + `FormLegality` + `DictionaryCells` (mirroring
`DirectLinearFixture` at `tests/engine_test.cpp:122-140`). Input exactly
`いるかがおよぐきれいなうみ`. Options: default weights, but widen the beam and
n-best enough to retrieve both candidates, e.g. `beam_width = 256`,
`nbest = 64`. Do not pin ranks or `Candidate.score`.

Locate:

- **bad candidate**: a returned candidate whose surface contains `切れい`
  (the live chain `イルカ → が → 泳ぐ → 切れ(63236) → い(58) → なう → …`).
  `docs/phase5/INVESTIGATE-formtable.md` and
  `docs/phase5/INVESTIGATE-pair.md:19-21` pin the chain.
- **clean gold candidate**: a returned candidate whose surface is
  `イルカが泳ぐきれいな海` and for which the host-mismatch scan over its
  morphemes finds no host violation (the unsplit `きれいな` segmentation).
  The engine's current rank-10 candidate with that surface is the split
  `き + れ + い + な` chain and fails the scan; see G1. If no candidate with
  the gold surface passes the scan at the chosen width, fail with a message
  naming G1 rather than asserting against the split chain.

Assertions (no ranking or exact-score pins):

1. In the bad candidate, locate the adjacent pair `切れ`(63236) → `い`(58)
   (by the live ids or by surfaces `切れ`/`い`). Use
   `FormLegality::record(58).hostRow`, `DictionaryCells::cell(63236)`,
   `surfaces.surface(63236)`, and
   `hostMatches(hostRow, cell, previousSurface)` to assert
   `hostRow != kNoHostRow` and the match is false. This is the direct evidence
   that the `切れ → い` transition receives the host penalty. Then optionally
   verify that at least one more host mismatch exists (`い → なう`) but do not
   make the test depend on it.
2. For the clean gold candidate, iterate adjacent pairs; use the same calls
   with each pair's previous surface to assert **no** pair has
   `hostRow != kNoHostRow && !hostMatches(hostRow, cell, prevSurface)` (the
   single-`きれいな` chain has no table host lexeme).
3. `CHECK(bad->local_score < cleanGold->local_score);`
4. `CHECK(cleanGold->local_score >= 0.0f);` (local penalties are non-positive,
   so this is a sign/zero check, not a magnitude pin).
5. Optional: `CHECK(bad->local_score <= -kIllegitPenalty);` (at least one
   illegit/host penalty). If Lead considers this too close to a score pin,
   drop it; assertion 1 already establishes the host penalty source.

Predicted RED shape: with the skeleton decoder ignoring form legality,
`bad->local_score == cleanGold->local_score` (both 0), so assertion 3 fails.
If the widened engine search does not return the clean-gold segmentation, the
test fails at the G1 guard before assertion 1; that is a deliberate surfacing of
G1, not a test bug.

Do not assert `Candidate.score`, candidate order, or exact local totals.
Do not use the split rank-10 `き + れ + い + な` segmentation as the clean
gold; under G1's all-records attachment it is host-penalised exactly like the
bad chain, and asserting otherwise would contradict the table.

### 6.4 Regression cases

- All existing decoder tests construct `BeamDecoder(scorer, surfaces)`; with
  null form/cells, their `local_score` and `score` arithmetic must not change
  (`tests/decoder_test.cpp:219, 257, 886`).
- All existing unknown tests construct `BeamDecoder(production, surfaces)`;
  null form/cells preserves their exact unknown local scores
  (`tests/unknown_test.cpp:319, 390, 491, 526, 558`).
- Engine case 12 (synthetic unknown) must still be `local_score == -18.0f`
  (`tests/engine_test.cpp:334`).
- Engine E-Q2 (`tests/engine_test.cpp:450`) asserts a dictionary stem candidate
  has `local_score == -stemPenalty`. G17 is ruled **stack, no dedup,
  provisional**, so if that stem record belongs to one of the 100 table lexemes
  and is `illegit`/`suppressed`, the exact equality must fail. The RED delegate
  must record the candidate id and table verdict; if it is a table stem, rescope
  E-Q2 to assert the stacked value or select a non-table stem. Do not change the
  stacking rule to make this old pin pass.
- Engine E-C19/E-C20/E-C23/E-C24/E-C25 are structural/score-composition
  checks; they should continue to pass with the re-rank using the updated
  `local_score`.
- Full `ctest` must pass; any ranking-sensitive engine/CLI case that changes is
  audited against §1.2.5 (only 100 lexemes may change).

---

## 7. Process

1. **Lead skeleton** (Lead, not this subagent): add the header
   `form_legality.h` with the §2 declarations and doc comments; add stub
   `form_legality.cpp` (`record` default legit, `hostMatches` false,
   `hostRow` default, `classPenalty` 0); add an empty
   `form_table_data.cpp` (`generatedFormTable()` returns empty); add the
   decoder/adapter/engine/CMake seams with the optional pointers defaulting to
   nullptr and no accounting yet. Skeleton must compile and the full existing
   suite must stay green.
2. **RED delegate**: write only tests (`tests/form_legality_test.cpp`,
   decoder additions, engine live addition) per §6. Confirm they fail for the
   intended reasons and record the RED shapes. No source implementation beyond
   the skeleton.
3. **Lead audit**: verify the tests assert the plan's contracts (deferral
   refund, host match/mismatch, no double charge, completion, empty, live
   local differential) and do not pin ranks/exact scores. The §9 rulings are
   final; confirm the tests implement them, including CR-8's split-`て`
   fallback and CR-10's provisional stem stacking, before GREEN.
4. **GREEN delegate**: implement `form_legality.cpp`, the generator and
   committed `form_table_data.cpp`, decoder accounting, `DictionaryCells`,
   engine wiring, and CMake. Re-run the generator and `--check`; run the full
   suite.
5. **Lead REFACTOR/regression**: audit fidelity, re-run full `ctest`, check the
   generated file is byte-identical on regeneration, check no source/test
   outside the plan changed behavior, and confirm the only ranking changes are
   for the 100 table lexemes.

Commands (adjust the build directory to the existing one if different):

```sh
python3 scripts/gen_form_table.py --check
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

---

## 8. Out of scope

- Changing the table's judgments, adding lexemes, changing host classes, or
  editing `docs/phase5/illegit-forms.json` / `.md` (read-only inputs here).
- Applying form penalties in `ProductionScorer::localScoreFor`,
  `RnnStepResult`, or `Transition.penalty`; the application point is the
  decoder's local term only.
- New `ConversionOptions` knobs or configurable penalty magnitudes; the three
  constants are fixed.
- Changing RNN/linear weights, beam width, diversity caps, or the post-decode
  re-rank.
- Changes to unknown/stem penalties or the one-mora unknown factor.
- Runtime JSON parsing, model loading in the generator, or build-time code
  generation.
- A licence-id mapping: licences remain surface strings.
- Normalizing licence surfaces or candidate surfaces beyond the existing
  `SurfaceLookup` bytes.
- Extending host restrictions beyond the 29 table host rows or applying them
  to non-table lexemes.
- Sentence splitting, EOS scoring, or CLI/UI flags.
- Performance work beyond the O(log 2488) record lookup and O(classes) host
  check.
- Pinning live rankings or exact live scores in tests.

---

## 9. Correction record — FINAL rulings

Plan status: **FINAL**. The rulings below resolve the §1.3 gap register. The
plan is binding as written; no code is written by this document.

| ID | date | pinned decision | ruling | status |
|---|---|---|---|---|
| CR-1 | 2026-12-11 | G1 host attachment | Implement as a **generated 632-entry record-id → host-row-index map**, produced by `gen_form_table.py`; no runtime traversal to the lexeme and no hand-copied entries. G2's host-row array stays. The map is a generation mechanism, not a semantic change: the split rank-10 `き + れ + い + な` “gold” chain remains host-penalised; the live test still targets the clean unsplit `きれいな` segmentation. | closed |
| CR-2 | 2026-12-11 | G8 deferred accounting | Confirmed as proposed: non-licence rows charge once at entry; licence-bearing rows charge once at successor resolution or completion; no double charge. | closed |
| CR-3 | 2026-12-11 | G9 completion timing | Confirmed completion-only. The final charge updates `Candidate.local_score/score` after final-survivor selection; it does not affect which hypotheses reach the final beam. | closed |
| CR-4 | 2026-12-11 | G10 first morpheme | Confirmed: no host check on the first morpheme of a chain (BOS has no cell). | closed |
| CR-5 | 2026-12-11 | G11 host-row class penalty | Confirmed: host rows never contribute a standalone class penalty; their verdict supplies only the host-mismatch magnitude. | closed |
| CR-6 | 2026-12-11 | G12 synthetic previous morpheme | Confirmed: conservative mismatch (`MorphemeCell{0,0,0}`), charging the host penalty. | closed |
| CR-7 | 2026-12-11 | G13 surface licences | Confirmed: licence matching is by candidate surface, including synthetic candidates. | closed |
| CR-8 | 2026-12-11 | G15 / テ形 host class | The `テ形 of any verb` host class (a class expanding to pos 2 / conjForm 14 with `acceptsSplitTe=true`) additionally matches when the previous morpheme's surface is exactly `て`. Rationale: stock fuses (`たべて + いる`) but the decoder may split (`たべ + て + いる`); a false `-10` on the split form would be a correctness bug. Only exact `て`; `で` is not covered. `連用形テ形 of any verb` is the same cell but does not set `acceptsSplitTe`; the ruling names the `テ形 of any verb` string only. | closed |
| CR-9 | 2026-12-11 | G16 host-class membership | `サ変` = conjType 16 + 17; `カ変` = 14 + 15 (`来る` is 15 in this dictionary); `ナ形容詞` = 21–23; `イ形容詞` = 18–20; generic `形容詞` = 18–24. | closed |
| CR-10 | 2026-12-11 | G17 stem interaction | Keep both penalties for now; **no dedup**. This is deliberately provisional and is to be revisited after the harness sees the effect. | provisional |
| CR-11 | 2026-12-11 | G3, G4, G5, G6, G7, G14 | Adopted as written; no correction issued. The §3.6 embedded/parsed jumandic id table remains the id source. | closed |
| CR-12 | 2026-12-11 | Live-test gold definition | G1's map does not change semantics: the split rank-10 candidate remains host-penalised, so “gold chain” means the clean unsplit `きれいな` segmentation. If the widened engine search cannot return it, the test surfaces G1 rather than testing the split chain. | closed |

The four test groups remain unchanged in scope:

1. `tests/form_legality_test.cpp` — synthetic table lookup (unknown id, verdicts,
   licence exposure, host match/mismatch, wildcard, generated spot checks, and
   the CR-8 split-`て` fallback as FL-9).
2. `tests/decoder_test.cpp` — fake-universe transition accounting (entry,
   deferred prev, licence refund, host match/mismatch, no double charge,
   completion, empty candidate, synthetic candidate, first morpheme, γ scaling,
   and the CR-8 split-`て` host as DC-14).
3. `tests/engine_test.cpp` — live `いるかがおよぐきれいなうみ` test: the
   `切れ → い` host mismatch on the bad candidate and the clean gold candidate
   with no host mismatch, no rank/score pins.
4. Existing suites — decoder/unknown null-form paths, engine synthetic
   `-18.0f`, E-Q2 stem audit under provisional G17 stacking, and full `ctest`.

No other files are changed by this plan. The rulings add FL-9 and DC-14 within
the existing four groups; no new test group is introduced.

## 10. RED-phase record (2026-12-11)

Observed RED (BUILD-OK gated, lead-verified after the corrections below):

| binary | cases | pass/fail | assertions | exit |
|---|---|---|---|---|
| `eternitype_form_legality_test` | 9 | 2/7 | 54 (31/23) | 23 |
| `eternitype_decoder_test` | 37 | 29/8 | 274 (265/9) | 9 |
| `eternitype_engine_test` | 28 | 27/1 (the live case) | 10 of the case's 12 (2 failed) | 2 |
| full `ctest` | 15 targets | 12 pass | — | 8 |

Corrections issued during RED (lead):

- **CR-13 — §6.1/§6.2 predicted-fail sets were over-broad.** FL-1, FL-6,
  DC-2, DC-4, DC-10, DC-11, DC-12, DC-14 expect 0.0 / defensive defaults, which
  the honest stubs already satisfy; they pass at RED and are regression-bearing
  at GREEN. §6.2's DC-2 "predicted RED" text (which assumed an entry-charging
  implementation) contradicted its own expected column.
- **CR-14 — live-test width.** §6.3's example values (beam 256 / nbest 64) do
  not guarantee the precondition "n-best enough to retrieve both candidates":
  pre-diversity measurement put the clean unsplit `きれいな` hypothesis at rank
  475/512 and absent at 256. The case now uses beam 512 / nbest 256 (live: the
  gold-surface split chain ranks 125/512, well inside 256; 30 unsplit `きれいな`
  candidates appear). Assertions unchanged.
- **CR-15 — bad-candidate selection is by records, not substring.** At width
  512 the first surface containing `切れい` can be produced by a different
  `切れ` record and lacks the `63236 → 58` pair. The case selects the first
  candidate containing that adjacent pair, which is what §6.3 assertion 1
  actually needs; it then fails at the stub's `hostRow == kNoHostRow`.
- **CR-16 — E-Q2 audit.** The pinned stem candidate is `走` id 255838, which is
  not one of the 100 table lexemes (`kLegit`, no host row); E-Q2 is unchanged
  and still passes. G17 stacking remains untested by E-Q2.


## 11. GREEN-phase record (2026-12-11)

The GREEN implementation (generator + `form_legality.cpp` + decoder accounting
+ engine wiring) is a faithful transcription of §4; `scripts/gen_form_table.py`
emits 2488 records / 29 host rows / 632 attachments / 144 licences and passes
`--check`. Two frozen expectations required lead rescoping, both recorded here.

- **CR-17 — the live differential is unobservable; the live case asserts
  eviction instead.** §6.3's differential (`bad->local_score < clean->local`)
  presupposes that the pathological `切れ(63236) → い(58)` chain survives to the
  returned list. With the prohibitive host penalty applied at expansion (§4.4,
  CR-2) the chain is evicted, not demoted: at beam 512 / nbest 2000 every
  returned candidate has `local_score == 0`, and 167 candidates contain
  adjacent `切れ`/`い` surfaces produced by other records. This is exactly the
  §8 G1 search-finding branch ("if that path is pruned, report it as a search
  finding, never weaken the assertion"): the assertion itself is unreachable,
  not merely failing. The live case is rescoped to the two observable
  invariants and keeps no ranking pins: (1) no returned candidate carries the
  `63236 → 58` pair — at RED that pair was returned at rank 125/512 at nbest
  256, so its absence is the live evidence that the §4.7 wiring is active;
  (2) the clean gold-surface candidate (unsplit `きれいな`, no host violation)
  is returned with `local_score == 0.0f`. The arithmetic differential remains
  covered by the fake-universe cases DC-3/DC-8 (arrival `-10` and final
  deferred `-10`), where the chain cannot be pruned.
- **CR-18 — E-C18 score identity needs a tolerance once `local != 0`.**
  E-C18 compares the decoder's `score` with `expectedScore()` by strict
  equality. That holds only while `local_score` is zero on its inputs: the
  decoder accumulates per transition (`((total + α·rnn) + γ·local)` which is
  itself `hyp.total + …`), whereas `expectedScore()` evaluates
  `α·rnn_score + γ·local_score` in one expression. A stem-penalised candidate
  (`今日は行車に行く`, `local = -3`) now enters the top 10 because the form
  penalties push other candidates down, exposing the last-bit associativity
  difference. The case now compares with `Approx(1e-4f)`, matching E-C19's
  established tolerance; the β = 0 semantics it guards (`linear_score == 0`,
  defaults == explicit C-stock) are unchanged. No production arithmetic and no
  pinned op order changed.

Lead REFACTOR: the per-transition `surfaces.surface(tr.morpheme)` call feeding
`surfaceHash` now reuses `candSurface` (same call, same argument); the null-path
dynamic-call count is unchanged.

Final gates observed firsthand: `eternitype_form_legality_test` 9 cases / 3179
assertions, `eternitype_decoder_test` 37 cases / 274 assertions,
`eternitype_engine_test` 28 cases / 1384 assertions, all exit 0; full `ctest`
15/15.
