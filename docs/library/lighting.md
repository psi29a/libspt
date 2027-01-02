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

| `LightRange` | Packages | Branch light | The sun's dimmers |
| -- | -- | -- | -- |
| `LimitedTo1` | 2 to 9 | at most 1 | none: use a factor of 1 |
| `High` | 10 to 19 | can be more | `getSunFactors` |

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
to a point exactly at its position. All colours already have the light's own dimmer in them.

### The sun's dimmers

```cpp
SunFactors getSunFactors(const SunDimmers& dimmers, Place place, Game game);
```

In the high range the games make the sun stronger, by one factor on branches and another on leaves. Multiply
`TreeLights::mSunColour` by `mOnBranches` for a branch. For a leaf leave the colour as it is and pass `mOnLeaves` to `lightLeaf`.
The ambient light and lamps have no such factor.

- **Outdoors** leaves get both dimmers and branches the first: 1.56 and 1.3 with Oblivion's settings, 1.5 and 1.5 with
  Fallout 3's.
- **In a room** there is no sunlight dimmer.
- `SunDimmers` comes from the weather in Oblivion: the 12th and 14th float in HNAM of its record (WTHR), blended while the
  weather changes. In Fallout 3 it comes from the image space. A value left at 0 becomes the game's setting, `fSunlightDimmer` or
  `fTreeDimmer`. Outdoors nobody measured Fallout 3's.

## Which lamps light a tree

```cpp
#include <spt/games/lamps.hpp>

std::vector<NearbyLight> chooseLamps(
    std::span<const NearbyLight> lamps, const BoundingSphere& object, const LampView& view);
```

This gives what goes into `TreeLights::mNearby`. Both games have the same rules. The branches and the leaves of a tree
each choose their own lamps, so call it for each, with the sphere around that part.

1. A lamp has to reach the object: `isReachedByLamp`.
2. The closest one comes first, by its distance to the object as a share of the lamp's radius: `orderLamps`. So a lamp
   with a large radius wins from a closer one with a small radius. **How bright a lamp is doesn't count.** Equal lamps
   stay in the order you give them.
3. A lamp that is completely outside the camera's view is skipped: `isLampInView`.
4. A lamp fades with the camera's distance to the edge of its light, not to the tree, and is skipped once it's gone:
   `getLampFade`. `chooseLamps` multiplies the colour by the fade.

Branches are lit by all of these lamps, leaves only by the first. So with two lamps next to a tree, the order decides which
one lights the crown.

- **Space.** All positions have to be in one space, and the radii in the same units. The world's is the easiest. Turn the chosen
  lamps into the tree's space afterwards ([games.md](games.md)), and divide their radius by the reference's scale.
- **The view.** The normals of `LampView::mPlanes` point into the view. Without planes no lamp is skipped for being
  outside it.
- **The fade's distances** are 1000 and 1500 without other settings. In Oblivion they are `fLightLOD1` and `fLightLOD2`.
  In Fallout 3 the start is `fLightLODStartFade`, and the end is that plus `fLightLODRange`. With an end of 0 no lamp fades.
- **For lamps of your own** `orderLamps` gives numbers in your list, also of lamps that don't reach the object.
- How often the games sort their list again while a lamp moves isn't known. Here the order is always that of a new list.

## Where the sun's light comes from

```cpp
#include <spt/games/sunlight.hpp>

Vector3 getSunlightDirection(float hourOfDay, const ClimateTimes& climate, const SunPathSettings& settings, Game game);
Vector3 getRoomLightDirection(std::uint32_t degreesAround, std::uint32_t degreesUp);
Vector3 getSunInSky(float hourOfDay, const ClimateTimes& climate, const SunPathSettings& settings, Game game);
```

The first two give the way the light **travels**, with *x* east, *y* north and *z* up, and of length 1. That is what
`SunLight::mTravelDirection` takes. For `TreeLights::mUnitVectorToSun` negate it, and turn it into the tree's space.

