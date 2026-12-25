# Reading a `.spt` file

`spt/readtree.hpp` turns the bytes of a `.spt` file into a `TreeFile`
(`spt/treefile.hpp`). The format is described in
[spt-format.md](../spec/spt-format.md).

## `readTree`

```cpp
Spt::TreeFile readTree(std::span<const std::byte> data, const Spt::ReadSettings& settings = {});
```

- `data` is the whole file. Finding and loading it, from a folder or a game
  archive, is the engine's job.
- The result owns everything it holds, so `data` can be freed afterwards.
- `settings.mFlipTextures` negates the second texture coordinate of
  `CompositeMap::mBillboardQuads`, as both games do. It's off by default, and only matters to
  an engine that draws those billboards.
- There is no global state: files can be read on several threads at once.
- The result is the same for every game. Nothing is scaled or replaced by the
  values the games set before growth.

```cpp
std::optional<Spt::TreeFile> readOrLog(std::span<const std::byte> bytes, std::string& log)
{
    try
    {
        return Spt::readTree(bytes);
    }
    catch (const Spt::ReadError& error)
    {
        log = error.what();
        return std::nullopt;
    }
}
```

`tests/test_example.cpp` builds and runs this example.

## Errors

`readTree` throws `ReadError`, a `std::runtime_error`, when the data isn't a
`__IdvSpt_02_` file, has an unknown tag in the header or
inside a block, or ends inside one. It
never reads past the end of the data, and checks every length and count
against the bytes that are left before it allocates memory for them.

- `what()` is a message for a log.
- `getOffset()` is the byte the problem was found at.
- `getBlockTag()` is the tag of the innermost block or list being read, and
  empty outside of one.

Mods may bring files that no game ships. libspt takes what both games take, and
reports an error where a game does, or where it reads memory that isn't the
file's (*Files no game ships* in [spt-format.md](../spec/spt-format.md)):

- A field or a whole block may come twice: the later value counts. Fields the later
  block leaves out keep the earlier one's value. A 7000 block counts only straight after the
  header; anywhere else it ends the reading like an unknown tag.
- A block, level, leaf map, leaf LOD's card or frond texture with no fields at all is an
  error, and so is a header without blocks. A leaf LOD may have no cards, and a 7000 block
  no LODs.
- A negative number of levels or frond textures means none. A negative number of leaf maps
  or leaf LODs is an error.
- 15000 and 16000 need an entry for each level, so none in a tree without levels.
- A curve needs at least one point. When its text ends with `}`, numbers missing from the
  last points are 0. A text without the `}` that ends early is an error: the games
  read on into other memory. A number too large for a float is infinite.
- A file that ends inside a value is an error, even in the last one, where the games
  take the missing bytes from memory.

## What a `TreeFile` holds

Every member starts with the value the games start it with, so a file that leaves a field or a
whole block out gives a tree all the same. Two things have no starting value and are
`std::optional`s: the curves of a `Level`, and the blocks `mLeafLods` and `mSelfShadow`. The
fields that have no effect in the games are skipped: 5002, and the *z* of 4004, 4005 and 5004,
among others.

`mBytesRead` is where reading stopped. An unknown tag after the header isn't an
error: like the games, libspt stops there and keeps what it read. Then
`mBytesRead` is that tag's offset, and less than the size of the data.

Texture names are the file's bytes,
usually a full path on the author's computer, in no known encoding.

### `TreeProperties`

| Member | Tag | Meaning |
| -- | -- | -- |
| `mBranchTexture` | 2000 | branch texture file name |
| `mFarLodDistance`, `mNearLodDistance` | 2001, 2003 | LOD distances; the games replace both |
| `mSeed` | 2005 | 0: pick a seed, 1: keep the one a tree starts with, 1200, else the seed |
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
| `mSizeInTreeWithoutSize` | 4006 | 10, 10 | the card's size when the tree's size is 0 or less |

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

A curve with a single point can be read but not used: its table has no numbers, and
`growTree` refuses it.

### `GeneralWind`

| Member | Tag | Meaning |
| -- | -- | -- |
| `mSettings` | 5004 | wind settings *x* and *y* |
| `mStrength` | 5005 | wind strength the tree starts with |

### Blocks after the header

| Member | Block | Without it |
| -- | -- | -- |
| `mLeafLods` | 7000 | empty; with it, no leaves are grown |
| `mLeafLighting` | 8000 | dynamic lighting |
| `mLod` | 9000 | 6 branch LODs and 4 leaf LODs |
| `mCompositeMap` | 10000, 20000 | no quads and no name |
| `mWindLevel` | 11000 | 1: the branch level that gets the full wind weight |
| `mCollisionObjects` | 12000 | no objects |
| `mFronds` | 13000 | off |
| `mTextureControls` | 15000 | no entries; otherwise one per level |
| `mFlares` | 16000 | no entries; otherwise one per level |
| `mFlareSeed` | 16013 | 444 |
| `mLeafFadeOffset` | 16014 | 0 |
| `mSelfShadow` | 18000 | empty |
| `mUserData` | 19000 | empty string |
| `mLeafRustleScale`, `mLeafRockScale` | 21000, 21001 | 1; scales of the engine's leaf wind angles |
| `mBranchesAboveWindLevelSway` | 22000 | false. In the games, a file without it takes the value of the file read before |

### `LeafCards` and `LeafCard`

