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
- Git still has `re/` in its history and on other branches. End every
  `git grep`, `show`, `log -p` or `diff` that reads another commit or branch
  with `-- ':!/re'`, which leaves it out. If you see some of it anyway, follow
  CLEANROOM.md, "Sessions".
- Don't read anything outside this checkout: no other libspt checkout, no
  other SpeedTree implementation, no Ghidra project, no session logs.
- Don't search the web for the original's code or for decompiled SpeedTree
  code. Public format notes are fine only if the specification cites them.

## 2. Write the code

- Work from `docs/spec/` and its source tags. A [hypothesis] isn't
  implemented, or is implemented behind a clear `// hypothesis:` note.
- C++20 in `include/spt/` and `src/`, tests in `tests/` with GoogleTest.
  Tests read the oracle files in `tests/oracles/` and compare. Programs built
  on the library go in `examples/`.
- Reading `.spt` files must survive broken input: never trust counts or
  lengths from the file, never read past the end.
- `.spt` files from games are not test data in git. Build test input in the
  test, or from a writer in the tests.

## 3. Plan the documentation with the code

The library is written for any engine or viewer to use, so the implementation plan
includes thorough documentation of libspt as part of the work, not after it:

- the public API: every type and function, what it takes, what it gives back,
  ownership and lifetimes, errors, and which game's arithmetic it follows;
- how an engine or viewer uses it, step by step: load a `.spt`,
  apply what the games set before growth, grow, take branch, frond and leaf
  geometry and LODs, choose a LOD, and drive wind;
- what stays the engine's job (rendering, shaders, wind animation) and what
  the specification says about it;
- a worked example that builds and runs in the tests.

Write it in `docs/library/`, from the specification and the library's own code only.

## 4. When the specification isn't enough

Stop and say exactly what is missing or contradictory, and write the question
in `docs/library/research-todo.md`. A research session answers it with a
specification change. Don't guess, and don't take hints that bypass the
specification.

If a pull request is open for the work, ask there too
([CLEANROOM.md](../../../CLEANROOM.md), "Asks on pull requests"). The same way
asks maintenance for changes to the build, CI or the tools.

## 5. Finish

- `cmake --preset dev && cmake --build --preset dev && ctest --preset dev`
  must pass, clang-tidy included.
- Commit with `Role: implementation`. Touch only `include/`, `src/`,
  `examples/`, `tests/` (not `tests/oracles/`), `docs/library/`, and the CMake
  files for those.
- Compare the performance and log it ([AGENTS.md](../../../AGENTS.md),
  "Performance").
- Export this session's log, then `uv run tools/record_session.py implementation <log> <commits>`. This log may be attached to the pull
  request.
