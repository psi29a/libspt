# Research tools (the dirty side)

Only research sessions use this directory, and implementation sessions never
see it: it's left out of their worktrees (CLEANROOM.md). It's a uv project.

```sh
uv sync --project re                      # Unicorn, Capstone, pefile, the tests
uv run --project re spt-exe               # which executable, its hash and sections
uv run --project re pytest                # the harness's own tests
uv sync --project re --group ghidra       # PyGhidra, for spt-ghidra
uv run --project re --group ghidra spt-ghidra import
```

| Path | What |
| -- | -- |
| `libspt_re/exe.py` | Finds your executable (`LIBSPT_GAME_EXE`, else the Steam path), its SHA-256, sections and imports |
| `libspt_re/emu.py` | Unicorn: maps the sections and calls one function. Never runs the entry point or a DRM wrapper |
| `libspt_re/oracle.py` | Writes and reads `tests/oracles/*.tsv` |
| `libspt_re/inspect_exe.py` | `spt-inspect`: strings, raw references, disassembly, constants, without Ghidra |
| `libspt_re/spt_oracles.py` | `spt-oracles`: runs the game's SpeedTree code in Unicorn and writes `tests/oracles/` |
| `libspt_re/fo3_oracles.py` | `spt-fo3-oracles`: the same for Fallout 3's build (`LIBSPT_FO3_EXE`, else the Steam path) |
| `libspt_re/nif_mesh.py` | `spt-nif-mesh`: a small made-up tree as a NIF file that Oblivion draws, field by field |
| `libspt_re/lamps.py` | `spt-lamp-oracles`: which lamps light an object in both games, their order, and their fade with distance |
| `libspt_re/fo3_highlights.py` | `spt-fo3-highlight-oracles`: the fade of Fallout 3's highlights, where they stop, and what it drops of fading branches |
| `libspt_re/fo3_tree_shadows.py` | `spt-fo3-tree-shadow-oracles`: the canopy shadow under Fallout 3's trees, the shadows of actors on a branch, and the flag that brings highlights |
| `libspt_re/library_billboards.py` | `spt-library-billboard-oracles`: the library's own billboards around made-up trees; `--sweep` compares `billboard_model.py` with both games |
| `libspt_re/tree_parts.py` | `spt-tree-part-oracles`: the parts of a grown tree as both games draw them: alpha test, highlights by normal map format, NaN vertices, and what replaces a stand-in |
| `libspt_re/tree_shadows.py` | `spt-tree-shadow-oracles`: the canopy shadow (which trees cast it, its mask, texture coordinates and movement), other objects' shadows on branches, and the order in which a grown tree takes over from its billboard |
| `libspt_re/fo3_lod.py` | Reads Fallout 3's distant tree files (`LIBSPT_FO3_LOD_DIR` for its test) |
| `libspt_re/ghidra.py` | Headless Ghidra through PyGhidra: import, decompile, cross-references, into `work/` |
| `plugin/` | An OBSE plugin that puts libspt's trees into Oblivion and compares them with the game's |
| `notes/methods.md` | How we do research here: start with this |
| `notes/` | Research notes with addresses: which function does what, and how we know |
| `work/` | Git-ignored: the Ghidra project and decompiled output. Never leaves this machine |

Ghidra 12 needs a JDK 21 or later. `spt-ghidra` uses `GHIDRA_INSTALL_DIR`, else the snap
(`snap install ghidra`). Importing Oblivion.exe takes about 2.5 minutes. For Fallout 3, run it with
`LIBSPT_GAME_EXE` set to `Fallout3.exe`; both programs share one project. PyGhidra prints
"Java slot is null" tracebacks when the JVM shuts down; they are harmless.
