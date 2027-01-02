# Using libspt

libspt reads SpeedTree 4 `.spt` files and grows the trees they describe. It is for
any engine or viewer. It has no renderer and opens no files: bytes go in, geometry
comes out.

## Two parts

|  | SpeedTree | The games |
| -- | -- | -- |
| Headers | `spt/` | `spt/games/` |
| What it is | what SpeedTree's own runtime does: read a `.spt` file, grow the tree, choose LODs, move it by wind | what Oblivion and Fallout 3 do around that: seeds, size, texture folders, leaf meshes, wind over time, physics, distant trees |
| Needed | always | only to show trees as these games do |
| Pages | [reading.md](reading.md), [growing.md](growing.md) | [games.md](games.md), [lighting.md](lighting.md), [shadows.md](shadows.md), [distant-trees.md](distant-trees.md) |

The games' part uses SpeedTree's part, never the other way round. A test checks
that (`tests/test_boundary.cpp`). Both are in the namespace `Spt` and in the one
library, so it's the include path that shows which part something is from.

Two things in SpeedTree's part still carry a game's name or number:

- **`Game`.** Both games have SpeedTree's runtime built in, but not the same build.
  Oblivion's computes in double precision and Fallout 3's in single precision, with a
  few small differences more, so one file and seed give slightly different trees.
  `Game` says which build to match, and is named after the game because that's where
  the build is found. Without a game to match, either one will do.
- **The alpha test of 84** that `chooseLods` starts from is a setting of the games.

To grow a tree as its file describes it, SpeedTree's part is enough:

```cpp
Spt::Tree growAsInFile(std::span<const std::byte> bytes)
{
    return Spt::growTree(Spt::readTree(bytes));
}
```

## Pages

| Page | What it covers |
| -- | -- |
| [reading.md](reading.md) | `readTree`: from bytes to a `TreeFile` |
| [growing.md](growing.md) | `growTree`: from a `TreeFile` to geometry, LODs and bounds |
| [games.md](games.md) | the games' part: setup before growth, texture paths, leaf meshes, wind over time, physics shapes and what stops the player |
| [lighting.md](lighting.md) | how the games light branches, leaves and fronds, to test shaders against, and how Skyrim's leaves sway |
| [shadows.md](shadows.md) | the leaf shade that the games lay over the land around trees, and characters' shadows on branches |
| [distant-trees.md](distant-trees.md) | Fallout 3's and Skyrim's files, and Oblivion's `.lod` files and billboards |
| [performance.md](performance.md) | how fast libspt is over time, and how to check that a change doesn't make it slower |
| [viewer.md](viewer.md) | the example viewer, `sptviewer`, and its mesh format |
| [bridge.md](bridge.md) | `spt-bridge.dll`, with which a plugin for Oblivion grows its trees with libspt |
| [changes.md](changes.md) | what is new in each release, and what code that uses libspt has to change for it |
| [research-todo.md](research-todo.md) | What the specification still has to answer |

## Linking

libspt needs C++20 and has no dependencies. GCC from 11 and clang from 18 can build it, and give the same trees. Its tests and
examples need `<format>` as well, so GCC from 13.

For Windows it builds with MSVC (tried with Visual Studio 2026) and with MinGW-w64 (tried with GCC 16), the latter for
64-bit and 32-bit programs. MinGW-w64's trees are the same as on Linux, to the bit, for all 149 shipped files. MSVC's
are checked with the made-up files only, since those are the ones CI has.

For macOS it builds with Apple Clang, from macOS 26: older ones can't read a decimal number with `std::from_chars`. CI
has an Apple silicon Mac, and checks it with the made-up files only.

On 64-bit ARM the trees are the same as on x86 too, to the bit, for all 149 shipped files. That was tried on Linux, with
zig's clang and an emulator. An invalid operation gives a NaN with the other sign on ARM, so libspt puts the games' sign
back. It doesn't do that for a NaN in the file itself, which no shipped file has.

GCC and clang have to use SSE2 in 32-bit programs for x86, as the x87 rounds differently. libspt's CMake files see to
that; a build without them has to pass `-msse2 -mfpmath=sse` itself, or it stops with an error.

Link to the CMake target `libspt::spt`,
which is there in both ways to use libspt:

- as part of your build, with `add_subdirectory` or `FetchContent`. Tests and
  install rules are then off;
- installed, with `cmake --install <build folder>`:

```cmake
find_package(libspt 0.5 CONFIG REQUIRED)
target_link_libraries(engine PRIVATE libspt::spt)
```

While the version starts with 0, a change of its second number can break code
that uses libspt, so `find_package` only accepts the same one. A shared
libspt (`-DBUILD_SHARED_LIBS=ON`) carries both numbers in its soname, such as
`libspt.so.0.5`. A change to a public struct raises the second number.

