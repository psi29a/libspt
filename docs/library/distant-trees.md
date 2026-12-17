# Distant trees

## Fallout 3

`spt/distanttrees.hpp` reads the two files Fallout 3 draws trees beyond the
loaded cells from. They are described in
[fo3-distant-trees.md](../spec/fo3-distant-trees.md), along with their paths,
the atlas texture and the lighting.

```cpp
std::vector<Spt::DistantTreeType> readDistantTreeTypes(std::span<const std::byte> data);
std::vector<Spt::DistantTreeGroup> readDistantTreeBlock(std::span<const std::byte> data);
```

- `readDistantTreeTypes` reads `TreeTypes.lst`. A type has a width, a height and
  its rectangle on the atlas.
- `readDistantTreeBlock` reads a `.DTL` file. A group's `mType` is a position in
  the type list; skip a group whose type is past its end. A type can have more
  than one group.
- A `DistantTree` has a position, a rotation about the vertical axis in
  radians, a scale, and the form ID of its reference. Don't draw it while that
  reference is loaded.

Both ignore data after the last entry, as the game does, and throw `ReadError`
when the data ends early or a count can't be right.

### Geometry

```cpp
CrossedQuads makeCrossedQuads(const DistantTreeType& type);
CrossedQuads placeDistantTree(const CrossedQuads& quads, const DistantTree& tree);
```

`makeCrossedQuads` gives the eight vertices of a type: two upright quads that
cross on the vertical axis, standing on the origin. `sCrossedQuadsTriangles` has
the indices of their four triangles. `placeDistantTree` scales them, turns them
and moves them to the tree's place. To draw with instancing, upload a type's
quads once and do that step in the shader.

## Oblivion

Oblivion has no files for distant trees. It draws a flat picture of each tree:

```cpp
std::optional<OblivionBillboard> makeOblivionBillboard(const Vector2& treeRecordSize);
```

`treeRecordSize` is the tree record's BNAM. Small trees have no billboard and
aren't drawn in the distance. The corners go across (`mX`) and up (`mY`) from the
foot of the tree: bottom left, top left, top right, bottom right. Its texture is
`getBillboardTexture` ([in-play.md](in-play.md)).
