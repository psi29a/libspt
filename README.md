# libspt

A libre library for the tree data of Bethesda's games: it reads SpeedTree 4
`.spt` files and grows the trees they describe, and reads the files the games
draw distant trees from. Written as a documented clean room so that GPL
engines such as [OpenMW](https://openmw.org) can use it. GPL-3.0-or-later; every file says so ([REUSE](https://reuse.software)).

**Status:** the framework is in place: process, research tools and CI. No
library code yet: that comes from the specification, once research has
written it.

## Games

| Game | Trees | Distant trees |
| -- | -- | -- |
| Oblivion, Shivering Isles | 139 `.spt` files | no tree-LOD files; built at run time from billboard images [hypothesis] |
| Fallout 3 | 10 `.spt` files, NIF meshes | `.dtl` per LOD block, `.lst` per worldspace |
| Fallout: New Vegas | Fallout 3's 10 `.spt` files, NIF meshes | none in its archives |
| Skyrim, Skyrim SE | NIF meshes, no `.spt` | `.btt` per LOD block, `.lst` per worldspace, `<worldspace>treelod.dds` atlas |
| Fallout 4 | NIF meshes, no `.spt` | `.lst` for two small worldspaces; otherwise LOD NIFs through `.bto` object LOD [hypothesis] |

- All `.spt` files these games ship are the same version (`__IdvSpt_02_`).
- Tree NIF meshes are left to the engine's NIF reader. libspt covers what is
  specific to trees.
- Counts and paths: `re/notes/targets.md`.

## How it's made

- [CLEANROOM.md](CLEANROOM.md): research and implementation are separate
  sessions on separate sides. Only the specification (`docs/spec/`) and
  oracle results (`tests/oracles/`) cross between them.
- [LEGAL.md](LEGAL.md): which parts of EU law the project relies on, and
  where its limits are.
- [AGENTS.md](AGENTS.md): the rules for AI agents, for both roles.

## Layout

| Path | Side | What |
| -- | -- | -- |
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
uvx pre-commit install                   # format on every commit (CI enforces it)
uv run --project re pytest               # research tooling tests
```

## Formatting

Enforced in CI, with versions pinned in `.pre-commit-config.yaml`:

| Files | Formatter |
| -- | -- |
| Python | ruff (format and lint) |
| `pyproject.toml` | pyproject-fmt |
| C++ | clang-format, OpenMW's style |
| CMake | gersemi |
| Shell | shfmt |
| Markdown | mdformat, GitHub flavour, wrapping left as written |
| YAML | yamlfmt |
| JSON | pretty-format-json |
| TOML (except `pyproject.toml`) | taplo |
| Everything | trailing whitespace, final newline, LF line endings; SPDX licence and copyright ([REUSE](https://reuse.software)) |

## Roadmap

See [docs/ROADMAP.md](docs/ROADMAP.md).
