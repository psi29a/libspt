# Shadows of trees and on trees in Oblivion

|  |  |
| -- | -- |
| Specification version | 4 |
| Games | Oblivion |

Oblivion draws no picture of a tree to make its shadow. Each tree darkens a round
patch of a coarse map of the land, and inside the patches everything under the open
sky gets one repeating leaf pattern as its shadow from the sun. This document says
which trees make a patch, what is in the map, and how a surface reads it. It
also says how the shadows of characters fall on branches.
[tree-lighting.md](tree-lighting.md) has the lighting they are part of. A
library that only grows trees needs none of this.

Fallout 3 differs in where the shadow exists, at the edges of cells and in the
shadows of characters: see [fo3-tree-shadows.md](fo3-tree-shadows.md).

## Versions

| Version | Change |
| -- | -- |
| 1 | First version |
| 2 | The shadow on grass; which thread puts trees in place, and what that means for the patches of trees that load late, seen in the game |
| 3 | The point light on grass: when there is one, and how it arrives |
| 4 | The conditions, settings, filtering and drawing states confirmed by running the game's code; which lamp counts on grass |

## Sources

Tags as in [README.md](README.md). In this document:

- **[observed]**: pictures of the game itself, with this shadow switched on and off.
- **[game]**: Oblivion's compiled shaders, textures, settings and `Oblivion.esm`.
- **[decompiled]**: read in Oblivion's executable, and confirmed by an oracle.
- **[oracle: spt-canopy-radius]**: the game putting a tree in place, by the
  record's sizes and sixth value and the reference's scale. `radius` is what it
  asks for, as an unsigned number, before the limits of step 2 below. `x87_bits`
  is the precision of the thread it runs on (spt-growth.md, *The x87's precision
  in the games*).
- **[oracle: spt-canopy-stamps]**: every texel that isn't 0 after one or two trees
  have marked the mask of a cell, with the C library's random number held at
  `random_number`. `cell_x` and `cell_y` count from the tree's own cell.
- **[oracle: spt-canopy-cells]**: whether a tree marks the mask of a cell outdoors, with and
  without a worldspace, and indoors.
- **[oracle: spt-canopy-area]**: the square of land that the drawn mask covers.
- **[oracle: spt-canopy-grass]**: the tip of a blade of grass in the wind, drawn by the
  game's grass shaders with this shadow. `vertex_shader` numbers the shader; the four from 2032
  on have a point light. `first_package` is 2 for packages 2 to 9 and 10 for 10 to 19.
- **[oracle: spt-grass-lamp-choice]**: whether the game picks the grass shaders with a point
  light, by the setting and by whether a lamp reaches the grass.
- **[oracle: spt-grass-lamp]**: the game handing a lamp to its grass shaders, then those
  shaders at the tip of a white blade without sun or ambient light, so that `light_r`, `light_g`
  and `light_b` are the lamp's light alone. The tip is where the shader puts it.
- **[oracle: spt-canopy-motion]**: the pattern's offset by the hour of the game's day.
- **[oracle: spt-canopy-coordinates]**: the game's own set-up of the projection,
  then its compiled vertex shaders for branches with shadow, for turned and
  scaled trees in wind. The passes are named as in tree-lighting.md.
- **[oracle: spt-canopy-samplers]**: how the branch passes address both textures.
- **[oracle: spt-canopy-chosen]**: whether a branch and an ordinary object get
  the shadow, by what is loaded, the card and the pattern's size. `card_tier` is
  the game's rating of the card: 1 loads shader package 1, 2 loads package 2,
  and 3 to 6 the packages from 3 on (tree-lighting.md).
- **[oracle: spt-received-shadow-pixels]**: the compiled shaders of the pass for
  another object's shadow, on 120 random inputs. `u`, `v` and `depth` are the
  point's place in the shadow map; the two samples are given as `map_depth` and
  `moved_map_depth`.

## The canopy shadow

### The two textures

- The **pattern** is `Textures\Trees\CanopyShadow.dds`, a picture of leaf shade
  of 512 × 512 texels, almost grey. [game] It is the same for every kind of tree.
  If it can't be loaded a white texture of 16 × 16 texels takes its place, which gives
  no shadow. [oracle: spt-canopy-missing-pattern]
- The **mask** says how much of the pattern shows at each place, 0 for none and
  255 for all. Each cell of land has one of 64 × 64 texels, 64 units each,
  starting at 0. Column 0, row 0 is at the cell's south-west corner; columns go
  east, rows north. [oracle: spt-canopy-stamps]

Nothing else about a tree matters: not its shape, height, leaves, textures or
seed, nor where the sun stands. [decompiled] [oracle: spt-canopy-stamps]

