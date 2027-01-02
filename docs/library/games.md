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
| `spt/games/leafmesh.hpp` | the vertices and triangles the games draw leaves with |
| `spt/games/winddriver.hpp` | the wind matrices, and the rock and rustle of leaves, over time |
| `spt/games/treelighting.hpp` | how branches, leaves and fronds are lit: [lighting.md](lighting.md) |
| `spt/games/canopyshadow.hpp` | the leaf shade that trees lay over the land: [shadows.md](shadows.md) |
| `spt/games/shading.hpp` | fog, and a colour with alpha, for all that is drawn |
| `spt/games/lamps.hpp` | which lamps light a tree, and how they fade: [lighting.md](lighting.md) |
| `spt/games/sunlight.hpp` | where the sun's light comes from, by the hour or in a room: [lighting.md](lighting.md). `SunLight`, for both kinds of distant trees |
| `spt/games/referencerotation.hpp` | how a tree turns and leans with the reference that places it |
| `spt/games/physicsshapes.hpp` | the physics shapes the games make from a file's collision objects |
| `spt/games/trunkcollision.hpp` | the capsule around the trunk, which stops the player |
| `spt/games/distanttrees.hpp` | the `.lst`, `.DTL` and `.btt` files, and crossed quads: [distant-trees.md](distant-trees.md) |
| `spt/games/skyrimdistanttrees.hpp` | the atlas, loaded blocks, light and fog of Skyrim's distant trees: [distant-trees.md](distant-trees.md) |
| `spt/games/skyrimleafsway.hpp` | how the leaves of Skyrim's near trees sway: [lighting.md](lighting.md) |
| `spt/games/distantbillboards.hpp` | the `.lod` files, and billboards: [distant-trees.md](distant-trees.md) |

## A reference's rotation

```cpp
#include <spt/games/referencerotation.hpp>

ReferenceRotation makeReferenceRotation(const Vector3& anglesInRadians);
Vector3 turnFromTreeToWorld(const ReferenceRotation& rotation, const Vector3& vector);
Vector3 turnFromWorldToTree(const ReferenceRotation& rotation, const Vector3& vector);
```

Both games give a tree the full rotation of its reference. The turns are clockwise, first about *z*, then *y*, then *x*. Scale
and move the tree after that.

- **Sun and lamps** go into the tree's space with `turnFromWorldToTree`, because all of `lighting.md` counts there.
- **The camera's right and up vectors don't.** The games place the leaf cards with the world's vectors in the tree's space, so
  the cards of a turned tree don't face the camera. Their backs aren't drawn: a tree turned about the vertical has narrower
  leaves, and past 90° almost none. To have cards that do face the camera, turn these two vectors as well.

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
and all others show the same tree, even with another byte. Two records that name the same file have a
tree each. libspt keeps no trees, so this is the engine's to do: to match the games, store each `Tree` by
its record's form ID, not by file name or seed, and ignore the seed once the record has a tree.

`chooseRecordValues` gives the values of the record's CNAM that the games use: the corner bend
(1st float), the branch dimming (4th) and the leaf dimming (5th). An INI setting
(`fTreeForceCS`, `fTreeForceBranchDimming`, `fTreeForceLeafDimming`) goes first when it is
in range: 0 or more for the bend, 0 to 1 for the dimmings. A value that isn't in range is empty,
and the tree keeps what its file gives. The bud angles (2nd and 3rd float) are left out,
because nothing in the games reads them. The bend is for the engine's leaf shader.

`applyGameSetup` changes a `TreeFile` and its settings
the way both games do before growth: size times 10, their own LOD distances,
dynamic lighting, the texture flip setting and the leaf group count. Call it once per `TreeFile`: a
second call scales the size again. Set `GrowthSettings::mGame` first: the LOD distances go by it.

| `GameSetup` member | Default | From |
| -- | -- | -- |
| `mTreeSizeConversion` | 10 | game setting `fTreeSizeConversion` |
| `mLodMultiplier` | empty: 1.2 for Oblivion, 0.5 for Fallout 3 | INI setting `fLODMultTrees` |
| `mNearDistanceBase` | empty: 512 for Oblivion, 2048 for Fallout 3 | game setting `fTreeNearDistanceBase` |
| `mFarDistanceBase` | empty: 8192 for Oblivion, 16384 for Fallout 3 | game setting `fTreeFarDistanceBase` |
| `mBranchDimming`, `mLeafDimming` | empty | `chooseRecordValues`; ignored outside 0 to 1 |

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
`Tree::mLeafTextureCoordinatesByMapEntry` as growth gives it. `turnsLeafTextureOver`
says whether a file needs this, and `makeLeafMesh` does it.

## Leaf meshes

```cpp
#include <spt/games/leafmesh.hpp>

bool turnsLeafTextureOver(const TreeFile& file);
LeafMesh makeLeafMesh(
    const Tree& tree, std::size_t leafLod, bool turnTextureOver, const WindMatrixNumbers& matrices = {});
std::array<Vector2, 48> makeLeafShaderCorners(const Tree& tree);
```

`makeLeafMesh` gives a leaf LOD the way the games hand it to their leaf shader. Each
leaf has four vertices, all at its centre, and two triangles. The shader moves the
vertices to the card's corners. `LeafWindAndCorner` has what it needs for that:

| Member | Meaning |
| -- | -- |
| `mWindWeight` | the leaf's wind weight |
| `mWindMatrixTimes4` | four times the number of its wind matrix: the matrix's first shader register |
| `mCornerAndColour` | the whole part is the index into `makeLeafShaderCorners`; the rest is the leaf's green, by which the light is multiplied. Green 255 is 0.99 |
| `mSizeFactor` | how much larger the leaves of this LOD are |

