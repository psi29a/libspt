# What the games add

Everything in `spt/games/` is what Oblivion and Fallout 3 do around SpeedTree, not
SpeedTree itself ([README.md](README.md), *Two parts*). It is optional: use it to
show trees as these games do, and leave it out otherwise. The facts are from
[spt-in-play.md](../spec/spt-in-play.md), and *What the games set before growth* in
[spt-growth.md](../spec/spt-growth.md).

| Header | What it has |
| -- | -- |
| `spt/games/gamesetup.hpp` | the seed, size, LOD distances and dimming the games grow a tree with |
| `spt/games/textures.hpp` | where the games keep a tree's textures |
| `spt/games/treewind.hpp` | the wind matrices and the leaves' rock and rustle, frame by frame |
| `spt/games/physicsshapes.hpp` | the physics shapes the games make from a file's collision objects |
| `spt/games/distanttrees.hpp` | the `.lst`, `.DTL` and `.btt` files, and crossed quads: [distant-trees.md](distant-trees.md) |
| `spt/games/skyrimdistanttrees.hpp` | the light and fog of Skyrim's distant trees: [distant-trees.md](distant-trees.md) |
| `spt/games/distantbillboards.hpp` | the `.lod` files, and billboards: [distant-trees.md](distant-trees.md) |

## Setup before growth

```cpp
#include <spt/games/gamesetup.hpp>

std::int32_t getRecordSeed(
    std::span<const std::int32_t> treeRecordSeeds, std::uint8_t referenceSeedByte, std::uint32_t randomNumber);
ValidRecordValues chooseRecordValues(
    const TreeRecordValues& record, const TreeRecordValues& iniOverrides = sNoOverrides);
void applyGameSetup(const GameSetup& setup, TreeFile& file, GrowthSettings& settings);
```

`getRecordSeed` picks a seed from the tree record's list (SNAM) by the
reference's byte (XSED, or its first byte when it has four). Pass `sNoReferenceSeedByte`
(255) for a reference without one: `randomNumber`, the engine's own, then picks the seed. A
byte of 255 in the file does the same. An empty list gives `sPickSeed`.

The games keep one grown tree per tree record. The first reference that needs it decides the seed,
and all others show the same tree, even with another byte.

`chooseRecordValues` gives the values of the record's CNAM that the games use: the corner bend
(1st float), the branch dimming (4th) and the leaf dimming (5th). An INI setting
(`fTreeForceCS`, `fTreeForceBranchDimming`, `fTreeForceLeafDimming`) goes first when it is
in range: 0 or more for the bend, 0 to 1 for the dimmings. A value that isn't in range is empty,
and the tree keeps what its file gives. The bud angles (2nd and 3rd float) are left out,
because nothing in the games reads them. The bend is for the engine's leaf shader.

`applyGameSetup` changes a `TreeFile` and its settings
the way both games do before growth: size times 10, their own LOD distances,
dynamic lighting, the texture flip setting and the leaf group count. Call it once per `TreeFile`: a
second call scales the size again.

| `GameSetup` member | Default | From |
| -- | -- | -- |
| `mTreeSizeConversion` | 10 | game setting `fTreeSizeConversion` |
| `mLodMultiplier` | 1.2 | INI setting `fLODMultTrees`; Fallout 3 ships 0.5 |
| `mNearDistanceBase` | 2048 | game setting `fTreeNearDistanceBase` |
| `mFarDistanceBase` | 16384 | game setting `fTreeFarDistanceBase` |
| `mBranchDimming`, `mLeafDimming` | empty | `chooseRecordValues`; ignored outside 0 to 1 |

## Textures

```cpp
#include <spt/games/textures.hpp>

std::optional<BranchTextures> getBranchTextures(const TreeFile& file);
bool isLeafTextureTurnedOver(const TreeFile& file);
std::string getLeafTexture(std::string_view treeRecordIcon);
std::string getBillboardTexture(std::string_view treeRecordModel);
```

Paths are relative to the game's `Data` folder, with backslashes and the case of
the names they were made from. The games' file names ignore case.

- `getBranchTextures` gives the branch texture and its normal map, or nothing
  when the file names no branch texture. Not every texture has a normal map, so
  the engine has to check that the file exists. Its name is cut at the last
  underscore before `_n` is added: `Pine_Bark.dds` has `Pine_n.dds`. A name without
  an extension has no normal map, and `mNormal` is empty.
- `getLeafTexture` takes the tree record's ICON. The whole tree uses this one
  texture; the leaf maps' own names (`LeafMap::mTexture`) aren't loaded.
- `getBillboardTexture` takes the tree record's MODL, which starts with a
  backslash. The path stops at the first dot, also one in a folder's name. A path
  without a dot gets no extension.

When a tree's leaf maps don't all name the same texture, the games give vertex
*k* of a leaf card the *u* of `mLeafTextureCoordinatesByMapEntry`'s corner *k* and the *v* of
corner 3 − *k*. `isLeafTextureTurnedOver` says so: it compares the names without folders
but with extensions, and case matters. 138 of the 149 shipped trees have names that
differ. libspt leaves the coordinates as growth gives them, so the engine does
this.

## Leaf cards

The games' leaf shader has room for the corners of 12 cards. `applyGameSetup` spreads the leaves
over 2 groups for a tree of three leaf maps or fewer, else 1, so a tree of six maps fills
them. A tree with more maps would read past them in the games; no shipped tree has
more, and an engine can make its table as large as it needs. *Drawing leaves* in
[spt-in-play.md](../spec/spt-in-play.md) has the vertices of a card and the shader.

## Wind

```cpp
#include <spt/games/treewind.hpp>

void advanceTreeWind(
    TreeWind& wind, float speed, float seconds, Game game, const LeafSwaySettings& settings = {});
```

The games have one wind for all trees. Keep a `TreeWind`, and call `advanceTreeWind` once
per frame with the weather's wind speed (0 indoors) and the frame's length. Then:

- `mMatrices` are the four matrices for `getWindMatrix(input, 0, 4)`, in the layout
  of `moveByWind`. They turn a tree about its own origin: apply them before the
  reference's rotation, scale and place, which then turn and scale the sway too.
- `mRockAmount`, `mRustleAmount`, `mRockTime` and `mRustleTime` are for the leaf cards. The
  shader's times are these, times the tree record's rock speed (CNAM, 7th float) and rustle
  speed (8th); its angles are scaled by `TreeFile::mLeafRockScale` and `mLeafRustleScale`.

Call it in calm frames as well. When wind starts after a calm frame, the phases start again from 0,
as in the games. While it only changes, the trees sway faster or slower without a jump.
`LeafSwaySettings` are the game settings named `fLeaf…TimeScale` and
`fLeaf…SwayInfluence`, with the games' defaults.

## Physics shapes

```cpp
#include <spt/games/physicsshapes.hpp>

std::vector<PhysicsShape> makePhysicsShapes(
    const TreeFile& file, float referenceScale, Game game, float treeSizeConversion = 10);
```

The shapes are in the games' physics units, 0.14287672936916351 to a game unit.
`treeSizeConversion` is the game setting `fTreeSizeConversion`, the same as in
`GameSetup`.

A `PhysicsShape` is a `std::variant`:

| Shape | Members |
| -- | -- |
| `PhysicsSphere` | centre and radius |
| `PhysicsCapsule` | the centres of its two half spheres, and the radius |
| `PhysicsBox` | centre, and half its size along each axis |

A file with several collision objects only keeps the spheres, as in the games, which join
them into one shape.

The games only do this with the INI setting `bTreeTops` on, and it is off by
default. Only 10 of the 149 shipped files have collision objects.