- **Outdoors** it goes by the hour, 0 to 24, and the four times of the climate's record (CLMT, TNAM). The sun drawn on
  the sky is somewhere else: `getSunInSky` gives its place seen from the camera. `SunPathSettings` has the game settings `fSunXExtreme`, `fSunYExtreme`, `fSunZExtreme` and
  `fSunAlphaTransTime`. Leave one empty for the value the game has in play. The light never comes from below, and at night
  it goes back from west to east. Settings that put the light at the origin give a vector of length 0.
- **In a room** it goes by two angles of the room's record (CELL, XCLL): the whole numbers at bytes 20 and 24. The light
  comes **from below** when the second is from 1 to 179, which some rooms have. A Fallout 3 room can take both from its
  lighting template instead. A negative angle gives what it gives in the games, which isn't what it says.

### The sunlight's colour

```cpp
Vector3 getSunlightColour(float hourOfDay, const ClimateTimes& climate, const SunlightColours& colours, Game game,
    std::optional<float> extensionHours = std::nullopt);
Vector3 mixSunlightOfWeathers(const Vector3& oldColour, const Vector3& newColour, float arrivedShare);
```

`SunlightColours` has the weather's four colours of sunlight (WTHR): sunrise, day, sunset and night. Sunrise and sunset are
in the middle of their twilights, and the light changes evenly from there to night and to day. `extensionHours` is the
setting `fDaytimeColorExtension`, by which the twilights reach into the night. Without it you get the value the game has in
play, 1 hour in Oblivion and half an hour in Fallout 3.

While a new weather arrives, get the colour of both weathers and give them to `mixSunlightOfWeathers`.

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
  `mNormalMap` as it is. `mShadowMap` and `mShadowMask` are the pattern and mask of the canopy
  shadow ([shadows.md](shadows.md)). It is off while `mShadowMask` is 0.
- The games draw highlights only when the normal map has an alpha channel and the sun isn't
  black. Set `BranchShading::mHasHighlights` by that.
- `mSunHighlightFactor` is the highlight fade below. In one pass only the sun's highlight fades.
- `mTreeFade` is the tree's own alpha. While it is below 1, Fallout 3 drops every pixel whose texture
  isn't fully opaque: `isDroppedWhileFading`. The bark it ships has no such pixels, but a mod's can.

The games split a branch with several lights over passes that they add up.
`lightBranchFromSun` and `lightBranchFromNearby` give one light's share for that:

| Member | Meaning |
| -- | -- |
| `mDiffuse` | to add to the ambient light, then multiply by texture and shade; the sun's has the shadow in it |
| `mHighlight` | to limit to 1, then multiply by `getSunShadow` for the sun, and add last |
| `mShine` | the highlight's strength without the light's colour |

### Highlights far away

```cpp
float getDistanceToSphere(const Vector3& from, const Vector3& centre, float radius);
std::optional<float> getHighlightFade(float distance, const HighlightRange& range = {});
```

Both games draw highlights only near the camera. Pass the distance from the camera to the branch's
bounding sphere. Without a value there are no highlights: set `mHasHighlights` to false. Otherwise
the value is the fade, from 1 near to 0.

- **Fallout 3** draws the sun and one nearby light in one pass, where the fade only counts for the sun:
  set `mSunHighlightFactor`. In passes of their own it multiplies every light's colour.
- **Oblivion** draws in one pass only while the fade is 1, and else gives each highlight its own pass,
  with the light's colour times the fade.

`HighlightRange` starts to fade at 500 and takes 300, which suits both. In Fallout 3 these are
`fSpecularLODStartFade`, which its presets set from 200 to 2000, and `fSpecularLODRange`. In Oblivion the start is
`fSpecularLOD1`, and the length is `fSpecularLOD2` less that.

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
for 255. **Only the first nearby light counts**, as in the games, so keep
the order of `chooseLamps`. The shade doesn't darken it.