### Marking the mask

A tree marks the mask when its grown form is put in place, in every outdoor cell and
never indoors. The worldspace has no say in it. [oracle: spt-canopy-cells] None of the 89
worldspace records in `Oblivion.esm` and `Knights.esp` has a canopy shadow path (NNAM),
the field Fallout 3 has for it. [game]

1. Only trees whose record gives a billboard width **and** height (BNAM) above
   200 do. Exactly 200 isn't enough. [oracle: spt-canopy-radius] In
   `Oblivion.esm` that is 129 of 142 tree records; the others are shrubs. [game]
2. The radius is the record's **sixth CNAM value**, an integer in units, times
   the reference's single-precision scale, cut to an integer. At 24 bits, the main thread's
   precision, the product is rounded to single precision before the cut; at 53 bits it
   isn't. So 800 · 1.28 gives 1024 or 1023. [oracle: spt-canopy-radius] When it
   is 0, negative or above 1024 it becomes 300. [oracle: spt-canopy-stamps] Nineteen
   of the 129 records rely on that: nine hold 0 and the others a number that is too
   large or was never set. [game]
3. *r* = ⌊radius / 64⌋ whole texels, so 300 gives 4 texels, or 256 units. Below 64
   the tree marks nothing. [oracle: spt-canopy-stamps]
4. With (*cₓ*, *cᵧ*) the tree's place in its cell divided by 64, texels are
   visited in rows *j* from *cᵧ* − *r*, cut toward 0, while *j* < *cᵧ* + *r*, and in
   columns *i* in the same way. The far end is left out, so a tree exactly on a texel has no
   mark at *cₓ* + *r*. [oracle: spt-canopy-stamps]
5. With *d* = √((*i* − *cₓ*)² + (*j* − *cᵧ*)²), texels of *d* > *r* are left alone.
   The others get ⌊255 − 55 · *random* − 60 · *d* / *r*⌋, with a new random
   number from 0 to 1 for each: 140 to 255. [oracle: spt-canopy-stamps]
6. A texel that is 0 takes that value. One that isn't becomes **255**, so
   where trees overlap the pattern shows in full.
   [oracle: spt-canopy-stamps]
7. A texel outside the cell goes to the neighbouring cell's mask. If that cell
   isn't loaded it is lost. [oracle: spt-canopy-stamps]

The random numbers come from the C library, seeded once with the time in
seconds, so the mask differs from one run to the next. [oracle: spt-canopy-seeding]

No code was found that takes a mark away. A cell keeps its mask as long as it stays in
memory, and a tree put in place a second time marks its texels again, which
makes them all 255. [decompiled] [oracle: spt-canopy-stamps]

### The drawn mask

- Before it is used, the masks of the loaded square of cells are drawn side by
  side into one texture of 256 × 256 texels. It covers *S* = 4096 · `uGridsToLoad`
  units each way around the middle of the centre cell. [oracle: spt-canopy-area]
  With the default of 5 a texel is 80 units, larger than those of the cells. North
  is at *v* = 0 and west at *u* = 0. [oracle: spt-canopy-drawn-mask]
- Cells without a mask are 0. When no cell has one there is no canopy shadow at all.
  [oracle: spt-canopy-drawn-mask]
- It is drawn again when the loaded square has moved [oracle: spt-billboard-hand-over], before
  the next picture outdoors. [oracle: spt-canopy-redraw] A tree put in place doesn't cause it.
  [oracle: spt-canopy-placing] So **the trees that finish loading after that
  have no patch on the screen until the next move**. [observed] After a step into a new cell in a dense
  forest, and ten seconds' wait, drawing the mask again by hand added patches in the row of cells that had
  just been loaded, and nowhere nearer.
- Trees are put in place by the main thread, in the time it spends on finished loading before each
  picture. Another thread that gets there only queues the work for it. [oracle: spt-canopy-placing] So the 24-bit rounding of the radius is the one in play.

### Where a surface reads them

Both textures are laid flat over the world. The height of a point doesn't
matter, and the shadow doesn't move with the sun.

With *P* the point in the object's own space, *R* the object's rotation, *t* its
position and *w* its scale, *q* = the *x* and *y* of (*R* · *P* + *t*). The scale is
left out of the product. For an object with scale 1, *q* is the place in the world.
[oracle: spt-canopy-coordinates]

- pattern *u*, *v* = (*q* + *w* · *o*) / (*w* · *K*), with *o* the offset below and
  *K* = `iCanopyShadowScale`: at scale 1 the pattern repeats every 512 units.
  [oracle: spt-canopy-coordinates]
