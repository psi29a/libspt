# Growing a tree

```cpp
#include <spt/growtree.hpp>

Spt::Tree growTree(const Spt::TreeFile& file, const Spt::GrowthSettings& settings = {});
```

The result owns all its data and keeps no reference to `file`. How growth works
is described in [spt-growth.md](../spec/spt-growth.md).

## `GrowthSettings`

| Member | Default | Meaning |
| -- | -- | -- |
| `mGame` | `Oblivion` | which game's build of SpeedTree's runtime to match, in arithmetic and random numbers |
| `mSeed` | `sFileSeed` | a seed, `sFileSeed` (1) for the file's own, or `sPickSeed` (0) for one from the clock |
| `mLeafGroupCount` | 3 | how many groups leaves are spread over |
| `mBranchDimming` | 0 | 0 to 1: how much darker branches get toward their base |
| `mFlipTextures` | false | negates the second texture coordinate of the branches and the fronds, of leaf maps with a quad in `CompositeMap::mLeafQuads`, and of the self-shadow map. The games turn it on |
| `mStaticLights` | none | the lights for static leaf lighting; the games don't use it |
| `mLimits` | below | growth stops with an error past these |

The limits protect against damaged files:

| `GrowthLimits` | Default | Most in a shipped tree | Meaning |
| -- | -- | -- | -- |
| `mVertices` | 1 000 000 | 56 355 | vertices of the branches; also, each on its own, the vertices of the fronds, their cross-sections and the grid of each frond LOD |
| `mLeaves` | 50 000 | 1 759 | leaves that found room |
| `mTriedLeaves` | 200 000 | 37 387 | all leaves tried, also those without room |

A tree can have at most 32 LODs of each kind.

The tree comes out as the file describes it. What the games change before they
grow it is in [games.md](games.md).

## Errors

`growTree` throws `GrowthError` when the games can't grow the tree either, naming the tag
where it can, and when the tree passes the limits. Every shipped file grows. The cases, all in
*Files no game ships* in [spt-format.md](../spec/spt-format.md):

- fewer than two levels, or a negative number of segments around a branch;
- a level that grows branches without 6000, 6003 or 6017. The other curves read as 0
  when they are missing;
- seed −1 in the file;
- no branch LODs, or no frond LODs with fronds on. No leaf LODs is fine;
- a frond type other than 0 and 1, a negative number of blades or points, and an extrusion
  with fewer than 1 row or 0 columns;
- −1 frond columns (14008), which the games never finish;
- a child branch whose place is drawn with one of the generator's 62 rare numbers, which are far outside 0 to 1;
- a leaf card of a 7000 block that names a leaf map the file doesn't have, itself or by
  a group that is too large.

libspt also refuses a curve with a single point, as the games then grow a tree whose vertices aren't numbers. It does
grow some trees that Oblivion can't: fronds with an extrusion and 13006 = 1, and a tree that is too large for the 16 bits
that the game counts in ([tree-bridge.md](../spec/tree-bridge.md), *Trees that are too large*).

These grow a tree, but not a whole one: a branch level without segments along it has no
branches; one with fewer than 2 segments around has vertices but no triangles; without leaf
maps there are no leaves; and with `mSize` 0 or less, leaves take their size
from `LeafMap::mSizeInTreeWithoutSize`.

## `Tree`

| Member | Meaning |
| -- | -- |
| `mSeed`, `mSize` | the seed used, also when it was picked, and the size drawn |
| `mBranches`, `mFronds` | `Geometry`, below. No shipped tree has fronds |
| `mLeafLods` | the leaves of each leaf LOD |
| `mLeafTextureCoordinatesByMapEntry` | four corners for each map entry |
| `mLeafGroupCount`, `mLeafGroupWindPhases` | the group count used, and a phase per group |
| `mLeavesAreStaticallyLit` | whether leaf colours include light; then don't light them again |
| `mBounds` | a box around everything, and the games' radius |
| `mTrunk` | `mBareHeight`, the length along the trunk up to where its first branches may start, and `mThickness` at its foot. Without segments along the trunk, `mThickness` is 0 but `mBareHeight` can still be above 0 |
| `mWind` | the wind settings the tree starts with |

### `Geometry`

All arrays have one value per vertex, except `mSelfShadowCoordinates`, which is
empty when the file has no self-shadow block.

| Member | Meaning |
| -- | -- |
| `mPositions`, `mNormals`, `mBinormals`, `mTangents` | *z* is up, and the trunk starts at the origin |
| `mTextureCoordinates` | on the branch texture |
| `mSelfShadowCoordinates` | on the self-shadow texture, mapped into `CompositeMap::mSelfShadowQuad` when there is one |
| `mColours` | red, green, blue, 255; white without branch dimming |
| `mWindWeights` | 0: wind doesn't move the vertex; 1: it moves it fully |
| `mWindMatrixInputs` | pass to `getWindMatrix` |
| `mLodStrips` | a triangle strip for each LOD, the most detailed first |

Strips of several branches are joined with degenerate triangles. A normal,
tangent or binormal can be NaN where a branch has radius 0; the games draw
such a normal as (0, 0, 1). They don't check the other two, and no shipped tree has one that is NaN,
so replace those with any vector you like.

