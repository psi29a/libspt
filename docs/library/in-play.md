# Textures and physics shapes

How the games get from a tree file to textures and physics, from
[spt-in-play.md](../spec/spt-in-play.md).

## Textures

```cpp
#include <spt/textures.hpp>

std::optional<BranchTextures> getBranchTextures(const TreeFile& file, Game game);
std::string getLeafTexture(std::string_view treeRecordIcon);
std::string getBillboardTexture(std::string_view treeRecordModel);
```

Paths are relative to the game's `Data` folder, with backslashes and the case of
the names they were made from. The games' file names ignore case.

- `getBranchTextures` gives the branch texture and its normal map, or nothing
  when the file names no branch texture. Not every texture has a normal map, so
  the engine has to check that the file exists. The games differ: Oblivion cuts
  the name at its last underscore before adding `_n`.
- `getLeafTexture` takes the tree record's ICON. The whole tree uses this one
  texture; the leaf maps' own names (`LeafMap::mTexture`) aren't loaded.
- `getBillboardTexture` takes the tree record's MODL, which starts with a
  backslash.

When a tree's leaf maps don't all name the same texture, the games give corner
*k* of a leaf card the *v* of corner 3 − *k*. libspt leaves
`Tree::mLeafTextureCoordinatesByMapEntry` as growth gives it, so the engine does
this.

## Physics shapes

```cpp
#include <spt/physicsshapes.hpp>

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
