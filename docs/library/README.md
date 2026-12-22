# Using libspt

libspt reads SpeedTree 4 `.spt` files and grows the trees they describe, as
Oblivion or Fallout 3 grows them. It has no renderer and opens no files: bytes
go in, geometry comes out.

| Page | What it covers |
| -- | -- |
| [reading.md](reading.md) | `readTree`: from bytes to a `TreeFile` |
| [growing.md](growing.md) | `growTree`: from a `TreeFile` to geometry, LODs and bounds |
| [in-play.md](in-play.md) | texture paths and physics shapes |
| [distant-trees.md](distant-trees.md) | Fallout 3's `.lst` and `.DTL` files, and Oblivion's `.lod` files and billboards |
| [research-todo.md](research-todo.md) | What the specification still has to answer |

Everything is in the namespace `Spt`. Link to the CMake target `libspt::spt`,
which is there in both ways to use libspt:

- as part of your build, with `add_subdirectory` or `FetchContent`. Tests and
  install rules are then off;
- installed, with `cmake --install <build folder>`:

```cmake
find_package(libspt 0.1 CONFIG REQUIRED)
target_link_libraries(engine PRIVATE libspt::spt)
```

While the version starts with 0, a change of its second number can break code
that uses libspt, so `find_package` only accepts the same one.

## From a file to a tree on the screen

This is how an engine shows a tree as the games do. `tests/test_example.cpp`
builds and runs the code below.

```cpp
struct LoadedTree
{
    Spt::TreeFile mFile;
    Spt::Tree mTree;
};

LoadedTree loadTree(std::span<const std::byte> bytes, std::int32_t seed, const Spt::GameSetup& setup)
{
    LoadedTree loaded;
    loaded.mFile = Spt::readTree(bytes);

    Spt::GrowthSettings settings;
    settings.mGame = Spt::Game::Oblivion;
    settings.mSeed = seed;
    Spt::applyGameSetup(setup, loaded.mFile, settings);
    loaded.mTree = Spt::growTree(loaded.mFile, settings);
    return loaded;
}

Spt::LodChoice chooseForCamera(const LoadedTree& tree, const Spt::Vector3& position, const Spt::Vector3& camera)
{
    constexpr bool countsBillboard = true;
    const float level = Spt::getLodLevel(tree.mFile, position, camera, Spt::Game::Oblivion);
    return Spt::chooseLods(tree.mFile, level, countsBillboard, Spt::Game::Oblivion);
}
```

1. **Read** the file with `readTree`.
2. **Apply the game's setup** with `applyGameSetup`. Without it the tree is
   the one in the file, about a tenth of the size it has in play.
3. **Choose a seed** with `getRecordSeed`, from the tree record's list of seeds
   (SNAM) and the reference's byte (XSED), or a random number when the reference
   has none. The games keep one grown tree per record, so all its references
   look the same.
4. **Grow** it with `growTree`, once. This can be done on any thread.
5. **Upload the geometry.** Branches share one set of vertices, and each LOD is
   a triangle strip into it. Leaves are cards: see *Leaves* in
   [growing.md](growing.md).
6. **Each frame**, choose the LODs with `getLodLevel` and `chooseLods`, and draw
   each part with its alpha-test value.

`readTree` and `growTree` throw `ReadError` and `GrowthError`, both
`std::runtime_error`s. An engine should catch them and show no tree.

## What stays the engine's job

[spt-in-play.md](../spec/spt-in-play.md) says how the games do each of these:

- loading the textures; libspt gives their paths ([in-play.md](in-play.md));
- drawing branches and leaves, with the camera-facing leaf cards (*Drawing
  branches*, *Drawing leaves*);
- the wind matrices and the rock and rustle of leaves over time (*Wind in the
  engine*);
- drawing distant trees; libspt gives the corners, and Oblivion's light and fade
  ([distant-trees.md](distant-trees.md));
- physics; libspt gives the shapes ([in-play.md](in-play.md)).

## Threads

There is no global state. Reading and growing on several threads at once is
safe, and so is sharing a `TreeFile` or `Tree` that nobody changes.

## How exact it is

With the same file, seed and settings, libspt gives the same floats as the
games, to the bit. That is checked against what the games' own code gave for
all 149 shipped files (`tests/oracles/`). Some parts have no such check yet:

- static leaf lighting with lights on, and `moveByWind`: the oracles don't say
  which lights and matrices they used;
- files with a 7000 block: no game ships one;
- `getLodLevel`: the oracles start from the level;
- texture paths, physics shapes, which trees have a billboard, distant-tree quads,
  the `.lod`, `.lst` and `.DTL` readers and `getRecordSeed`: written from the
  specification, with no oracle.

The place, light, fog and fade of Oblivion's billboards match the game's within
single-precision rounding, not to the bit.

`Game` picks the arithmetic. Oblivion computes in double precision and
Fallout 3 in single precision, so the same file gives slightly different trees.
Use `Fallout3` for New Vegas too; that is an assumption, since its code can't
be studied.
