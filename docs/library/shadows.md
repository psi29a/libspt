# Canopy shadows

This is the games' own, not SpeedTree's ([README.md](README.md), *Two parts*).
Oblivion and Fallout 3 don't draw a tree to make its shadow. They lay one repeating picture of leaf
shade, the **pattern**, flat over the land, and show it only in patches around trees. A **mask**
says where. `spt/games/canopyshadow.hpp` makes the mask and says how to read both textures. The facts are from
[tree-shadows.md](../spec/tree-shadows.md) and [fo3-tree-shadows.md](../spec/fo3-tree-shadows.md).

An engine that casts real shadows from its trees needs none of this. The example viewer shows it with
`--ground shade` ([viewer.md](viewer.md)).

## Where there is one

- **Oblivion:** in every outdoor cell.
- **Fallout 3:** only in worldspaces whose record has a canopy shadow path (NNAM) that isn't empty.
  `Fallout3.esm` has three, and the Wasteland isn't one of them.

Neither game has it indoors. The pattern is always `sCanopyPatternTexture`.

## Marking a tree

```cpp
#include <spt/games/canopyshadow.hpp>

bool marksCanopyMask(const Vector2& billboardSize);
std::int32_t getCanopyRadius(std::int32_t recordRadius, float referenceScale);
void markCanopyMask(const CanopyMasksAround& masks, const Vector2& placeInCell, std::int32_t radius, Game game,
    const std::function<float()>& getRandomNumber);
```

Keep a `CanopyMask` for each loaded cell, all 0 at first. When a tree is put in place:

1. Ask `marksCanopyMask` with the record's billboard size (BNAM). Small trees leave no mark.
2. Get the radius from the sixth value of the record's CNAM and the reference's scale. Pass it on as
   it is: `markCanopyMask` replaces 0 and anything too large by 300, as the games do.
3. Call `markCanopyMask` with the masks of the tree's cell and the eight around it. A null pointer stands for
   a cell that isn't loaded, and marks that fall there are lost.

`getRandomNumber` gives a new number from 0 to 1 for each texel. The games' masks differ from one run to
the next, so any generator will do. Where marks overlap, the mask is 255. So mark a tree only once: a second
time makes its whole patch 255.

In Fallout 3 a tree closer to the west or south edge of its cell than its radius leaves no mark at all.
Pass `Game::Oblivion` to have the patches without these gaps.

`getCanopyRadius` rounds as Fallout 3 does. Which of two roundings Oblivion uses in play isn't known. The other one
gives a radius 1 smaller for a few scales.

## The mask of all loaded cells

```cpp
CanopyMapArea getCanopyMapArea(std::int32_t loadedCellsAcross, std::int32_t centreCellX, std::int32_t centreCellY);
```

The games draw the masks of all loaded cells into one texture of `sCanopyMapSide` (256) texels a side, and
0 where a cell has none. This gives the square of land it covers. North is at the top, at
texture coordinate 0. With 5 cells across its texels are larger than those of the
masks. How the games filter them isn't known, so libspt leaves drawing it to the engine. An engine can also
make the texture larger, or use the cells' masks as they are.

## Reading it

```cpp
Vector2 getCanopyPatternOffset(float hourOfDay);
CanopyCoordinates getCanopyCoordinates(const Vector2& point, float referenceScale, const Vector2& patternOffset,
    const CanopyMapArea& area, float patternSize = sCanopyPatternSize);
Vector3 getCanopyShadow(const Vector3& pattern, float mask);
```

`getCanopyCoordinates` gives the place on both textures for a point of the land, a branch or any other
object. Height doesn't count, and neither does the sun's direction. The pattern repeats, the mask doesn't.
`getCanopyPatternOffset` makes the pattern sway with the hour of the game's day, 0 to 24, not with the wind.

- **For the place where the point is drawn**, pass its *x* and *y* in the world and a scale of 1.
- **To match the games**, pass the point turned and moved with its reference but not scaled, and the reference's
  scale. For a scale other than 1 the games read the shadow somewhere else than where the point is drawn, which
  looks like a mistake.

`getCanopyShadow` gives what is left of the sun's light, for each colour. Multiply the
sun's diffuse light and its highlight by it, and nothing else:

| Drawn thing | Shadow |
| -- | -- |
| Branches | yes. For `shadeBranch` ([lighting.md](lighting.md)) put the two texels into `BranchTexels::mShadowMap` and `mShadowMask` instead |
| Land and ordinary objects | yes |
| Grass | yes. Fallout 3 multiplies the mask by `fCanopyShadowGrassMult`, 0 to 1. Oblivion's formula isn't known |
| Leaves, distant trees and billboards | no |

The games have no canopy shadow at all when `iCanopyShadowScale`, the pattern's size, is 0 once cut to an integer.
`patternSize` must not be 0.

## Other shadows

Trees cast no other shadow in either game. Branches also receive the shadows of characters. That is the games' general
shadow and not in libspt; the specification has it.
