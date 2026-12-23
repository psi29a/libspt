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
| `spt/games/physicsshapes.hpp` | the physics shapes the games make from a file's collision objects |
| `spt/games/distanttrees.hpp` | the `.lst` and `.DTL` files, and crossed quads: [distant-trees.md](distant-trees.md) |
| `spt/games/distantbillboards.hpp` | the `.lod` files, and billboards: [distant-trees.md](distant-trees.md) |

## Setup before growth

```cpp
#include <spt/games/gamesetup.hpp>

std::int32_t getRecordSeed(std::span<const std::int32_t> treeRecordSeeds, std::uint32_t referenceByteOrRandom);
void applyGameSetup(const GameSetup& setup, TreeFile& file, GrowthSettings& settings);
```

`getRecordSeed` picks a seed from the tree record's list (SNAM) by the
reference's byte (XSED). An empty list gives `sPickSeed`.

`applyGameSetup` changes a `TreeFile` and its settings
the way both games do before growth: size times 10, their own LOD distances,
dynamic lighting, and the leaf group count. Call it once per `TreeFile`: a
second call scales the size again.

| `GameSetup` member | Default | From |
| -- | -- | -- |
| `mTreeSizeConversion` | 10 | game setting `fTreeSizeConversion` |
| `mLodMultiplier` | 1.2 | INI setting `fLODMultTrees`; Fallout 3 ships 0.5 |
| `mNearDistanceBase` | 2048 | game setting `fTreeNearDistanceBase` |
| `mFarDistanceBase` | 16384 | game setting `fTreeFarDistanceBase` |
| `mBranchDimming`, `mLeafDimming` | −1 | the tree record's CNAM, 4th and 5th float; ignored outside 0 to 1 |

## Textures

```cpp
#include <spt/games/textures.hpp>

std::optional<BranchTextures> getBranchTextures(const TreeFile& file);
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

When a tree's leaf maps don't all name the same texture, the games give corner
*k* of a leaf card the *v* of corner 3 − *k*. They compare the names without folders
but with extensions, and case matters; 138 of the 149 shipped trees have names that
differ. libspt leaves
`Tree::mLeafTextureCoordinatesByMapEntry` as growth gives it, so the engine does
this.

## Physics shapes

```cpp
#include <spt/games/physicsshapes.hpp>

std::vector<PhysicsShape> makePhysicsShapes(const TreeFile& file, float scale);
```

`scale` is the game setting `fTreeSizeConversion` (10) times the reference's
scale. That gives game units; for Havok's units, multiply it by
0.14287672936916351 too.

A `PhysicsShape` is a `std::variant`:

| Shape | Members |
| -- | -- |
| `PhysicsSphere` | centre and radius |
| `PhysicsCapsule` | the centres of its two half spheres, and the radius |
| `PhysicsBox` | centre, and half its size along each axis |

A file with several collision objects only keeps the spheres, as in the games.

The games only do this with the INI setting `bTreeTops` on, and it is off by
default. Only 10 of the 149 shipped files have collision objects.