- mask *u* = (*q*.x − west edge) / *S* and *v* = 1 − (*q*.y − south edge) / *S*.
  [oracle: spt-canopy-coordinates]
- On branches *P* is the point after the wind has moved it in the passes "lit" and
  "lit and specular", and before the wind in "light only" and "sun specular".
  [oracle: spt-canopy-coordinates]
- The pattern repeats and the mask's edge texels go on outside it, except that the
  "sun specular" pass repeats the mask too. [oracle: spt-canopy-samplers]
  Both are filtered linearly, between mipmaps too. [oracle: spt-canopy-filtering]

The offset *o* makes the pattern sway. With *h* the hour of the game's day, from
0 to 24, and *A* = 15 · 2π · *h*, *o* = (15 · sin *A*, 15 · cos(0.7 · *A*)) units.
[oracle: spt-canopy-motion] One swing in *x* takes 4 minutes of game time, 8 seconds
at the usual time scale of 30. It doesn't depend on the wind.

### What it does to the light

Shadow *s* = 1 + mask · (pattern.rgb − 1), for each colour channel. It multiplies what the
sun gives, diffuse and highlight, and nothing else: see *Branches* in
tree-lighting.md. [oracle: spt-branch-pixels]

- **Branches** get it, their own tree's patch included.
  [oracle: spt-canopy-chosen]
- **The ground and ordinary objects** get the same one, with the same coordinates.
  [oracle: spt-canopy-chosen] The coordinates were checked by evaluating every vertex
  shader with this shadow for objects without a skeleton. [game]
- **Leaves** never do, and neither do distant billboards. [game]
- **Grass** gets it as below.

Grass: light = ambient + sun · (1 + *k* · mask · (pattern.rgb − 1)) + point light, and the pixel is
texture · light, before the fog. [oracle: spt-canopy-grass]

- *k* is `fCanopyShadowGrassMult` limited to 0 to 1. [oracle: spt-canopy-grass-strength]
- The place in both textures is that of the blade's own point after the wind has moved it, with
  the formulas above for scale 1. [oracle: spt-canopy-grass]
- The shadow doesn't touch the point light. [oracle: spt-canopy-grass]
- With a point light, packages 2 to 9 limit the light to 1. Without one, and in packages 10 to
  19, nothing does. [oracle: spt-canopy-grass]
- Grass has the shadow under the same conditions as branches. [oracle: spt-canopy-grass-chosen]

The canopy shadow is left out with shader package 1, without the pattern or a mask, or when
`iCanopyShadowScale` cut to an integer is 0. [oracle: spt-canopy-chosen]

**The point light on grass.** Grass has one only with `bGrassPointLighting` (`[Grass]`) on, and the
game ships with it **off**. [oracle: spt-grass-lamp-choice] [game] With it on, for a lamp at *Q* with
radius *R* and a point of the blade at *P*, after wind:

point light = 0.4 · max(1 − |*Q* − *P*|² / *R*², 0) · the lamp's colour [oracle: spt-grass-lamp]

- The 0.4 is a constant in the shader. It doesn't stand for a normal, a height or a dimmer.
  [game]
- The way the blade or the ground faces doesn't matter. [oracle: spt-grass-lamp]
- The colour is the light's own: unlike on trees, its dimmer and its fade aren't used.
  [oracle: spt-grass-lamp]
- The part in max() is read from the attenuation texture of tree-lighting.md, at the same two
  places as there: `attenuation_1` in [oracle: spt-canopy-grass] is the texel at the first two
  coordinates of (*Q* − *P*) / *R* · ½ + ½, `attenuation_2` the one at (the third, ½). [game]
- One lamp counts at most: the first in the game's list that isn't hidden, isn't another
  object's shadow light and hasn't been removed from the game's lights. [oracle: spt-first-lamp]

### Settings

| Setting | Default | Meaning |
| -- | -- | -- |
| `bDoCanopyShadowPass` (`[Display]`) | 1 | whether there is a canopy shadow; also in the options menu [oracle: spt-canopy-setting] |
| `iCanopyShadowScale` (`[SpeedTree]`) | 512 | the pattern's size in the world, in units; 0 turns the shadow off [oracle: spt-canopy-chosen] |
| `fCanopyShadowGrassMult` (`[SpeedTree]`) | 1.0 | the strength on grass, 0 to 1 [oracle: spt-canopy-grass-strength] |

The defaults are the game's. [game] `bDrawShadows` and `bShadowsOnGrass` don't change it, neither on
branches [oracle: spt-canopy-chosen] nor on grass. [oracle: spt-canopy-grass-chosen]