## A tree on the screen, as in the games

This uses both parts. `tests/test_example.cpp`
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
    const float level = Spt::getLodLevel(tree.mFile, position, camera);
    return Spt::chooseLods(tree.mFile, level, countsBillboard, Spt::Game::Oblivion);
}
```

1. **Read** the file with `readTree`.
2. **Apply the game's setup** with `applyGameSetup`, from the games' part. Without it the tree is
   the one in the file, about a tenth of the size it has in play.
3. **Choose a seed** with `getRecordSeed`, also from the games' part, from the tree record's list of seeds
   (SNAM), the reference's byte (XSED) and a random number. The games keep one grown tree per record, so all its references
   look the same.
4. **Grow** it with `growTree`, once. This can be done on any thread.
5. **Upload the geometry.** Branches share one set of vertices, and each LOD is
   a triangle strip into it. Leaves are cards: take them as they are (*Leaves* in
   [growing.md](growing.md)), or as the games' own meshes with `makeLeafMesh`
   ([games.md](games.md)).
6. **Each frame**, move the wind on once with `advanceWind` ([games.md](games.md)).
   Then, for each tree, choose the LODs with `getLodLevel` and `chooseLods`, and draw
   each part with its alpha-test value.

**A whole program** is in `examples/engine`. It uses only the public headers and has no
renderer, so its parts can be copied into an engine:

| Function in `enginetree.hpp` | When | What it gives |
| -- | -- | -- |
| `loadTree` | once per tree record | vertex and index buffers with every LOD, and the textures' paths. Branch triangles run counterclockwise, seen from outside |
| `makeCollision` | once per reference | the trunk's capsule, where the reference stands |
| `makeWindMatrices` | each frame, for all trees | the shader's four wind matrices |
| `makeLeafMotion` | each frame, per tree record | how far the shader rocks and rustles the leaves |
| `chooseDrawCalls` | each frame, per reference | the parts and LODs to draw, with their alpha tests |

The program, `sptengine`, prints all of that for one file. libspt's own build makes it, unless
`LIBSPT_ENGINE_EXAMPLE` is off:

```sh
build/dev/examples/engine/sptengine tree.spt            # or: tree.spt fallout3
```

`readTree` and `growTree` throw `ReadError` and `GrowthError`, both
`std::runtime_error`s. An engine should catch them and show no tree.

## What stays the engine's job

[spt-in-play.md](../spec/spt-in-play.md) says how the games do each of these:

- loading the textures; libspt gives their paths ([games.md](games.md));
- drawing branches and leaves, with the camera-facing leaf cards (*Drawing
  branches*, *Drawing leaves*);
- moving vertices by the wind matrices, and the rock and rustle of leaves; libspt
  gives the matrices, amounts and times of each frame ([games.md](games.md));
- lighting, on the GPU; libspt has the games' formulas ([lighting.md](lighting.md));
- the canopy shadow; libspt marks the masks and says how to read them ([shadows.md](shadows.md));
- drawing distant trees; libspt gives the corners, the light, and Oblivion's fade
  ([distant-trees.md](distant-trees.md));
- physics; libspt gives the shapes ([games.md](games.md)).

## Threads

There is no global state. Reading and growing on several threads at once is
safe, and so is sharing a `TreeFile` or `Tree` that nobody changes.

## How exact it is

With the same file, seed and settings, libspt gives the same floats as the
games, to the bit. That is checked against what the games' own code gave
(`tests/oracles/`):

- for all 149 shipped files, when the files are there ([reading.md](reading.md), *Testing with
  the games' files*);
- for a small made-up file and some 480 broken copies of it, for each game. No game's
  files are needed for these;
- for the wind, the physics shapes, the seed choice, the LOD level and the tree record's values.

One thing isn't exact in play. The games' loading threads compute at 53 bits, as libspt does for Oblivion. A tree
that Oblivion grows on its main thread is computed at 24 bits, and can then have a few vertices or leaves
more or less. libspt always grows the first. The LOD level and the wind, which always run on
that thread, are at 24 bits here too. The tests check the counts: 28 of the 149 files differ
in Oblivion, one in Fallout 3.

The placed corners of distant trees, and the light, fog and fade of Oblivion's
billboards, match the games' within single-precision rounding, not to the bit. The tree
lighting matches their shaders to 0.000002, and leaves to 0.0001. Skyrim's leaves are within 0.0002 units.

The marks in the canopy shadow's masks are the games' own, texel for texel. The texture coordinates are
within 0.00002.

For New Vegas, use `Game::Fallout3`; that is an assumption, since its code is encrypted
by its copy protection and can't be studied.