This example shades one corner of a leaf. `tests/test_example.cpp` builds and runs it.

```cpp
Spt::ColourWithAlpha shadeLeafCorner(const Spt::Leaf& leaf, const Spt::Vector2& cardCorner,
    const Spt::Vector3& cornerPosition, float cornerBend, const Spt::ColourWithAlpha& texel,
    const Spt::TreeLights& lights, float sunFactor, float clipSpaceLength, const Spt::Fog& fog)
{
    const Spt::LeafPoint point{ .mPosition = cornerPosition,
        .mNormal = Spt::bendLeafNormal(leaf.mNormal, cardCorner, cornerBend),
        .mShade = leaf.mColour[1] == 255 ? 0.99f : static_cast<float>(leaf.mColour[1]) / 255 };
    const Spt::Vector3 light = Spt::lightLeaf(point, lights, sunFactor);
    const float fogAmount = Spt::getFogAmount(clipSpaceLength, fog);
    return Spt::shadeLeafOrFrond(texel, light, fog.mColour, fogAmount);
}
```

## Fronds

Neither game ever draws a frond, so no game shows what one should look like. `lightFrond`
follows the shaders that they ship but don't use, for a mod or a viewer. With a nearby light
those shaders take the sun from that light's direction, which looks like a mistake. libspt keeps
the sun where it is and lights the frond as a leaf then. That is a choice, not a fact.

## Fog

`getFogAmount` is the share of the fog's colour. **Its distance isn't the one from the camera**, but
the length of the vertex's clip-space *x*, *y* and *z*, as the games measure it for their trees, near and distant. Take it
in the vertex shader, before the division by *w*. With Direct3D's projection it is close to the length of

(*x* / (tan(*v* / 2) · aspect ratio), *y* / tan(*v* / 2), depth)

with *x*, *y* and the depth as the camera sees them and *v* the vertical field of view. So a narrower view and the
picture's edges have more fog. OpenGL's clip-space *z* is a little different near the camera, and a reversed depth
gives something else altogether: use the depth itself there.

`getRoomFogRange` turns the two distances of a room's record (CELL, XCLL, the floats at bytes 12 and 16) into
those the games use. A start of 0 doesn't mean fog from the camera on: it becomes 0.17 times the end.

`shadeBranch` reads the length from `BranchPoint::mClipSpaceLength`. The power is Fallout 3's; use 1 for
Oblivion. The range's start and end must differ.

## Skyrim's leaves

Skyrim's near trees are NIF meshes and have nothing to do with `.spt` files.
`spt/games/skyrimleafsway.hpp` has the one part of them that is known: how their leaves
sway ([skyrim-grown-trees.md](../spec/skyrim-grown-trees.md)).

```cpp
Vector3 swaySkyrimLeaf(const SkyrimLeafVertex& vertex, float amplitude, float rate, float time);
float getSkyrimLeafAmplitude(float recordLeafAmplitude, float seconds, float distance,
    const SkyrimLeafDampening& dampening = {});
float getSkyrimLeafRate(float recordLeafFrequency);
```

A vertex moves along its normal, by at most 1.1 times `amplitude` times the alpha of its vertex
colour. Give the position as the mesh has it, and apply bones and placement afterwards.
The amplitude and the rate are the same for the whole tree.

- `getSkyrimLeafAmplitude` makes the amplitude from the tree record's. It changes in rounds of 66.7 seconds: for half of a round
  the leaves sway outwards, in swells of different strength, and for the other half inwards. Distance weakens
  only the outward half, so far leaves stand still for 33 seconds and then sway at full strength for 33.
- `getSkyrimLeafRate` makes the rate from the tree record's leaf frequency, for a time in seconds.
- Each tree has a time of its own, for both. How the game picks it isn't known, so give every tree another one.

Both come from films of the 2011 edition, not from its code. The amplitude is right to about 2%. The shader itself is the same
in the Special Edition, but that one wasn't filmed. How the trunk and the branches move isn't known.
