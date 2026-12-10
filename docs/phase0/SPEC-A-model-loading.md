# Phase 0 Exploration A — Model format & loader + build integration

Source tree: /workspace/jumanpp-ime/third_party/jumanpp (Juman++ v2.0.0-rc4).
Model file: third_party/jumanpp/model/jumandic.jppmdl (408 MB).
DO NOT modify any files. Read-only investigation.

## Questions (design.md §5.1 + build integration)

1. How is the `.jppmdl` model file loaded and parsed? Identify the loader code path
   (entry: probably `JumanppEnv` in src/core/env.{h,cc}, and model deserialization in
   src/core/impl/ or src/core/model*). What container/wire format is used
   (custom binary, protobuf, compressed)? What top-level sections exist inside the
   model (dictionary blob, feature/linear weights, RNN weights, embeddings, metadata)?
2. Is the model memory-mapped, streamed, or fully read into heap RAM? Any
   decompression? What is the expected resident memory after loading a ~408 MB model?
   (We have 4 GB RAM total, ~1.7 GB free — this is a hard constraint.)
3. What C++ classes hold, after load: (a) the dictionary, (b) linear model weights,
   (c) the RNN LM? Give exact class names + owning object graph from JumanppEnv down.
4. Is there any public/documented "model info" (version, checksums, dict hash) exposed
   that we could use as cache identity for our serialized reading index?
5. Build integration: read top-level CMakeLists.txt, src/core/CMakeLists.txt,
   src/rnn/CMakeLists.txt, model/CMakeLists.txt. What targets exist (libs, executables)?
   What external dependencies are REQUIRED vs optional (protobuf? eigen vendored where?
   darts-clone? any other vendored libs under libs/)? What C++ standard / compile flags?
   Would `add_subdirectory(third_party/jumanpp)` from our own CMake work out of the box,
   or what minimal set of options/patches would be needed (e.g. does the build require
   codegen steps, generated files, rc-only assumptions)? What minimum CMake version does
   it declare (we have cmake 4.5.1 which may need -DCMAKE_POLICY_VERSION_MINIMUM=3.5)?

## Report format (≤ 7000 chars total)

Write report to: /workspace/jumanpp-ime/docs/phase0/REPORT-A.md
- Answer each question by number. Every claim cites `path:line`.
- Include exact class/function signatures where asked.
- If something cannot be determined from source, write `UNKNOWN` + what you checked.
- End with a short "Modification scope" note: can model loading be reused as-is from
  our code without patching jumanpp (yes/no + what header to include)?
