# Distant trees

This is all the games' own, not SpeedTree's: neither the files nor the drawing come
from a `.spt` file ([README.md](README.md), *Two parts*).

There are two ways to draw them, each with its own files:

| Technique | Header | Used by |
| -- | -- | -- |
| Crossed quads: two fixed, crossed pictures | `spt/games/distanttrees.hpp` | Fallout 3, Skyrim, Skyrim Special Edition |
| Billboards: one picture that turns with the camera | `spt/games/distantbillboards.hpp` | Oblivion |

## Crossed quads

Fallout 3's distant trees are static models, so none of them belongs to a grown
`.spt` tree.

`spt/games/distanttrees.hpp` reads the two files Fallout 3 draws trees beyond the
loaded cells from. They are described in
[fo3-distant-trees.md](../spec/fo3-distant-trees.md), along with their paths.
`getDistantTreeAtlas` gives the path of a worldspace's atlas texture.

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
  reference is loaded or disabled. The game gives such a tree scale 0. A tree whose
  reference comes and goes before the block's file is read stays hidden there,
  which is a fault. An engine that checks its loaded references when it reads a block needs none of
  the game's waiting lists.
- The highest byte of that form ID isn't a place in the load order. Compare it with
  what `getDistantTreeReference` makes of the reference's own form ID.

**Only load the blocks of level 8** (`<worldspace>.Level8.X<x>.Y<y>.DTL`), as the game
does. The shipped level 4 blocks have trees that are also in the level 8 ones, so
drawing both draws them twice. A level 8 block covers 32,768 × 32,768 units from the
corner in its name. `isDistantTreeBlockLoaded` says whether it has its trees for a viewer
and `fTreeLoadDistance`, and is false for every other level. Height doesn't count. With
`bUseDistantTrees` off the game stops loading and dropping blocks; that is for the engine to check. The game has
two more switches for its distant land as a whole. Both are always on in the unmodified game, and an engine needs neither.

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

### Texture and light

```cpp
std::string getDistantTreeAtlas(std::string_view worldspace);
Vector3 lightCrossedQuads(const SunLight& sun);
```

One atlas has all the trees of a worldspace. `getDistantTreeAtlas` takes the worldspace's
editor ID, and the case of its first letters matters.

`lightCrossedQuads` gives the one light for all distant trees, 0 to 1: multiply the
texture's colour by it. Only the sun's height counts. `SunLight::mTravelDirection` is the
way the light goes, from the sun to the ground.

### Alpha test

Keep a pixel when the texture's alpha, of 255, is greater than
`sCrossedQuadsKeepAlphaAbove` (128). Nothing is blended, and the texture
has no mipmap bias.

### Fog

`getDistantTreeFogAmount` gives the share of the fog colour in Fallout 3. The distance is the
length of the vertex's clip-space *x*, *y* and *z*, and `fogEnd` and `fogStart` must differ.

`shadeDistantTree` is the pixel shader's work: light times texture, then fog. In water, Fallout 3
reflects distant trees as flat shapes on all but its highest quality setting.
`shadeDistantTreeSilhouette` does that: it uses only the texture's alpha. Every other drawing mode of the
game uses `shadeDistantTree`, but for one that draws no distant trees. The engine picks by what it is drawing.

### Skyrim

Both editions of Skyrim have the same two files under other names
([skyrim-distant-trees.md](../spec/skyrim-distant-trees.md)): `<worldspace>.lst` and
`<worldspace>.4.<x>.<y>.btt`. `readDistantTreeTypes`, `readDistantTreeBlock`,
`makeCrossedQuads` and `placeDistantTree` work on them unchanged. What differs:

- Each worldspace has its own atlas: `getSkyrimDistantTreeAtlas`.
- The blocks are of level 4, so a `DistantTreeBlock` needs that as its `mLevel`.
  `isSkyrimDistantTreeBlockLoaded` tells which are drawn, with `fTreeLoadDistance` as the distance.
- A list without types isn't an error. Two worldspaces have one, and neither blocks nor an atlas.
- `mReference` counts plugins as the files' maker did: its highest byte is a position in the list
  of masters. Translate it before comparing it with a loaded reference.
- The 2011 edition keeps a pixel above the same alpha, `sCrossedQuadsKeepAlphaAbove`. The Special
  Edition's value isn't known, and its shader also keeps a pixel exactly at the value.

```cpp
#include <spt/games/skyrimdistanttrees.hpp>

std::string getSkyrimDistantTreeAtlas(std::string_view worldspace);
bool isSkyrimDistantTreeBlockLoaded(const DistantTreeBlock& block, const Vector2& viewer, float loadDistance);
Vector3 lightSkyrimDistantTrees(float sunDirectionZ, const Vector3& sunColour, const Vector3& ambientColour);
float getSkyrimFogAmount(float distance, const SkyrimFog& fog);
Vector3 shadeSkyrimDistantTree(const Vector3& textureColour, const Vector3& light, const SkyrimFog& fog,
    float fogAmount, float brightness);
```

One light is for all trees. `distance` is the length of the corner's clip-space *x*, *y* and *z*.
`shadeSkyrimDistantTree` is the pixel shader of the 2011 edition, there to test
a shader against; the Special Edition's gives the texture times the light, without fog.

### Fallout 4

Fallout 4 has no such files to read. Its two `.lst` files are empty. Its distant trees seem to
be in its `.bto` files, which are NIF meshes and belong with an engine's NIF reader
([later-games-tree-meshes.md](../spec/later-games-tree-meshes.md)). The same goes for the wind
and LOD data inside the tree meshes of all later games.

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
ignores the rotation. Skip a group whose record isn't a tree: the shipped files also
have 1,156 entries of static models, plants and activators. Data after the last group is ignored too. The function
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
  in, of any length. All cards face the same way: they turn with the
  camera's direction, not towards its position. For a camera that looks exactly straight
  up or down, *x* and *y* are 0 and the card has no width, so it isn't seen. Keep the
  last direction that wasn't 0 to show it.

