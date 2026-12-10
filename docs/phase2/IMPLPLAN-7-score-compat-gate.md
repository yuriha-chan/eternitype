# IMPLPLAN-7 — §17.2 Score-Compatibility Gate (Phase 2, Unit 7)

Design refs: §17.2 (compatibility with the stock jumanpp binary = MANDATORY
acceptance gate for model reuse), §17.4 (conversion-case inputs), §9 (RnnScorer
component), §11 (unknown handling).

Provenance: every value in §5 was produced by
`docs/phase2/probes/probe10.cpp` (run log `probe10_run.log`, Lead-executed,
2026-12-10) which drives **our public components only** (MorphemeDictionary +
ReadingIndex + RnnScorer + normalize) against the stock pipeline
(`jumandic::JumanppExec`, conf.in flags verbatim). Probe10 is the §17.2 dry run:
**11 pass / 0 fail / 1 skip, every node score and every EOS bit-exact
(diff=0)**.

## 1. Objective and unit character

A Catch2 test (`tests/score_compat_test.cpp`, binary `ime_score_compat_test`)
that locks §17.2: for each gate input, the stock analyzer's top-1 morpheme
sequence must score identically (float tolerance) when re-scored through our
public adapter chain.

**This unit adds NO production code.** All components exist and carry their own
unit tests (Units 1-6). Design §17.2 mandates the compat test itself; the
implementation it verifies predates it by design (§21 phase order: probe →
adapter → gate).

## 2. Settled decisions

1. **Test-only unit; honest process note.** The stub-RED ceremony of prior
   units does not apply: there is no stub to hide behind and no new behavior to
   drive out. The falsification work has already been executed as probe10 (a
   failing dry run would have been a real adapter finding). Expected first
   observation of the test: ALL PASS. The gate's power to fail is demonstrated
   separately by the Lead's **sensitivity check** (§7.3): scratch-perturb the
   comparison in a local build, observe failure, revert, re-observe pass.
2. **Stock = arbiter** (standing rule from the Unit-5 incident). The gate
   compares OUR chain against LIVE stock values obtained in-process via
   `JumanppExec` — never against hardcoded score literals. §5 pins are used
   only for structural assertions (node counts, ids, which node is unknown),
   not for the compared scores themselves, except where noted (§6).
3. **Node matching = raw entryData row equality**, resolved through OUR OWN
   reading trie — the same lookup path the Phase-3 engine will use:
   `normalize(node reading)` → `ReadingIndex::exactSearch` → scan candidates,
   compare all 7 raw pointers (node row indexes 0..6 = surface, pos, subpos,
   conjform, conjtype, baseform, reading ↔ `Morpheme::{surfacePtr,posPtr,
   subposPtr,conjFormPtr,conjTypePtr,baseformPtr,readingPtr}`). Row match MUST
   be unique (`found == 1`); `found != 1` is a structural FAIL. Empirically
   unique on all 39 dic nodes of the §5 matrix (model dedup key guarantees it,
   IMPLPLAN-2 §9).
4. **Unknown nodes** (`nodeInfo().entryPtr().isDic() == false`):
   `rnnId = RnnScorer::resolveUnknownId(surface)`; `numCodepoints` from
   `nodeInfo().numCodepoints()`. Exception-score and state-advance semantics
   are Unit 6's; the gate only compares.
