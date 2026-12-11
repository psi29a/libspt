# Roadmap

## 1. Framework (this)

- [x] Clean-room process, legal notes, agent rules, role guard in CI
- [x] Research tooling: executable inspector, Unicorn harness, oracle files, PyGhidra wrapper
- [x] C++20 build with clang-tidy, GCC with sanitizers, GoogleTest, Linux CI
- [x] `spt-ghidra` against Ghidra 12.2 (snap): import, decompile, xrefs
- [ ] A Unicorn oracle that runs one real function of the executable end to end

## 2. Research: the specification

Confirm each fact in `re/notes/openmw-hypotheses.md` and write it into `docs/spec/`:

- [ ] File layout: tags, encoding, blocks, curves [file] [editor]
- [ ] The random generator and its draw order [oracle]
- [ ] Branch growth: frames, bending, rings, children [oracle]
- [ ] Leaves: placement, map choice, collision [oracle]
- [ ] What's still missing for identical trees: flares, fronds, blossoms, LODs, wind

## 3. Implementation

- [ ] `.spt` reader that survives broken input, with a fuzzer (libFuzzer)
- [ ] A writer for synthetic `.spt` test files, since game files can't be test data
- [ ] Tree growth: geometry out (positions, normals, texture coordinates, indices, leaf cards), no renderer dependency
- [ ] Tests against every oracle file

## 4. OpenMW

- [ ] A/B: grow the same files and seeds with libspt and with OpenMW's `speedtree-geometry` branch, compare geometry and screenshots
- [ ] How OpenMW takes libspt: `extern/` copy or FetchContent, the way it takes its other libraries
- [ ] Rewrite OpenMW's SpeedTree merge request on top of libspt, replacing `components/spt` and the growth code

## Later

- [ ] macOS and Windows builds and CI
- [ ] Install rules and a CMake package config
- [ ] Releases with a version scheme
- [ ] Other games' `.spt` versions (SpeedTree 4.1/4.2 blocks)
