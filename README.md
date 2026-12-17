# libspt

A libre library for the tree data of Bethesda's games: it reads SpeedTree 4
`.spt` files and grows the trees they describe, and reads the files the games
draw distant trees from. Written as a documented clean room so that GPL
engines such as [OpenMW](https://openmw.org) can use it. GPL-3.0-or-later; every file says so ([REUSE](https://reuse.software)).

## Status

libspt reads all 149 `.spt` files that Oblivion, Shivering Isles and Fallout 3
ship, and grows their trees. What the tests compare with the games' own code
matches bit for bit. OpenMW doesn't use it yet.

| Part | Progress | Still open |
| -- | -- | -- |
| Research | 8 of 11 roadmap items (73%) | Skyrim's distant trees, how Fallout 4 draws its distant trees, tree data in NIF meshes |
| Implementation | 3 of 5 roadmap items (60%) | Skyrim's distant trees, the last oracles |
| Checked against the games | 32 of 37 oracle files (86%) | leaf lighting and leaf wind on the CPU, the growth trace |
| OpenMW | 0 of 3 roadmap items | comparing trees, then moving OpenMW to libspt |

The shares count items in the [roadmap](docs/ROADMAP.md), not effort. Questions
the specification still has to answer are in
[docs/library/research-todo.md](docs/library/research-todo.md).

## Games

| Game | Trees | Distant trees |
| -- | -- | -- |
| Oblivion, Shivering Isles | 139 `.spt` files | no tree-LOD files; billboard images, placed at run time |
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
  oracle results (`tests/oracles/`) cross to the implementation side; only
  questions go back.
- [LEGAL.md](LEGAL.md): which parts of EU law the project relies on, and
  where its limits are.
- [AGENTS.md](AGENTS.md): the rules for AI agents, for both roles.

## Layout

| Path | Side | What |
| -- | -- | -- |
| `docs/spec/` | crosses | The specification the library is written from |
| `tests/oracles/` | crosses | What the original returned for chosen inputs |
| `docs/library/` | implementation | [How to use the library](docs/library/README.md), and its questions for research |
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
