# Roadmap

## 1. Framework (this)

- [x] Clean-room process, legal notes, agent rules, role guard in CI
- [x] Research tooling: executable inspector, Unicorn harness, oracle files, PyGhidra wrapper
- [x] C++20 build with clang-tidy, GCC with sanitizers, GoogleTest, Linux CI
- [x] `spt-ghidra` against Ghidra 12.2 (snap): import, decompile, xrefs
- [x] A Unicorn oracle that runs one real function of the executable end to end

## 2. Research: the specification

Confirm each fact in `re/notes/openmw-hypotheses.md` and write it into `docs/spec/`:

- [x] File layout: tags, encoding, blocks, curves [file] [editor]
- [x] The random generator and its draw order [oracle]
- [x] Branch growth: frames, bending, rings, children [oracle]
- [x] Leaves: placement, map choice, collision [oracle]
- [x] What's still missing for identical trees: flares, fronds, blossoms, LODs, wind

## 2b. Research: distant trees

Mostly [file] facts: these are the games' own data formats, and the Steam
executables of Skyrim and New Vegas can't be studied (CLEANROOM.md).

- [x] Fallout 3: `.dtl` (one per LOD block) and `.lst` (one per worldspace)
- [ ] Skyrim, Skyrim SE: `.btt` (one per LOD block), `.lst`, and how the `treelod.dds` atlas is laid out
- [x] Oblivion: confirm that distant trees come from billboard images and references, with no files
- [x] Fallout 4: what it ships for trees (no `.spt`, NIF trees, 2 `.lst`, `.bto` object LOD)
- [ ] Fallout 4: confirm how distant trees are drawn, and whether `.bto` belongs here or with the NIF reader
- [ ] Whether any tree data inside NIF meshes needs libspt (wind, LOD), or stays with the NIF reader

## 3. Implementation

- [x] `.spt` reader that survives broken input, with a fuzzer (libFuzzer)
- [x] A writer for synthetic `.spt` test files, since game files can't be test data
- [x] Tree growth: geometry out (positions, normals, texture coordinates, indices, leaf cards), no renderer dependency
- [ ] Readers for the distant-tree files, the same way: never trust counts or sizes from the file (Fallout 3's are done; Skyrim's need a specification first)
- [ ] Tests against every oracle file (32 of 37; the rest wait for answers in [research-todo.md](library/research-todo.md))

## 4. OpenMW

- [ ] A/B: grow the same files and seeds with libspt and with OpenMW's `speedtree-geometry` branch, compare geometry and screenshots
- [ ] How OpenMW takes libspt: `extern/` copy or FetchContent, the way it takes its other libraries
- [ ] Rewrite OpenMW's SpeedTree merge request on top of libspt, replacing `components/spt` and the growth code

## Later

- [ ] macOS and Windows builds and CI
- [ ] Install rules and a CMake package config
- [ ] Releases with a version scheme
- [ ] Other games' `.spt` versions (SpeedTree 4.1/4.2 blocks)
