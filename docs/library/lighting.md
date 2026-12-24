# Lighting

This is the games' own, not SpeedTree's ([README.md](README.md), *Two parts*).
`spt/games/treelighting.hpp` has the arithmetic of the games' tree shaders, from
[tree-lighting.md](../spec/tree-lighting.md). An engine lights trees on the GPU. Use
these functions to test its shaders against, or to draw a tree on the CPU. An engine that
doesn't want the games' look needs none of this.

Positions, directions and the camera are all in the tree's own space: after the wind, and
before the reference's rotation, scale and place. Colours and alpha are from 0 to 1, but
lights can be brighter.

## Two ranges

The games ship each shader several times, in numbered packages, and choose one by the
graphics card. For trees only two groups differ:

| `LightRange` | Packages | Branch light | Sun dimmer on leaves |
| -- | -- | -- | -- |
| `LimitedTo1` | 2 to 9 | at most 1 | none: pass 1 |
| `High` | 10 to 19 | can be more | `sTreeSunDimmer` (1.2, `fTreeDimmer`) |

`High` is what NVIDIA and AMD cards get with HDR on, and the one to take for a single look.

```cpp
std::int32_t chooseShaderPackage(const GraphicsCard& card, const ShaderSettings& settings, Game game);
```

This gives the package a game would load, for comparing with a running game. The rule goes
by the driver's file name, so an engine shouldn't use it for its own choice.
`sNoShaderPackage` (0) means that none fits. Fallout 3 doesn't ship every number
the rule can give.

## The lights

`TreeLights` has the ambient light, the sun and the nearby lights. The direction is
**toward** the sun and of length 1, unlike `SunLight::mTravelDirection` of the distant
trees. A nearby light needs a radius above 0, and gives nothing
to a point exactly at its position. All colours already have the light's own dimmer in them. For a branch with HDR on, the
sun's also has `sBranchSunDimmer` (1.3, `fSunlightDimmer`). Leaves get theirs as an argument.

## Branches

```cpp
ColourWithAlpha shadeBranch(const BranchPoint& point, const BranchTexels& texels, const TreeLights& lights,
    const Vector3& camera, const std::optional<Fog>& fog = std::nullopt, const BranchShading& shading = {});
```

One call gives a pixel with everything in it: ambient light, sun, nearby lights,
highlights and fog.

- `BranchPoint` is a vertex, or a point between vertices, of `Tree::mBranches`. `mShade` is the
  green of its colour / 255.
- `BranchTexels` has what the textures give at the pixel. Without a normal map leave
  `mNormalMap` as it is. Shadows are off while `mShadowMask` is 0.
- The games draw highlights only when the normal map has an alpha channel and the sun isn't
  black. Set `BranchShading::mHasHighlights` by that.
- `mSunHighlightFactor` is a number that only Fallout 3 has. What sets it isn't known, so it is
  1 here.
- `mTreeFade` is the tree's own alpha. Below 1, Fallout 3 also drops pixels whose texture
  alpha is under a value that isn't known. libspt leaves that to the engine.

The games split a branch with several lights over passes that they add up.
`lightBranchFromSun` and `lightBranchFromNearby` give one light's share for that:

| Member | Meaning |
| -- | -- |
| `mDiffuse` | to add to the ambient light, then multiply by texture and shade; the sun's has the shadow in it |
| `mHighlight` | to limit to 1, then multiply by `getSunShadow` for the sun, and add last |
| `mShine` | the highlight's strength without the light's colour |

Oblivion lets the separate highlights fade out from 500 to 800 units, measured from the camera to
the tree and less the radius of the tree's bounds. The engine multiplies the light's colour by that.

`makeAttenuationMap` gives the 128 × 128 texture, one byte a texel, that the games' shaders read
a nearby light's falloff from. The functions here use the formula behind it instead, so a
shader that uses the texture can differ by a few 255ths.

## Leaves

```cpp
Vector3 bendLeafNormal(const Vector3& leafNormal, const Vector2& cardCorner, float cornerBend);
Vector3 lightLeaf(const LeafPoint& point, const TreeLights& lights, float sunDimmer);
ColourWithAlpha shadeLeafOrFrond(
    const ColourWithAlpha& texel, const Vector3& light, const Vector3& fogColour, float fogAmount);
```

Leaves are lit per vertex. `bendLeafNormal` pulls the leaf's normal toward the card's corner
by the record's corner bend (`chooseRecordValues`, [games.md](games.md)), so that a flat card is
lit like a curved one. `cardCorner` is from `LeafLod::mCornersByMapEntry`.

`LeafPoint` has the corner's place, that normal and the shade: the leaf's green / 255, with 0.99
for 255. **Only the first nearby light counts**, as in the games, so put the one that
matters most first. The shade doesn't darken it.

This example shades one corner of a leaf. `tests/test_example.cpp` builds and runs it.

```cpp
Spt::ColourWithAlpha shadeLeafCorner(const Spt::Leaf& leaf, const Spt::Vector2& cardCorner,
    const Spt::Vector3& cornerPosition, float cornerBend, const Spt::ColourWithAlpha& texel,
    const Spt::TreeLights& lights, const Spt::Vector3& camera, const Spt::Fog& fog)
{
    const Spt::LeafPoint point{ .mPosition = cornerPosition,
        .mNormal = Spt::bendLeafNormal(leaf.mNormal, cardCorner, cornerBend),
        .mShade = leaf.mColour[1] == 255 ? 0.99f : static_cast<float>(leaf.mColour[1]) / 255 };
    const Spt::Vector3 light = Spt::lightLeaf(point, lights, Spt::sTreeSunDimmer);
    const float fogAmount = Spt::getFogAmount(cornerPosition, camera, fog);
    return Spt::shadeLeafOrFrond(texel, light, fog.mColour, fogAmount);
}
```

## Fronds

Neither game ever draws a frond, so no game shows what one should look like. `lightFrond`
follows the shaders that they ship but don't use, for a mod or a viewer. With a nearby light
those shaders take the sun from that light's direction, which looks like a mistake. libspt keeps
the sun where it is and lights the frond as a leaf then. That is a choice, not a fact.

## Fog

`getFogAmount` is the share of the fog's colour, from the distance between the camera and
the vertex. The power is Fallout 3's; use 1 for Oblivion. The range's start and end must differ.

## Skyrim's leaves

Skyrim's near trees are NIF meshes and have nothing to do with `.spt` files.
`spt/games/skyrimleafsway.hpp` has the one part of them that is known: how their leaves
sway ([skyrim-grown-trees.md](../spec/skyrim-grown-trees.md)).

```cpp
Vector3 swaySkyrimLeaf(const SkyrimLeafVertex& vertex, float amplitude, float rate, float time);
```

A vertex moves along its normal, by at most 1.1 times `amplitude` times the alpha of its vertex
colour. Give the position as the mesh has it, and apply bones and placement afterwards.
The amplitude seems to be the tree record's leaf amplitude, and the rate to have its leaf
frequency as a factor, but the specification can't confirm either. How the trunk and the branches
move isn't known.
