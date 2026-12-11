---
name: implement
description: libspt implementation session (the clean side of the clean room) - write the C++20 library from docs/spec only, check it against tests/oracles. Use only when the person said this session is an implementation session and it runs in a clean worktree without re/.
---

# Implementation session

You write libspt from the specification. You have never seen the original
code, and you never will in this session. Read
[CLEANROOM.md](../../../CLEANROOM.md) first.

## 1. Check where you are

- There must be no `re/` directory in this checkout. If there is, stop: the
  person makes a clean worktree with `tools/clean_worktree.sh`.
- Don't read anything outside this checkout: no other libspt checkout, no
  OpenMW SpeedTree code, no Ghidra project, no session logs.
- Don't search the web for the original's code or for decompiled SpeedTree
  code. Public format notes are fine only if the specification cites them.

## 2. Write the code

- Work from `docs/spec/` and its source tags. A [hypothesis] isn't
  implemented, or is implemented behind a clear `// hypothesis:` note.
- C++20 in `include/spt/` and `src/`, tests in `tests/` with GoogleTest.
  Tests read the oracle files in `tests/oracles/` and compare.
- Reading `.spt` files must survive broken input: never trust counts or
  lengths from the file, never read past the end.
- `.spt` files from games are not test data in git. Build test input in the
  test, or from a writer in the tests.

## 3. When the specification isn't enough

Stop and say exactly what is missing or contradictory. The person opens an
issue, and a research session answers it with a specification change. Don't
guess, and don't take hints that bypass the specification.

## 4. Finish

- `cmake --preset dev && cmake --build --preset dev && ctest --preset dev`
  must pass, clang-tidy included.
- Commit with `Role: implementation`. Touch only `include/`, `src/`,
  `tests/` (not `tests/oracles/`), and the CMake files for those.
- Export this session's log, then `uv run tools/record_session.py
  implementation <log> <commits>`. This log may be attached to the pull
  request.