## Other objects' shadows on a tree

This is the game's general shadow for characters. A tree only receives it.

- Trees **don't cast** one. The game sorts casters into kinds by their
  record, and two kinds can be turned on: actors (`bDoActorShadows`), and activators, doors and statics
  (`bDoStaticAndArchShadows`). [oracle: spt-shadow-casters]
- **Branches** receive it, in one extra pass for each shadow light that reaches
  the tree, after all others, and only with shader package 3 or higher.
  [oracle: spt-received-shadow-chosen] So not on an Intel card, for example, which gets package 2.
- **Leaves** never do. [oracle: spt-received-shadow-chosen]
- The pass multiplies the picture by its colour (source factor destination colour,
  destination factor zero) and writes no depth. It has no alpha test.
  [oracle: spt-received-shadow-states]

For a shadow light at *Q* with radius *R*, colour *C* and strength *k*, the point's
place (*u*, *v*) in its shadow map, and its depth *z* there as a fraction of *R*:
[oracle: spt-received-shadow-pixels]

1. *n* = clamp(2 · |*P* − *Q*| / *R*), with *P* the point after wind.
2. The map is read at clamp(*u*, *v*) and at clamp((*u*, *v*) + 1 / (1500 · (1 − √*n*))).
3. The point is lit if *z* − map < 1/5120 for **either** of the two samples.
4. Lit points give white. The others give 1 − 0.6 · *k* · *C*.
5. That is mixed with white by *n*², then with white by the fog amount
   1 − clamp((fog end − distance) / (fog end − fog start)), with the distance from the
   eye.

How the map is drawn, which characters cast and how *k* fades with distance is the same
for every object and isn't described here.

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| Widths and heights of 200 and the next float up | no mark; a mark only when both are above 200 | [oracle: spt-canopy-radius] |
| Sixth value 300 with scales 0.5, 1.33 and 2; 1000 with 1.03 | radius 150, 399, 600; 1030 at 24 bits and 1029 at 53, both taken as 300 | [oracle: spt-canopy-radius] |
| A radius of 0, below 0 and of 1025 | the marks of radius 300 | [oracle: spt-canopy-stamps] |
| A radius of 63 | no mark | [oracle: spt-canopy-stamps] |
| A tree exactly on a texel, radius 300 | marks from 4 texels west to 3 east, 255 in the middle | [oracle: spt-canopy-stamps] |
| A tree by each corner of a cell | marks in the three neighbours too | [oracle: spt-canopy-stamps] |
| A tree by the west edge, with the west cell not loaded | the marks to the west are lost | [oracle: spt-canopy-stamps] |
| A cell without a worldspace, and one whose worldspace holds nothing but zeros | marked like any other | [oracle: spt-canopy-cells] |
| Indoors | no mark | [oracle: spt-canopy-cells] |
| Two trees near each other; one tree put in place twice | 255 where they overlap; 255 everywhere | [oracle: spt-canopy-stamps] |
| Cells with a mask in each corner of the loaded square | their squares, north at *v* = 0, on black | [oracle: spt-canopy-drawn-mask] |
| A tree put in place on the main thread and on another | the mask marked at once and not asked for again; only queued | [oracle: spt-canopy-placing] |
| Records of every kind an object can have, with both shadow settings on and off | trees never cast | [oracle: spt-shadow-casters] |
| Loaded squares 3, 4, 5, 7 and 11 cells wide | the area as in *The drawn mask*, also for the even width | [oracle: spt-canopy-area] |
| Four grass shaders with and four without a point light, ten blades each, both package groups | places within 1e-4, colours within 1e-6 | [oracle: spt-canopy-grass] |
| `bGrassPointLighting` 0 and 1, with and without a lamp | a lamp on grass only with 1 and a lamp | [oracle: spt-grass-lamp-choice] |
| Lists of hidden, shadow and plain lamps | the first plain one that isn't hidden | [oracle: spt-first-lamp] |
| Fifteen lamps with other dimmers and fades, on blades on any slope, four shaders | the formula within 10⁻⁵ | [oracle: spt-grass-lamp] |
| Hours of the day | the offset within 0.02 units of the formula, the game's rounding late in the day | [oracle: spt-canopy-motion] |
| Turned and scaled trees in wind | texture coordinates within 10⁻⁵ | [oracle: spt-canopy-coordinates] |
| `iCanopyShadowScale` 0, 0.99, −0.5 and −300 | no shadow for the first three | [oracle: spt-canopy-chosen] |
| 120 points in another object's shadow or beside it | the formula within 10⁻⁵ | [oracle: spt-received-shadow-pixels] |
