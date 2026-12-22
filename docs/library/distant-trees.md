# Distant trees

This is all the games' own, not SpeedTree's: neither the files nor the drawing come
from a `.spt` file ([README.md](README.md), *Two parts*).

There are two ways to draw them, each with its own files:

| Technique | Header | Used by |
| -- | -- | -- |
| Crossed quads: two fixed, crossed pictures | `spt/games/distanttrees.hpp` | Fallout 3 |
| Billboards: one picture that turns with the camera | `spt/games/distantbillboards.hpp` | Oblivion |

## Crossed quads

`spt/games/distanttrees.hpp` reads the two files Fallout 3 draws trees beyond the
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

### Alpha test

Keep a pixel when the texture's alpha, of 255, is greater than
`sCrossedQuadsKeepAlphaAbove` (128). Nothing is blended, and the texture
has no mipmap bias.

## Billboards

Oblivion draws a flat picture of each tree, a billboard.
`spt/games/distantbillboards.hpp` has what an engine needs for it, from *Distant
billboards* in [spt-in-play.md](../spec/spt-in-play.md).

### The placed trees

```cpp
std::vector<Spt::BillboardTreeGroup> readBillboardTrees(std::span<const std::byte> data);
```

This reads a `DistantLOD\<worldspace>_<x>_<y>.lod` file, which has the trees of
one cell. A group's `mTreeRecord` is the form ID of the tree record, and each of
its trees has a position, a rotation and a scale in percent. The billboard
ignores the rotation. Data after the last group is ignored too. The function
throws `ReadError` when the data ends early or a count can't be right.

**Keep the position and the scale exactly as they are in the file.** Their
fractions carry the tree's light. Take the light before you move a tree to other
coordinates or turn its scale into a factor.

### The card

```cpp
std::optional<Billboard> makeBillboard(const Vector2& treeRecordSize);
Vector3 placeBillboardCorner(
    const Vector2& corner, const BillboardTree& tree, const Vector2& horizontalViewDirection);
```

- `makeBillboard` takes the tree record's BNAM. Small trees have no
  billboard and aren't drawn in the distance. The corners go across (`mX`) and up
  (`mY`) from the foot of the tree: bottom left, top left, top right, bottom
  right. The texture is `getBillboardTexture` ([games.md](games.md)).
- `placeBillboardCorner` gives a corner's place in the world.
  `horizontalViewDirection` is the *x* and *y* of the direction the camera looks
  in, of any length but 0. All cards face the same way: they turn with the
  camera's direction, not towards its position. For a camera that looks straight
  up or down, keep the last direction that wasn't; the specification doesn't say
  what the game does.

### Light, fog and fade

```cpp
Vector3 lightBillboard(const BillboardTree& tree, const SunLight& sun);
float getBillboardFogAmount(float distance, float fogStart, float fogEnd);
float getBillboardFade(const Vector3& treePosition, const Vector3& camera, float fadeStart, float fadeLength);
ColourWithAlpha shadeBillboard(
    const ColourWithAlpha& texel, const Vector3& light, const Vector3& fogColour, float fogAmount, float fade);
```

- `lightBillboard` gives one light for the whole tree, which doesn't
  depend on the camera. `SunLight::mTravelDirection` is the way the light goes,
  from the sun to the ground, of any length but 0. The result isn't clamped, so
  it can be negative or above 1. It only changes with the sun, so it can be
  computed once per tree and stored with the instance.
- `getBillboardFogAmount` goes from 0 at `fogStart` to 1 at `fogEnd`,
  which must differ. The distance is the length of the vertex's clip-space *x*,
  *y* and *z*. Use 0 without fog.
- `getBillboardFade` is 1 up to `fadeStart` and reaches 0 `fadeLength`
  further on.
- `shadeBillboard` is the pixel shader's work: light times texture, then
  fog, then the alpha. It is there to test a shader against. A texel whose alpha,
  of 1, isn't greater than `sBillboardKeepsAlphaAbove` (0.45) gets alpha
  0, the others get the fade. The shaders for older cards give the others alpha 1
  until the fade is 0.

These are in the specification, but not confirmed there, so the library leaves
them to you:

- the result is blended by its alpha, without drawing pixels of alpha 0;
- the fade starts at 100,352 and is 12,288 long with the default settings;
- trees show up to 17 cells from the centre with the default settings;
- the texture has a mipmap bias of −0.75 (`fLODTreeMipMapLODBias`).

### Example

`tests/test_example.cpp` builds and runs this.

```cpp
struct DrawnBillboard
{
    std::array<Spt::Vector3, 4> mPositions;
    Spt::Quad mTextureCoordinates;
    Spt::Vector3 mLight;
    float mFade = 0;
};

std::optional<DrawnBillboard> makeBillboard(const Spt::Vector2& treeRecordSize,
    const Spt::BillboardTree& tree, const Spt::Vector3& camera, const Spt::Vector2& viewDirection,
    const Spt::SunLight& sun)
{
    const std::optional<Spt::Billboard> billboard = Spt::makeBillboard(treeRecordSize);
    if (!billboard.has_value())
        return std::nullopt;

    constexpr float fadeStart = 100352;
    constexpr float fadeLength = 12288;
    DrawnBillboard drawn;
    for (std::size_t i = 0; i < drawn.mPositions.size(); ++i)
        drawn.mPositions[i] = Spt::placeBillboardCorner(billboard->mCorners[i], tree, viewDirection);
    drawn.mTextureCoordinates = billboard->mTextureCoordinates;
    drawn.mLight = Spt::lightBillboard(tree, sun);
    drawn.mFade = Spt::getBillboardFade(tree.mPosition, camera, fadeStart, fadeLength);
    return drawn;
}
```

### The stand-in

While a tree that is visible when distant still loads, Oblivion shows its
billboard in its place, lit like an ordinary object. Its alpha test is another
one: keep alpha, of 255, greater than `sStandInBillboardKeepsAlphaAbove`
(84), and blend nothing.