### Leaves

A `Leaf` is a card that faces the camera, placed at `mCentre`.

- `mMapEntry` picks its look. Every leaf map gives two entries: map *m* is
  entries 2*m* and 2*m* + 1, the second one mirrored.
- The card's corners are in `LeafLod::mCornersByMapEntry`, as distances to the
  right (`mX`) and up (`mY`) from the centre. They already include the LOD's
  `mSizeFactor`.
- The texture coordinates are in `Tree::mLeafTextureCoordinatesByMapEntry`, in
  the same corner order, at `mTextureMapEntry`. That is the same as `mMapEntry`, except for a leaf card
  of the file whose group is too large. No shipped file has one.
- Each leaf map with a quad in `CompositeMap::mLeafQuads` uses it, the others show the whole
  texture. Quads without a map are ignored.
- `mNormal` and `mColour` are for lighting. The games hand out `mNormal` as the
  tangent too, and NaNs as the binormal.
- `getLeafCard` gives the card number the games' shaders use.

## Choosing LODs

`spt/lodchoice.hpp`:

- `getLodLevel` gives the tree's level from its distance to the camera: 1 up to
  the near distance, 0 from the far distance. It is the same for both games. When the
  two distances are equal, the level is NaN exactly at that distance.
- `chooseLods` says what to draw at a level. A part without a value isn't
  drawn. `mLeaves` has two entries while one LOD fades into the next, and never more.
  `chooseLods` takes no memory from the heap, so it can run for every tree in each frame.
  `countsBillboard` adds a billboard after the last leaf LOD, as both games do. `mBillboard` then has its alpha test:
  first while the last leaf LOD fades out, and further away with nothing else drawn. Both games draw a picture of
  their own there ([distant-trees.md](distant-trees.md), *The billboard a grown tree becomes*).
- Like the games, `chooseLods` goes by the file alone, so `mFronds` can name a
  LOD of a tree that grew no fronds. Check that `Tree::mFronds` has vertices
  before using it.
- It throws `GrowthError` for a level outside 0 to 1, NaN included. When the near and far
  distance are equal, the level isn't a number at exactly that distance.
- A strange fade width, exponent or offset is no error: it gives the alpha test the games
  get, which can be infinite or not a number. Every shipped file's fade is fine.

Draw leaves and fronds with their `mAlphaTest`, from 0 to 255: keep a pixel when its alpha is
greater than that, and blend nothing. **Branches have no alpha test**: draw every pixel of them. `isVisible`
is false at 255, where the games draw nothing, also for branches. It is 84 normally, which is a setting of the games, and rises as a LOD fades out,
so two leaf LODs that fade into each other are both drawn with alpha tests only.

## SpeedTree's own billboards

`spt/billboards.hpp`. SpeedTree can draw a tree far away as a picture, from the quads in
`CompositeMap::mBillboardQuads`. Neither game does, they have billboards of their own
([distant-trees.md](distant-trees.md)), so this is for an engine that wants them.

```cpp
BillboardChoice chooseBillboards(const TreeFile& file, const Bounds& bounds, float lodLevel,
    const Vector3& oppositeOfView, const BillboardViews& views, Game game);
```

- `bounds` is `Tree::mBounds`, and `lodLevel` is from `getLodLevel`. Use it with `chooseLods` and
  `countsBillboard` on: the billboards then fade in as the last leaf LOD fades out. While the tree is
  too near, there are none.
- `oppositeOfView` has length 1 and points against the way the camera looks, so its *z* is positive for a
  camera above the tree.
- `mFacingCamera` turns around the trunk to face the camera. With `BillboardViews::mCount` pictures around
  the tree there are two, which fade into each other, or one with `mShowsNearestOnly`. The first and the last picture
  look the same way, so *n* pictures are 360° / (*n* − 1) apart.
- `mFlat` is for a view from above, in files that have one (`mHasFlatBillboard`). It fades in from 30° to
  60° above the horizon.
- `mQuad` says which quad to use. **Check that it is there**: a file can have fewer, and nothing in it says how many
  views it has. The first corner most likely goes with the quad's first pair, but no game shows it.
- `mAlphaTest` works as in `DrawnLod`. The flat one's isn't a number when *z* is above 1, even by a
  rounding error, so limit it to 1.

A `lodLevel` outside 0 to 1, or a direction that isn't a number, throws `GrowthError`.

## Wind

`spt/wind.hpp`. The games compute wind on the GPU with their own matrices:
*P* + (*M* · *P* − *P*) · weight for every branch vertex and leaf.

- `getWindMatrix(input, first, count)` gives a vertex's or leaf's matrix out
  of `count` matrices. The games use four, from 0, and `advanceWind`
  ([games.md](games.md)) gives them for each frame.
- `moveByWind` does the same on the CPU. The matrix has the translation in its
  last four floats.
- `makeWindState` and `setWindStrength` keep a tree's wind strength and
  rates. A change of strength keeps the phase continuous, and a negative
  strength changes nothing.