`makeLeafShaderCorners` has the corners of the first 12 cards, without the size factor,
and zeros after the last card. A tree with more cards draws wrongly in the games. No
shipped tree has more, and an engine can take the corners from
`LeafLod::mCornersByMapEntry` instead.

*Drawing leaves* in [spt-in-play.md](../spec/spt-in-play.md) has the shader's steps. The
camera's right and up vectors are used in the tree's own space there, before the
reference's rotation.

## Wind over time

```cpp
#include <spt/games/winddriver.hpp>

void advanceWind(DrivenWind& wind, float speed, float seconds, const WindDriverSettings& settings, Game game);
WindMatrix makeWindMatrix(const SwayAngles& angles);
```

Keep one `DrivenWind` for the whole world, not one per tree. Call `advanceWind` once per
frame with the weather's wind speed, 0 indoors, and the frame's time in seconds. Then:

- `makeWindMatrix(wind.mAngles[i])` gives each of the four matrices, for `moveByWind` or
  a shader;
- `mRockAmount` and `mRustleAmount` say how far the leaves turn, and `mRockTime` and
  `mRustleTime` how far along they are. The shader's times are these, times the tree
  record's rock speed (CNAM, 7th float) and rustle speed (8th). Its angles are scaled by
  `TreeFile::mLeafRockScale` and `mLeafRustleScale`.

Call it in frames without wind too. The phases start again from 0 after such a frame, as
in the games.

The matrices turn positions in the tree's own space, before the reference's rotation,
scale and place. So a tree sways about its own origin, and a turned tree sways in a turned
direction.

`WindDriverSettings` has the game settings `fLeafRockTimeScale`, `fLeafRustleTimeScale`
and the four sway influences. Leave one empty for the value the game has in play. `Oblivion.esm`
overrides all six of its executable's, so an engine that reads game settings has to take them
from the data files, and not fall back to the executable's. The same goes for the LOD distances above.

## Physics shapes

```cpp
#include <spt/games/physicsshapes.hpp>

std::vector<PhysicsShape> makePhysicsShapes(
    const TreeFile& file, float scale, Game game, double physicsUnitsPerGameUnit = 1);
```

`scale` is the game setting `fTreeSizeConversion` (10) times the reference's
scale. The shapes come in game units, or in the physics engine's with another last
argument: `sHavokUnitsPerGameUnit` gives the games' own numbers. Use the file as it was
read: `applyGameSetup` leaves the collision objects as they are.

A `PhysicsShape` is a `std::variant`:

| Shape | Members |
| -- | -- |
| `PhysicsSphere` | centre and radius |
| `PhysicsCapsule` | the centres of its two half spheres, and the radius |
| `PhysicsBox` | centre, and half its size along each axis |

A file with several collision objects only keeps the spheres, as in the games, which join
them into one shape.

The games only do this with the INI setting `bTreeTops` on, and it is off by
default. Only 10 of the 149 shipped files have collision objects. What stops the
player by default is the trunk's collision, below.

## The trunk's collision

```cpp
#include <spt/games/trunkcollision.hpp>

TrunkCollision chooseTrunkCollision(const Trunk& trunk, float referenceScale, bool hasCollisionNif);
PhysicsCapsule makeTrunkCapsule(
    const Trunk& trunk, float referenceScale, Game game, double physicsUnitsPerGameUnit = 1);
std::string getCollisionNif(std::string_view treeFileName);
```

`trunk` is `Tree::mTrunk` of a tree grown after `applyGameSetup`, so at the size it has in
play. `referenceScale` is only the reference's own scale, without `fTreeSizeConversion`.
`chooseTrunkCollision` says what stops the player:

| `TrunkCollision` | When | Shape |
| -- | -- | -- |
| `None` | a bare height of 64 or less, without a NIF | the player walks through |
| `Capsule` | a higher one, without a NIF or at a scale other than 1 | `makeTrunkCapsule` |
| `UnscaledNif` | there is a NIF, and the tree is low or its scale is 1 | the collision body of the NIF's root, never scaled |

- `getCollisionNif` gives the NIF's path, relative to the `Data` folder. The engine checks
  whether that file exists. Oblivion's archives have 7 and the Shivering Isles' 10, all for low
  trees. Fallout 3's have none.
- Oblivion finds a loose NIF too. Fallout 3 only looks inside its archives, unless the INI setting
  `bInvalidateOlderFiles` (`[Archive]`) is on, and it is off by default.
- The capsule stands on the tree's origin along its own *z*, up to where the first branches may start. It doesn't
  follow a trunk that grows crooked. Branches and leaves stop nobody.
- When the reference leans, the capsule leans along, and so does the NIF's body.
- `referenceScale` is already in the capsule, so don't scale it again.
- The last argument is as for `makePhysicsShapes`.

An engine reads the collision NIF itself. The mesh is inside the `bhkMoppBvTreeShape` of the root's body, a
`bhkRigidBodyT`, and there are two kinds:

| NIFs | Shape | Its vertices are in |
| -- | -- | -- |
| Oblivion's 7 | `bhkNiTriStripsShape` | game units |
| the Shivering Isles' 10 | `bhkPackedNiTriStripsShape` | Havok units, 7 game units each |

The body's translation moves the mesh, and is in Havok units for both kinds. In all 17 files it is 34 game units up, so
without it the mesh stands too low. The bodies aren't rotated.
