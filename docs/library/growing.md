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
| `mGame` | `Oblivion` | whose arithmetic and random generator to use |
| `mSeed` | `sFileSeed` | a seed, `sFileSeed` (1) for the file's own, or `sPickSeed` (0) for one from the clock |
| `mLeafGroupCount` | 3 | how many groups leaves are spread over |
| `mBranchDimming` | 0 | 0 to 1: how much darker branches get toward their base |
| `mStaticLights` | none | the lights for static leaf lighting; the games don't use it |
| `mLimits` | below | growth stops with an error past these |

The limits protect against damaged files:

| `GrowthLimits` | Default | Most in a shipped tree | Meaning |
| -- | -- | -- | -- |
| `mVertices` | 1 000 000 | 56 355 | vertices of the branches; also, each on its own, the vertices of the fronds, their cross-sections and the grid of each frond LOD |
| `mLeaves` | 50 000 | 1 759 | leaves that found room |
| `mTriedLeaves` | 200 000 | 37 387 | all leaves tried, also those without room |

A tree can have at most 32 LODs of each kind.

## As the games do it

`applyGameSetup` (`spt/gamesetup.hpp`) changes a `TreeFile` and its settings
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

## Errors

`growTree` throws `GrowthError` when the file lacks a value that growth needs,
naming its tag, when a value makes no sense, or when the tree passes the
limits. The specification doesn't say what the games do without such a value,
so libspt doesn't make one up. Every shipped file has all of them.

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
| `mWind` | the wind settings the tree starts with |

### `Geometry`

All arrays have one value per vertex, except `mSelfShadowCoordinates`, which is
empty when the file has no self-shadow axes.

| Member | Meaning |
| -- | -- |
| `mPositions`, `mNormals`, `mBinormals`, `mTangents` | *z* is up, and the trunk starts at the origin |
| `mTextureCoordinates` | on the branch texture |
| `mSelfShadowCoordinates` | on the self-shadow texture. When a composite map has a rectangle for it, the games also map them into that; libspt doesn't, as the specification doesn't say where the rectangle is stored |
| `mColours` | red, green, blue, 255; white without branch dimming |
| `mWindWeights` | 0: wind doesn't move the vertex; 1: it moves it fully |
| `mWindMatrixInputs` | pass to `getWindMatrix` |
| `mLodStrips` | a triangle strip for each LOD, the most detailed first |

Strips of several branches are joined with degenerate triangles. A normal,
tangent or binormal can be NaN where a branch has radius 0; the games draw
such a normal as (0, 0, 1).

### Leaves

A `Leaf` is a card that faces the camera, placed at `mCentre`.

- `mMapEntry` picks its look. Every leaf map gives two entries: map *m* is
  entries 2*m* and 2*m* + 1, the second one mirrored.
- The card's corners are in `LeafLod::mCornersByMapEntry`, as distances to the
  right (`mX`) and up (`mY`) from the centre. They already include the LOD's
  `mSizeFactor`.
- The texture coordinates are in `Tree::mLeafTextureCoordinatesByMapEntry`, in
  the same corner order.
- `mNormal` and `mColour` are for lighting. The games hand out `mNormal` as the
  tangent too, and NaNs as the binormal.
- `getLeafCard` gives the card number the games' shaders use.

## Choosing LODs

`spt/lodchoice.hpp`:

- `getLodLevel` gives the tree's level from its distance to the camera: 1 up to
  the near distance, 0 from the far distance.
- `chooseLods` says what to draw at a level. A part without a value isn't
  drawn. `mLeaves` has two entries while one LOD fades into the next.
  `countsBillboard` adds a billboard after the last leaf LOD, as both games do:
  when it is reached, nothing else is drawn.
- Like the games, `chooseLods` goes by the file alone, so `mFronds` can name a
  LOD of a tree that grew no fronds. Check that `Tree::mFronds` has vertices
  before using it.
- It throws `GrowthError` for a fade width, exponent or offset that gives no
  usable alpha-test value.

Draw each part with its `mAlphaTest`, from 0 to 255. It is 84 normally, and
rises as a LOD fades out.

## Wind

`spt/wind.hpp`. The games compute wind on the GPU with their own matrices:
*P* + (*M* · *P* − *P*) · weight for every branch vertex and leaf.

- `getWindMatrix(input, first, count)` gives a vertex's or leaf's matrix out
  of `count` matrices. The games use four.
- `moveByWind` does the same on the CPU. The matrix has the translation in its
  last four floats.
- `makeWindState` and `setWindStrength` keep a tree's wind strength and
  rates. A change of strength keeps the phase continuous, and a negative
  strength changes nothing.
