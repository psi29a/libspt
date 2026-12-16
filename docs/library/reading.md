# Reading a `.spt` file

`spt/readtree.hpp` turns the bytes of a `.spt` file into a `TreeFile`
(`spt/treefile.hpp`). The format is described in
[spt-format.md](../spec/spt-format.md).

So far libspt reads the version and the header: the tree properties with their
levels, the leaf data with its leaf maps, and the general wind. The blocks
after the header aren't read yet.

## `readTree`

```cpp
Spt::TreeFile readTree(std::span<const std::byte> data);
```

- `data` is the whole file. Finding and loading it, from a folder or a game
  archive, is the engine's job.
- The result owns everything it holds, so `data` can be freed afterwards.
- There is no global state: files can be read on several threads at once.
- The result is the same for every game. Nothing is scaled or replaced by the
  values the games set before growth.

```cpp
try
{
    const Spt::TreeFile tree = Spt::readTree(bytes);
    if (tree.mProperties.has_value() && tree.mProperties->mSize.has_value())
        useSize(*tree.mProperties->mSize);
}
catch (const Spt::ReadError& error)
{
    log(error.what());
}
```

## Errors

`readTree` throws `ReadError`, a `std::runtime_error`, when the data isn't a
`__IdvSpt_02_` file, has an unknown tag in the header or ends too early. It
never reads past the end of the data, and checks every length and count
against the bytes that are left before it allocates memory for them.

- `what()` is a message for a log.
- `getOffset()` is the byte the problem was found at.
- `getBlockTag()` is the tag of the innermost block or list being read, and
  empty outside of one.

The specification doesn't yet say what the games do in these cases, and
libspt reports an error for each:

- a tag that appears twice in one block, or a header block that appears twice;
- a level or leaf map without fields, or a header without blocks;
- a negative number of levels, leaf maps or curve points;
- a curve whose text ends before all its numbers, or with a number out of
  range.

## What a `TreeFile` holds

An empty `std::optional` means the file doesn't have that block or field.
Leaf maps are different: the format gives their fields defaults, so those
are filled in. The fields the format marks as not used by the games, 5002,
and the *z* of 4004, 4005 and 5004 are skipped.

`mBytesRead` is where reading stopped: the end of the header.

Texture names are the file's bytes,
usually a full path on the author's computer, in no known encoding.

### `TreeProperties`

| Member | Tag | Meaning |
| -- | -- | -- |
| `mBranchTexture` | 2000 | branch texture file name |
| `mFarLodDistance`, `mNearLodDistance` | 2001, 2003 | LOD distances; the games replace both |
| `mSeed` | 2005 | 0: pick a seed, 1: keep the one in use, else the seed |
| `mSize`, `mSizeVariance` | 2006, 2007 | the size is drawn from `mSize` ± `mSizeVariance` |
| `mLevels` | 1014 | the trunk first, the leaves last |

### `Level`

| Member | Tag | Meaning |
| -- | -- | -- |
| `mDisturbanceCurve` | 6000 | random turns along the branch |
| `mGravityCurve`, `mGravityProfileCurve` | 6001, 6017 | bend toward straight down, and its profile along the branch |
| `mFlexibilityCurve`, `mFlexibilityProfileCurve` | 6002, 6003 | wind weight, and its profile along the branch |
| `mLengthCurve` | 6004 | length, times the size |
| `mRadiusCurve`, `mRadiusProfileCurve` | 6005, 6006 | radius, times the size, and its profile along the branch |
| `mStartAngleCurve` | 6007 | angle from the parent, in degrees |
| `mSegmentsAround`, `mSegmentsAlong` | 6008, 6009 | segments of the branch |
| `mFirstChildPosition`, `mLastChildPosition` | 6010, 6011 | where children grow, 0 to 1 along the branch |
| `mChildrenPerLength` | 6012 | children per length, divided by the size |
| `mTilingAround`, `mTilingAlong` | 6013, 6014 | texture tiling |
| `mTilingAroundIsAbsolute`, `mTilingAlongIsAbsolute` | 6015, 6016 | the tiling isn't relative to the branch's radius or length |

### `LeafData`

| Member | Tag | Meaning |
| -- | -- | -- |
| `mBlossomStart` | 3000 | leaves past it may be blossoms |
| `mOrientationLevelsUp` | 3001 | how many levels up a leaf's orientation looks; 0 also makes the blossom test use the branch's position |
| `mBlossomShare` | 3002 | share of those leaves that are blossoms |
| `mCollisionReach` | 3007 | share of the leaf's larger size |
| `mCollisionTest` | 3008 | 0: none, 1: the same branch's leaves, 2: all leaves |
| `mShadeByDepth`, `mShadingAmount` | 3009, 3010 | the darkest shade is 1 − `mShadingAmount` |
| `mMaps` | 1009 | leaf maps, in file order |

### `LeafMap`

| Member | Tag | Default | Meaning |
| -- | -- | -- | -- |
| `mIsBlossom` | 4000 | false | a blossom, not a leaf |
| `mColour`, `mColourVariance` | 4001, 4002 | 0.8 each, 0.2 | colour before shading |
| `mTexture` | 4003 | empty | texture file name |
| `mOrigin` | 4004 | 0.5, 1 | the card's origin, as shares of its width and height |
| `mSize` | 4005 | 0.12, 0.12 | size, as a share of `TreeProperties::mSize` |

### `Curve`

A curve as the file describes it, not yet evaluated.

| Member | Meaning |
| -- | -- |
| `mMinimum`, `mMaximum` | the range the curve's *y* from 0 to 1 is scaled to |
| `mVariance` | how far a random draw may move a reading |
| `mPoints` | the points, in file order |

A `CurvePoint` has an `mPosition`, an `mDirection` of any length, and an
`mDirectionLength`, the length the direction is given when the curve is
evaluated.

A text that doesn't start with `BezierSpline`, or has no `{`, isn't an error
for the reader: the curve has no points. Such a curve can't be evaluated.

### `GeneralWind`

| Member | Tag | Meaning |
| -- | -- | -- |
| `mSettings` | 5004 | wind settings *x* and *y* |
| `mStrength` | 5005 | wind strength the tree starts with |