5. **Comparison target**: per-connection raw RNN score =
   `lat->boundary(c.boundary)->scores()->forPtr(c).at(1)` (scorerIdx 1 = RNN;
   idx 0 = perceptron, out of scope). EOS = raw score of the top connection
   into EOS: `lat->boundary(nbnd-1)->starts()->beamData().at(0).ptr` →
   `scores()->forPtr(eosPtr).at(1)`. Tolerance: `|diff| < 1e-4` (§17.2 "float
   tolerance"; empirically diff=0 on the whole matrix).
6. **nbnd == 3 → structural skip** (matches `AnalysisPath::fillIn`'s own
   empty-string branch, analysis_result.cc:32): the empty input has no valid
   stock EOS reference (`beamData().at(0)` is not written for that shape; a
   naive read hands back garbage — this exact crash was observed in the first
   probe10 run). The empty-input test case asserts the SHAPE (analyze Ok,
   nbnd==3, `path.totalNodes()==0`), not scores.
7. **Walk order = FORWARD** (`nextBoundary()`/`nextNode()` yield BOS→EOS;
   b12's "reversed" note was wrong; probe5/probe10 confirm).
8. **JumanppExec config = jumandic.conf.in verbatim** (probe5 Part 3):
   modelFile + rnnConfig{nceBias=5.62844432562, unkConstantTerm=-3.4748115191,
   unkLengthPenalty=-2.92994951022, perceptronWeight=1.0, rnnWeight=0.0176};
   other conf fields = defaults. This reproduces the shipped binary's path
   AND its effective NCE constant (C=5.62844432562).
9. **Fixture = shared lazy**, built once per test binary run: JumanppEnv +
   MorphemeDictionary + RnnScorer (load + buildVocabMap) + ReadingIndex +
   JumanppExec. Per input: fresh `AnalysisResult`/`AnalysisPath`, fresh
   `RnnState` chain. Model path via compile def `JUMANPP_IME_TEST_MODEL`.
10. No upstream edits; no changes outside `tests/` + root `CMakeLists.txt`
    (new test target only).

## 3. Skeleton (Lead-owned, created before delegation)

- `tests/score_compat_test.cpp`: include shell only (catch.hpp,
  `jumanpp_ime/{morphemes,normalize,reading_index,rnn_scorer}.h`,
  `core/env.h`, `core/analysis/analysis_result.h`,
  `core/analysis/analyzer_impl.h`, `jumandic/shared/jumandic_env.h`,
  `jumandic/shared/jumanpp_args.h`).
- CMake target `ime_score_compat_test`: test_main + score_compat_test +
  morphemes.cpp + reading_index.cpp + rnn_scorer.cpp + normalize.cpp; link
  `jpp_core jpp_jumandic jpp_rnn utf8proc_static`; compile def
  `JUMANPP_IME_TEST_MODEL` (same as ime_morphemes_test).
- Verified state: configure 0, build 0, "No tests ran", existing ctest 6/6.

## 4. Protocol (per input; = probe10 `runOne`, transcribed)

```
analyze(input) via exec → analyzer = exec.analyzerPtr()
lat = analyzer->impl()->lattice(); nbnd = lat->createdBoundaryCount()
REQUIRE(analyze Ok); if nbnd == 3 → empty-shape case (§2.6), no walk
eosPtr = lat->boundary(nbnd-1)->starts()->beamData().at(0).ptr   // after the nbnd==3 guard
ar.reset(*analyzer); REQUIRE Ok; ar.fillTop1(&path); REQUIRE Ok
surfF/readF = om.stringField("surface"/"reading"); REQUIRE both
state = scorer.initialState()
while path.nextBoundary(): while path.nextNode(&c):
    walker: surface = surfF[walker], reading = readF[walker]
    starts = lat->boundary(c.boundary)->starts()
    ninfo = starts->nodeInfo().at(c.right)
    feats  = starts->entryData().row(c.right)        // raw row, idx 0..6
    stockRnn = lat->boundary(c.boundary)->scores()->forPtr(c).at(1)
    if ninfo.entryPtr().isDic():
        REQUIRE feats.size() >= 7
        cands = index.exactSearch(normalize(reading))
        matches = [id in cands where all 7 ptr fields equal feats[0..6]]
        REQUIRE(matches.size() == 1)
        rnnId = dict.at(match).rnnId
    else:
        rnnId = scorer.resolveUnknownId(StringPiece(surface))
    res = scorer.step(state, {rnnId, (u32)ninfo.numCodepoints()})
    CHECK(|res.score - stockRnn| < 1e-4)
    state = res.state
eosOurs = scorer.finish(state)
eosStock = lat->boundary(eosPtr.boundary)->scores()->forPtr(eosPtr).at(1)
CHECK(|eosOurs - eosStock| < 1e-4)
```

## 5. VERIFIED ground truth (probe10_run.log; DO NOT re-probe, DO NOT tune)

Fixture echo pins: vocab stats total=1,778,692 knownHits=447,214
knownMisses=1,331,478; index readings=1,151,411.

Per input (N = node count; "id" = rnnId; scores bit-exact, listed for §6
structural pins only):

| input | nodes (dic/unk) | chain: surface=id(score) | EOS |
|---|---|---|---|
| きょうはいしゃにいく | 5/0 | きょう=4104(-5.1157427) は=5(0.86072397) いしゃ=59415(-15.420717) に=4(-0.39882088) いく=581(-5.0748315) | -3.7481403 |
| はし | 1/0 | はし=16754(-10.423817) | -4.9248672 |
| ほんをよんだ | 3/0 | ほん=6946(-8.4544716) を=7(1.5025902) よんだ=7793(-7.8841777) baseform よぶ | -3.9701481 |
| にわにはにわにわとりがいる | 6/1 | にわ=20296(-12.046953) に=4(-0.72057962) は=5(0.82610846) **UNK にわにわ=11(-15.19461, cps=4)** とり=8290(-7.4627857) が=6(0.4381814) いる=98(-1.6933949) | -4.2077651 |
| とうきょうだいがく | 2/0 | とうきょう=36027(-9.5443182) だいがく=42941(-8.2594748) | -0.82551575 |
| コンピューター | 1/0 | コンピューター=6075(-5.9938269) | -4.3153429 |
| てすとようみとうろくご | 6/0 | て=724(-6.3328509) す=8(-2.9389186) とよ=30468(-9.2856321) うみ=17421(-6.3061247) とうろく=57411(-17.347071) ご=9370(-7.8169966) | -3.4591997 |
| 医者に行った | 3/0 | 医者=2389(-7.3196931) に=4(2.6675057) **行った=78(-1.7054861) baseform 行く** | -3.3476481 |
| 本を読んだ | 3/0 | 本=368(-5.1714568) を=7(0.15815496) **読んだ=204(-2.0767379) baseform 読む** | -3.1481557 |
| 今日は医者に行く | 5/0 | 今日=109(-3.7590666) は=5(1.2343507) 医者=2389(-6.7200975) に=4(2.8581319) 行く=78(-1.0768723) | -3.2326236 |
| ぴぽぱぺぽをよんだ | 0/1 | **UNK=11(-29.844357, cps=9)** | -2.6697848 |
| "" (empty) | skip | nbnd==3, no stock EOS reference (§2.6) | — |

Conjugation facts locked by this matrix (user-approved pins): 行った (input
医者に行った, path position 3) → matched record baseform 行く, rnnId 78 — the
vocab word is the BASEFORM; 読んだ (本を読んだ, position 3) → baseform 読む,
rnnId 204. ほんをよんだ (kana) top-1 maps よんだ → baseform よぶ ('call') —
stock ranking quirk at record level (REPORT-E), NOT an adapter bug.

## 6. Test matrix (13 cases; all behavioral, order-independent assertions)

Shared lazy fixture `Fx` (§2.9); each case `REQUIRE(Fx.ok)` style
preconditions like prior units.

- C1 fixture integrity: env/dic/index/scorer/exec all loaded; stats equal §5
  echo pins; `index.numReadings()==1,151,411`.
- C2 きょうはいしゃにいく: gate per §4; REQUIRE 5 nodes, all dic; per-node
  CHECKs; EOS CHECK.
- C3 はし: 1 node, dic; node+EOS.
- C4 ほんをよんだ: 3 nodes; REQUIRE the 3rd node's matched record
  baseform=="よぶ" && rnnId==7793 (locks the ranking quirk's record mapping).
- C5 にわにはにわにわとりがいる: 7 nodes, exactly 1 unk; REQUIRE the unk node
  resolves to id 11 and is at path position 4 (surface にわにわ); all node +
  EOS comparisons.
- C6 とうきょうだいがく: 2 nodes; +EOS.
- C7 コンピューター: 1 node (katakana dic record); +EOS.
- C8 てすとようみとうろくご: 6 nodes, all dic (no unk despite gibberish —
  stock segments via real kana words); +EOS.
- C9 医者に行った: 3 nodes; REQUIRE some node has matched record
  surface=="行った" && baseform=="行く" && rnnId==78 (conjugation sharing).
- C10 本を読んだ: 3 nodes; REQUIRE some node surface=="読んだ" &&
  baseform=="読む" && rnnId==204.
- C11 今日は医者に行く: 5 nodes; REQUIRE first node matched record
  rnnId==109 (今日 baseform pin from probe8/9); +EOS.
- C12 ぴぽぱぺぽをよんだ: exactly 1 node, unk; REQUIRE resolved id==11,
  numCodepoints==9; node + EOS-after-unk comparisons.
- C13 empty input: analyze("") Ok; nbnd==3; `path.totalNodes()==0`; NO score
  comparison (structural shape lock, §2.6).

Per-node score comparisons in every gate case are CHECKs (all must hold);
count/structural requirements are REQUIREs. Node-count REQUIREs come from §5.

## 7. Delegation protocol (adapted for a test-only unit)

1. Delegate (Senior-Programmer; Junior's model unavailable in this env) edits
   ONLY `tests/score_compat_test.cpp`, implementing §6 from this plan.
   Reference implementations to transcribe (read-only):
   `docs/phase2/probes/probe10.cpp` (the entire walk/match/compare logic) and
   `probe5.cpp` Part 3 (exec setup verbatim). Report →
   `docs/phase2/Implementation_Notes.ScoreCompat_RED.md` + in-chat counts.
2. Expected observation: **13/13 PASS** (probe10 already all-matched; §5 is
   verified). Any failure = a REAL finding — STOP, do not adjust expectations,
   report the mismatching input/node/our-vs-stock values. The stock binary is
   the arbiter. Gate the run on BUILD-OK (`cmake --build build/ime` success
   before running the binary; stale-binary false-green guard).
3. Sensitivity check (Lead, after audit): in a LOCAL scratch copy of the test
   (never committed), perturb one comparison (e.g. compare against
   `stockRnn + 1.0f`) → build → observe the gate FAIL on every node case →
   revert → re-observe 13/13. Records the gate's detection power in the notes.
4. Lead audit (TestCodeReviewer checklist), then REFACTOR decision on the test
   code (dedupe walk boilerplate into test-local helpers if the 11 gate cases
   repeat it — one shared `runGateCase(fx, input, expectedNodes)`-style helper
   is acceptable and preferred over 11 copies), then full regression
   (ctest 7/7).

## 8. Out of scope

Our own beam search / decoder (Phase 3), linear-scorer comparison
(`forPtr().at(0)`, §12/Phase 5), total-score aggregation α/β/γ (§3, Phase 3),
§17.3 exhaustive reference decoder, engine/CLI wiring, performance targets
(§19). The gate compares per-morpheme RNN scores + EOS only, per §17.2's
"same morphemes/keys/initial state/BOS-EOS/aggregation" at the adapter level.