### Light, fog and fade

```cpp
Vector3 lightBillboard(const BillboardTree& tree, const SunLight& sun);
float getBillboardFogAmount(float distance, float fogStart, float fogEnd);
FadeRange getBillboardFadeRange(
    const DistantGridSettings& settings = {}, const std::optional<FogRange>& fog = std::nullopt);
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
- `getBillboardFadeRange` gives the fade's start and length from the game's settings and
  the fog: 100,352 and 12,288 with the defaults and no fog.
- `getBillboardFade` is 1 up to `fadeStart` and reaches 0 `fadeLength`
  further on.
- `shadeBillboard` is the pixel shader's work: light times texture, then
  fog, then the alpha. It is there to test a shader against. A texel whose alpha,
  of 1, isn't greater than `sBillboardKeepsAlphaAbove` (0.45) gets alpha
  0, the others get the fade. The shaders for older cards give the others alpha 1
  until the fade is 0.

### What the engine does

- Blend the result by its alpha (source alpha, one minus source alpha), and leave out pixels of
  alpha 0. On cards of shader model 1 the game only leaves them out and doesn't blend.
- Give the texture a mipmap bias of `sBillboardMipmapBias` (−0.75, `fLODTreeMipMapLODBias`).
- Show and hide billboards by whole cells, where `showsBillboards` says so. With the
  default settings that is from 3 to 17 cells from the centre cell, along *x* or *y*,
  whichever is more. Nearer cells have the grown trees, and nothing fades from one to
  the other.
- In a worldspace with a parent, such as a walled city, use the parent's files, and pass
  `worldspaceHasParent` as true: cities have a shorter range.

[spt-in-play.md](../spec/spt-in-play.md) has the settings behind these numbers.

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

    const Spt::FadeRange fade = Spt::getBillboardFadeRange();
    DrawnBillboard drawn;
    for (std::size_t i = 0; i < drawn.mPositions.size(); ++i)
        drawn.mPositions[i] = Spt::placeBillboardCorner(billboard->mCorners[i], tree, viewDirection);
    drawn.mTextureCoordinates = billboard->mTextureCoordinates;
    drawn.mLight = Spt::lightBillboard(tree, sun);
    drawn.mFade = Spt::getBillboardFade(tree.mPosition, camera, fade.mStart, fade.mLength);
    return drawn;
}
```

### The billboard a grown tree becomes

```cpp
Billboard makeLastLodBillboard(float treeRecordHeight);
Vector3 turnLastLodBillboardCorner(const Vector2& corner, const Vector3& camera);
inline constexpr Vector3 sLastLodBillboardNormal;
Vector3 lightLastLodBillboard(const Vector3& unitNormalInWorld, const SunLight& sun);
```

In both games a grown tree that is far away, but still in the loaded land, becomes a billboard. `LodChoice::mBillboard`
says when ([growing.md](growing.md), *Choosing LODs*), and has the alpha test. It has the texture and the shape of the distant
billboard, with BNAM's second number as its side, but **every tree has one**, small trees too.

- It fades in while the last leaf LOD fades out, and the branches are still drawn then. Draw each with its own alpha test.
- It turns about the tree's own up axis toward the camera's **position**, not against the way the camera looks, as distant
  billboards do. Pass `turnLastLodBillboardCorner` the camera's place in the tree's space: camera minus tree, through
  `turnFromWorldToTree` ([games.md](games.md)). Scale, turn and move the result like the tree's other
  points. So the billboard leans with a leaning tree, and a turn about the up axis makes no difference.
- Its picture is mirrored, like a distant billboard's. The texture coordinates already do that.
- Its normal, `sLastLodBillboardNormal`, points up the tree and not at the camera. Turn it with the tree too.
- Light it with `lightLastLodBillboard`, not with `lightBillboard`. The sun lights it like flat ground, the same from every
  side, at 0.85 of its strength. Multiply the texture by the result. Without high dynamic range, limit it to 1 first.
- The games drop the 0.85 when a nearby lamp reaches the billboard: it then gets the whole sun and the lamp's light, like
  any object. That is rare so far away, so an engine can always use 0.85.
- With the shipped trees the oracles have, it starts to appear at 4500 to 7700 units in Oblivion and at 5050 to 6300 in
  Fallout 3.
- It is as large as the record says, not as the grown tree, so the tree can change its size there.

### The stand-in

While a tree that is visible when distant still loads, Oblivion shows its
billboard in its place. It has the reference's rotation
and doesn't turn with the camera. Light it with `lightLastLodBillboard` too, but with the normal (0, 1, 0), turned with
the tree: the card faces sideways. Its alpha test is another
one: keep alpha, of 255, greater than `sStandInBillboardKeepsAlphaAbove`
(84), and blend nothing. Its mipmap bias is `sStandInBillboardMipmapBias` (−0.25), and only while no
nearby lamp lights it: with one or more the game draws it in other passes, which have no bias.

When to show it depends on how the engine loads trees, so libspt has no function for it. The game makes one when it
starts to load a tree, if the reference has the "visible when distant" flag, shows nothing yet, and no
loading screen is up. It takes the stand-in away in the same step in which it puts the grown tree in place.
If the reference had lost its flag by then, the game would keep the stand-in, not draw the grown tree and load it again, but nothing found
in the game takes the flag away. An engine can always remove the stand-in.