`mLeafLods` has the cards of each LOD that the block really has. The number the
block gives goes to `Lod::mLeafLodCount`, which a later 9011 replaces. It
decides how many LODs the grown tree has: missing ones are empty, and the rest are left
out. A `LeafCard` is one finished leaf: `mColour` is red, green,
blue and a fourth byte, and `mWindWeight` is from 0 to 1.

### `LeafLighting`

| Member | Tag | Meaning |
| -- | -- | -- |
| `mMethod` | 8004 | 1: static, otherwise dynamic; the games always use dynamic |
| `mMaterial` | 8005 | for static lighting; 3 to 5 scale the lights' specular colour, 9 to 11 are added per light |
| `mDarkestLevel` | 8006 | static lighting's darkest level |
| `mStaticMethods` | 8007 | bit 1: by the engine's lights, bit 2: by the angle to the brightest |

### `Lod`

| Member | Tag | Meaning |
| -- | -- | -- |
| `mChoice` | 9002 | 1: fade between two, 2: the same with fade offset 0.5, 3: always LOD 0, other: one at a time |
| `mLeafFadeWidth`, `mLeafFadeExponent` | 9003, 9004 | the leaf LOD fade |
| `mLeafGrowthPerLod` | 9009 | how much leaf cards grow per LOD; 0.5 when absent |
| `mLeafLodCount`, `mLeafMergeThreshold` | 9011, 9010 | leaf LODs; two leaves merge when a draw is above the threshold. 0 in the file is read as 0.1 |
| `mBranchLodCount` | 9007 | branch LODs |
| `mFirstBranchLodShare`, `mLastBranchLodShare` | 9012, 9008 | share of branch weight the first and last LOD keep |
| `mBranchRandomness`, `mBigBranchMargin` | 9013, 9014 | which branches a LOD keeps |

### `CompositeMap`

| Member | Tag | Meaning |
| -- | -- | -- |
| `mLeafQuads` | 10002 | texture coordinates of each leaf map, in the order of `LeafData::mMaps` |
| `mBillboardQuads` | 10003 | for billboards of SpeedTree's own, which neither game draws; see below |
| `mHasFlatBillboard` | 10006, 20003 | whether those billboards include a flat one, for a view from above |
| `mFrondQuads` | 10004 | texture coordinates of each frond texture |
| `mTexture` | 10005, 20002 | file name of the composite texture |
| `mSelfShadowQuad` | 20005 | the rectangle that self-shadow coordinates are mapped into |

20000 repeats some fields of 10000 and only counts after it.

libspt makes no geometry for SpeedTree's own billboards. The flat one is easy to make from a grown
tree: it lies at half the height of `Tree::mBounds`, with the corners (max *x*, max *y*),
(min *x*, max *y*), (min *x*, min *y*) and (max *x*, min *y*), and takes the last of
`mBillboardQuads`. Without quads it has no texture coordinates to take. The one that faces the camera
takes the first quad, but how its corners are found isn't specified yet
([research-todo.md](research-todo.md)).

### Collision objects

A `CollisionObject` is a `std::variant` of `CollisionSphere`,
`CollisionCapsule` and `CollisionBox`, in the file's units: not scaled with
the tree. `makePhysicsShapes` turns them into physics shapes
([games.md](games.md)).

### `Fronds`

| Member | Tag | Meaning |
| -- | -- | -- |
| `mEnabled` | 13007 | whether fronds are on |
| `mLevel` | 13002 | branches on this level and above are fronds |
| `mType`, `mBladeCount` | 13003, 13004 | 0: blades, 1: extrusion |
| `mProfileCurve`, `mHalfProfilePoints` | 13005, 13006 | the extrusion's profile |
| `mTextures` | 13008 | frond textures, with their size and offset range |
| `mLodCount` | 13009 | frond LODs |
| `mFirstLodShare`, `mLastLodShare` | 13010, 13011 | share of frond weight the first and last LOD keep |
| `mRandomness`, `mBigFrondMargin` | 13012, 13013 | which fronds a LOD keeps |
| `mFewestRows`, `mFewestColumns` | 14007, 14008 | the smallest extrusion: `mFewestRows` + 1 rows, 2 · `mFewestColumns` + 1 columns |

### `TextureControl` and `Flares`

A `TextureControl` (15002, 15003) says whether a level's branches get a random
texture offset, and how far the texture twists around them.

`Flares::mSectionSpacingExponent` (16002) spaces a branch's cross-sections and
matters even without flares. The other members (16003 to 16012) shape the
flares: how many, how evenly spread, their width in degrees, amplitude and
length, each with its variance, and how fast they fade across and along the
branch.

### `SelfShadow`

`mAxisU` and `mAxisV` (18002, 18003) span the self-shadow map and `mTexture`
(18005) names it.

## Testing with the games' files

Game files aren't in the repository. With `LIBSPT_TEST_DATA` naming a folder
that holds them as `obl/*.spt`, `si/*.spt` and `fo3/*.spt` (lower-case names),
the tests read and grow all 149 and compare them with the oracles. Without it, those
tests are skipped.

The fuzzers, one for reading and one for growing what was read, need Clang:

```sh
cmake -B build/fuzz -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DLIBSPT_BUILD_FUZZER=ON
cmake --build build/fuzz --target spt-fuzz-readtree spt-fuzz-growtree
build/fuzz/spt-fuzz-readtree -max_total_time=60 <corpus folder>
build/fuzz/spt-fuzz-growtree -max_total_time=60 <corpus folder>
```
