# libspt

A libre library that reads SpeedTree 4 `.spt` files and grows the trees they
describe, written as a documented clean room so that GPL engines such as
[OpenMW](https://openmw.org) can use it. GPL-3.0-or-later.

**Status:** the framework is in place: process, research tools and CI. No
library code yet: that comes from the specification, once research has
written it.

## Games

| Game | Trees | libspt |
|---|---|---|
| Oblivion, Shivering Isles | 139 `.spt` files | yes |
| Fallout 3 | 10 `.spt` files | yes |
| Fallout: New Vegas | Fallout 3's 10 `.spt` files | yes |
| Skyrim, Skyrim SE | NIF meshes, `.btt`/`.lst` distant trees, no `.spt` | not `.spt`; see the roadmap |
| Fallout 4 | to be checked | to be checked |

All `.spt` files these games ship are the same version (`__IdvSpt_02_`).

## How it's made

- [CLEANROOM.md](CLEANROOM.md): research and implementation are separate
  sessions on separate sides. Only the specification (`docs/spec/`) and
  oracle results (`tests/oracles/`) cross between them.
- [LEGAL.md](LEGAL.md): which parts of EU law the project relies on, and
  where its limits are.
- [AGENTS.md](AGENTS.md): the rules for AI agents, for both roles.

## Layout

| Path | Side | What |
|---|---|---|
| `docs/spec/` | crosses | The specification the library is written from |
| `tests/oracles/` | crosses | What the original returned for chosen inputs |
| `re/` | research | Ghidra and Unicorn tooling (uv), research notes |
| `include/spt/`, `src/` | implementation | The library (C++20) |
| `tests/` | implementation | GoogleTest tests |
| `tools/` | both | The role guard, session records, clean worktrees |
| `provenance/` | both | Which session produced which commits |

## Build

Linux for now: Ubuntu 26.04 or newer, CMake 3.25+, Ninja, Clang with
clang-tidy, or GCC.

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev   # Clang + clang-tidy
cmake --preset gcc && cmake --build --preset gcc && ctest --preset gcc   # GCC + ASan/UBSan
```

Python tools use [uv](https://docs.astral.sh/uv/):

```sh
uv run tools/role_guard.py               # are the commits on the right side?
uv run --project re pytest               # research tooling tests
```

## Roadmap

See [docs/ROADMAP.md](docs/ROADMAP.md).
