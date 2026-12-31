# Shadows and trees in Fallout 3

|  |  |
| -- | -- |
| Specification version | 3 |
| Games | Fallout 3 |

Which shadows Fallout 3's `.spt` trees cast and receive. In short:

- **No tree ever draws its own shape into a shadow in the shipped game.** What the shaders call the
  canopy shadow is one tiling picture of leaf shadows, laid flat over the ground
  and shown only in noisy discs around trees.
- That canopy shadow exists in three small worldspaces, and not in the
  Wasteland.
- Actors' shadows fall on branches, never on leaves.

A library that grows trees needs none of this. An engine that wants the game's
look needs *The canopy shadow* and, if it draws actors' shadows, *Actors'
shadows on a tree*. [tree-lighting.md](tree-lighting.md) covers the light these
shadows are part of. Oblivion's shadows are nearly the same, but it has them everywhere outdoors: see
[tree-shadows.md](tree-shadows.md). New Vegas wasn't checked.

## Versions

| Version | Change |
| -- | -- |
| 1 | First version |
| 2 | The canopy shadow seen on the land in the game |
| 3 | The textures' filtering is anisotropic where the card can do it, not plain linear; the conditions and settings confirmed by running the game's code |

## Sources

Tags as in [README.md](README.md). In this document:

- **[file]**: records in `Fallout3.esm`, the only plugin looked at. The
  downloadable add-ons weren't.
- **[game]**: the compiled shaders, textures and settings files Fallout 3 ships.
- **[decompiled]**: read in Fallout 3's executable.
- **[observed]**: the worldspace Oasis at noon, without HDR, drawn once with
  `iCanopyShadowScale` 512 and once with 0.
- **[oracle: spt-fo3-canopy-trees]**: a tree reference being attached to a
  cell, with chosen sizes and scales: whether it is stamped, and the radius.
- **[oracle: spt-fo3-canopy-mask]**: the texels that one or two stamps leave in a
  cell's mask and in its neighbours'. The neighbour diagonally up and to the right isn't loaded.
  `random` is the 32-bit random number every texel gets; `texel_x` and
  `texel_y` count from the south-west corner of the cell stamped in.
- **[oracle: spt-fo3-canopy-cells]**: a stamp indoors and in worldspaces with and
  without a canopy texture.
- **[oracle: spt-fo3-canopy-map]**: the mask map's area and the squares drawn
  into it. `quads` gives each square's corner, in cells from the middle of the map.
- **[oracle: spt-fo3-canopy-sway]**: the sway at times of day.
- **[oracle: spt-fo3-canopy-coordinates]**: every branch vertex shader that
  reads the canopy shadow, for one vertex of a turned, moved and scaled tree.
- **[oracle: spt-fo3-canopy-grass]**: the grass shaders with a canopy shadow.
- **[oracle: spt-fo3-shadow-passes]**: which shadows the game chooses for a
  branch and for leaves.
- **[oracle: spt-fo3-actor-shadow-states]**, **\[oracle:
  spt-fo3-actor-shadow-pixels\]**: the drawing states and the shaders of an
  actor's shadow on a branch.
- **[oracle: spt-fo3-shadow-casters]**: whether a reference gets a projected
  shadow, for one that is an actor and one that isn't.
- **[oracle: spt-fo3-canopy-missing-texture]**, **[oracle: spt-fo3-canopy-seeding]**,
  **[oracle: spt-fo3-canopy-redraw]**, **[oracle: spt-fo3-canopy-moves]**, **[oracle: spt-fo3-canopy-setting]**,
  **[oracle: spt-fo3-canopy-grass-strength]**, **[oracle: spt-fo3-canopy-new-properties]**: the game's code for
  one condition each, with every value it looks at.
- **[oracle: spt-fo3-canopy-filtering]**: the filtering a branch's texture gets, on cards that can
  and can't do anisotropic filtering. **[oracle: spt-fo3-canopy-mask-filtering]**: the same for all 18
  samplers of the shader that draws the cells' masks into the mask map.
- **[oracle: spt-fo3-placed-light-casters]**: which kinds of shader a placed light with shadows
  draws into its shadow map, and which kind a branch has.
- **[oracle: spt-fo3-actor-shadow-modes]**: actors' shadows on a branch in the first five drawing modes.
- **[oracle: spt-fo3-highlight-flags]**: a branch with each of its shader flags set
  on its own, with a normal map with (DXT5) and without (DXT1) an alpha channel.

Positions are in world units, *x* east, *y* north. trunc() drops the fraction,
clamp() limits to 0 to 1.

## The canopy shadow

Two textures make it:

- The **canopy texture**, always `Data\Textures\Trees\CanopyShadow.dds`:
  a tiling 512 × 512 DXT1 picture, dark where leaves would block the sun. [game]
- The **mask map**, which the game makes: 0 where there is no shadow, up to 255
  around trees.

### Where it exists

Only outdoors, and only in a worldspace whose WRLD record has a canopy shadow
path (NNAM) that isn't empty. [oracle: spt-fo3-canopy-cells] What the path says
doesn't matter: the game always loads the file above. If that fails it uses a 16 × 16
white texture, which shows no shadow. [oracle: spt-fo3-canopy-missing-texture]

In `Fallout3.esm` 3 of 32 worldspaces have it, all with that same path: [file]

| Worldspace | Tree references by TREE record |
| -- | -- |
| `TranquilityLane` | WastelandShrub01 76, Pine01 70, WhiteOak01 57, EuonymusBush01 40, Sycamore01 25, SugarMaple01 12 |
| `Oasis` | OasisElm01 35, OasisElm02 27, EuonymusBush01 26, WastelandUndergrowth01 1 |
| `OasisHarold` | OasisElm01 19, OasisElm02 12, EuonymusBush01 7 |

### Which trees leave a mark

A tree reference is stamped when it is attached to its cell, if the billboard width
**and** height in its TREE record (BNAM) are both above 200. The shadow's
radius is the sixth value of CNAM, an integer: [oracle: spt-fo3-canopy-trees]

radius = trunc(rounded(CNAM's sixth value · the reference's scale))

The scale is single precision, and rounded() is to single precision too: 800 · 1.28 gives 1024,
not 1023, which is one texel more.

A radius of 0 or above 1024 becomes 300. [oracle: spt-fo3-canopy-mask]

| TREE record | BNAM | CNAM's sixth value | Stamped |
| -- | -- | -- | -- |
| OasisElm02 | 1550.8 × 814.9 | 512 | yes |
| OasisElm01 | 1521.7 × 821.3 | 512 | yes |
| Pine01, SugarMaple01, Sycamore01, WhiteOak01 | 768 × 768 | 128 | yes |
| EuonymusBush01 | 256 × 256 | 128 | yes |
| WastelandShrub01 | 175 × 175 | 64 | no |
| WastelandUndergrowth01 | 165 × 165 | 64 | no |

Table: [file]

So the shadow knows the tree's place, its scale and one number: not its shape,
its LOD, its rotation or whether it is a `.spt` tree with leaves at all.

### The mask of one cell

Each cell with a mark has a mask of 64 × 64 bytes, so one texel is 64 units.
Texel (0, 0) is the south-west corner; columns go east, rows north. With (*x*, *y*) the
tree's position from that corner: [oracle: spt-fo3-canopy-mask]

1. *r* = trunc(radius / 64), *p* = (*x* / 64, *y* / 64).
2. If trunc(*p*) is less than *r* on either axis, nothing is stamped: **a tree
   near the cell's west or south edge leaves no mark**. Nor does one with *r* = 0.
3. For each texel (*i*, *j*) with *i* from trunc(*p*.x) − *r* up to but not including trunc(*p*.x) + *r*, and
   *j* likewise: *d* = distance from *p* to (*i*, *j*). Skip it if *d* > *r*.
4. If the texel already isn't 0, it becomes 255.
5. Else it becomes trunc(255 − 55 · *random* − 60 · *d* / *r*), with a new *random* from 0
   to 1 for each texel.

Texels past 63 go to the mask of the next cell north, east or north-east, if that
cell is loaded, and are lost otherwise.

The random numbers come from a generator that is seeded with the time since the computer
started, in milliseconds [oracle: spt-fo3-canopy-seeding], and that the rest of the game uses
too, so no two visits have the same mask. A library can use any generator.

### The mask map

A 256 × 256 texture over all loaded cells: [oracle: spt-fo3-canopy-map]

- With *n* × *n* loaded cells it covers a square with sides of *n* · 4096 units: the
  loaded cells exactly. With the default `uGridsToLoad` of 5 [game] that is 20,480
  units, 80 per texel, so the masks are drawn a little smaller than they are.
- It is cleared to 0 and the mask of each cell that has one is drawn on its
  cell's square, seen from straight above. The mask is read with the same filtering as the
  textures in *Reading it*: anisotropic where the graphics card can do that, otherwise linear.
  [oracle: spt-fo3-canopy-mask-filtering]
- When no loaded cell has a mask, there is no canopy shadow at all.

It is redrawn when the square of loaded cells has moved [oracle: spt-fo3-canopy-moves], before the
next picture outdoors [oracle: spt-fo3-canopy-redraw], and not each frame. The sun has no part in it.

### Reading it

With *q* the point's position, *S* the `iCanopyShadowScale` setting,
(*x₀*, *y₀*) the mask map's south-west corner and *size* its side:
[oracle: spt-fo3-canopy-coordinates]

- canopy texture coordinates = (*q*.xy / *s* + *sway*) / *S*
- mask map coordinates = ((*q*.x − *x₀*) / *size*, 1 − (*q*.y − *y₀*) / *size*)

Here *s* is the reference's scale, and *q* is the vertex after wind,
turned and moved with the reference **but not scaled**. For a tree with
scale 1, *q* is the world position. For any other scale the shadow is read
somewhere else than where the vertex is drawn. This looks like a mistake; an engine that doesn't
copy it uses the world position and *s* = 1.

The coordinates have no height in them: the picture is laid straight down,
wherever the sun is. It darkens a branch as much as the ground
below it. The canopy texture repeats and the mask map doesn't. Both are read with
anisotropic filtering, magnified and minified, if the graphics card can do that, and otherwise with linear;
between mipmaps it is always linear. [oracle: spt-fo3-canopy-filtering] Oblivion's are linear on any card.

### The sway

The picture moves with the time of day, not with the wind.
With *t* the time of day in game hours: [oracle: spt-fo3-canopy-sway]

- *angle* = *t* · 15 · 6.28318
- *sway* = (15 · sin(*angle*), 15 · cos(0.7 · *angle*)), in units

The game takes sine and cosine from tables with 512 steps to a turn, so each
is up to one step (0.0123) off. One turn of *x* takes 4 minutes of game
time.

### What it does to the light

*shadow* = 1 + mask · (canopy.rgb − 1), for each colour. On branches it
multiplies the sun's diffuse light and its highlight, not the ambient light and
not point lights (tree-lighting.md, *Formulas*). [oracle: spt-fo3-branch-pixels]

| Drawn thing | Canopy shadow |
| -- | -- |
| Branches | yes, under the conditions below. [oracle: spt-fo3-shadow-passes] |
| Leaves | never. [oracle: spt-fo3-shadow-passes] |
| Land and static objects | yes: their shaders have the same formula. [game] Seen on the land in Oasis: dark, irregular patches with `iCanopyShadowScale` 512, none with 0. [observed] |
| Grass | yes, as below |

Grass: colour = texture · (ambient + sun · (1 + *k* · mask · (canopy.rgb − 1))),
with *k* the `fCanopyShadowGrassMult` setting limited to 0 to 1. The coordinates are
those above with *s* = 1. [oracle: spt-fo3-canopy-grass] That *k* is this setting:
[oracle: spt-fo3-canopy-grass-strength]

A branch gets it when all of these hold: [oracle: spt-fo3-shadow-passes]

- it is outdoors, the canopy texture is loaded, and a loaded cell has a mask;
- the shader package isn't 1;
- `iCanopyShadowScale`, cut to an integer, isn't 0;
- the object's shader flag "non-projective shadows" is off. The game's code turns it on
  only for objects made while the player's own body is put together, so not
  for trees. [oracle: spt-fo3-canopy-new-properties]

### Settings

| Setting | Default | Effect |
| -- | -- | -- |
| `bDoCanopyShadowPass` `[Display]` | 1 | 0: the mask map isn't drawn. [oracle: spt-fo3-canopy-setting] |
| `iCanopyShadowScale` `[SpeedTree]` | 512 | units per repetition of the picture. [oracle: spt-fo3-canopy-coordinates] |
| `fCanopyShadowGrassMult` `[SpeedTree]` | 1 | strength on grass. [oracle: spt-fo3-canopy-grass] |

Defaults: [game]. The quality presets don't change them. [game]

## Shadows trees cast

When a reference is loaded, the game makes a projected shadow for it only if it is an
actor. [oracle: spt-fo3-shadow-casters] A tree gets none, so apart from the
canopy shadow it casts nothing on the land, on other objects or on itself.

One other way exists in the code. A placed light can be marked as casting shadows, and
what stands near it is then drawn into its shadow map. Branches are of a kind
that is drawn there. [oracle: spt-fo3-placed-light-casters] None of the 12,162 placed lights in
`Fallout3.esm` is marked, so it doesn't come up. [file]

## Actors' shadows on a tree

Each actor with a shadow has a light of its own, with a shadow map that only the
actor is in. A branch the light reaches is drawn once more for each such light
[oracle: spt-fo3-shadow-passes], and that pass darkens what is already there.
[oracle: spt-fo3-actor-shadow-states]

**When**: a branch gets one pass for each actor's light that reaches it, when
`bDrawShadows` (`[Display]`) is on and the shader package is 3 or higher,
indoors and outdoors. Leaves never get one. [oracle: spt-fo3-shadow-passes]
`bDrawShadows` is 0 by default and in the low preset, and 1 in medium
and high. [game]

**How**: the pass multiplies the picture by its colour. Depth test less or equal, depth not
written, no alpha test. [oracle: spt-fo3-actor-shadow-states]

**What**: with *P* the vertex after wind, *Q* the light's position, *radius* its
radius, and *t* the vertex in the light's projection:
[oracle: spt-fo3-actor-shadow-pixels]

1. *k* = clamp(|*P* − *Q*| / (*radius* / 2)).
2. *uv* = (0.5 + 0.5 · *t*.x / *t*.w, 0.5 − 0.5 · *t*.y / *t*.w), limited to 0 to 1.
3. Read the shadow map at *uv* and at *uv* + 0.01 / (15 · (1 − √*k*)), added to both.
   When *k* is 1 that is past the edge.
4. A read is in shadow when the vertex's depth less the value read is at
   least the bias: 0.0001953125 in packages 2 to 4 and 9 to 13, 0.001171875 in 6, 7
   and 14 to 19.
5. If either read isn't in shadow, the colour is 1. Else it is 1 − *D*, with
   *D* = 0.6 · strength · light colour · (1 − *k*²) · (1 − clamp(*N* · *V*)) · texture alpha.
   *N* is the vertex's normal and *V* the direction the light looks in, so the
   shadow fades on faces turned away from the light. The texture is the bark, and strength is a number the
   game gives with the light's colour.

## The flag that turns highlights on

tree-lighting.md says a branch has highlights when its normal map has an alpha
channel or a shader flag is set. That flag is "environment mapping". Of the
32 flags it is the only one that brings highlights with a DXT1 normal map, and a new
branch doesn't have it. With the flag "eye environment mapping" the game leaves highlights as
they were, off in that oracle, whatever the normal map; a new branch doesn't have that one
either. [oracle: spt-fo3-highlight-flags]

It comes from the shader flags stored in a model file, or from the
game's conversion of an ordinary material for other objects. A tree's branches are
made in neither way, and nothing found in the code sets it on one afterwards.
[decompiled] [hypothesis] So on a tree, only the normal map's format counts.

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| BNAM 200 on one side; just above 200 on both | no mark; a mark | [oracle: spt-fo3-canopy-trees] |
| Scale 0.53, 1.28 and 2.5 | radius cut to an integer | [oracle: spt-fo3-canopy-trees] |
| Radius 0, 1024 and above | 300, 1024, 300 | [oracle: spt-fo3-canopy-mask] |
| 800 with scale 1.28 | radius 1024 | [oracle: spt-fo3-canopy-trees] |
| Radius below 64 | no texel | [oracle: spt-fo3-canopy-mask] |
| Radius 192 at *x* or *y* = 180, and at 192 | nothing; a full disc | [oracle: spt-fo3-canopy-mask] |
| Two trees whose discs overlap | 255 where they do | [oracle: spt-fo3-canopy-mask] |
| A disc over the north or east edge | goes on in the next cell; lost if it isn't loaded | [oracle: spt-fo3-canopy-mask] |
| Indoors, and NNAM missing or empty | no mark | [oracle: spt-fo3-canopy-cells] |
| Several grid sizes, and no cell with trees | area and squares exact; no canopy shadow | [oracle: spt-fo3-canopy-map] |
| Sway over the day | within one table step | [oracle: spt-fo3-canopy-sway] |
| A turned, moved tree with scale 1 and others | coordinates within 2e-5 | [oracle: spt-fo3-canopy-coordinates] |
| Grass with several strengths | within 1e-6 | [oracle: spt-fo3-canopy-grass] |
| Each condition for each shadow switched on its own, on branches and leaves | the passes above | [oracle: spt-fo3-shadow-passes] |
| An actor's shadow: near, far, both biases, one read in shadow and both | within 1e-5 | [oracle: spt-fo3-actor-shadow-pixels] |
| Each shader flag alone | one brings highlights with DXT1, one prevents them with DXT5 | [oracle: spt-fo3-highlight-flags] |

## Open questions

- On the screen the canopy shadow was only looked for on the land in Oasis. Its shadow on
  branches, the size of the patches and that they don't follow the sun come from the code and data.
- The canopy shadow is also left out in two of the game's drawing modes
  ([oracle: spt-fo3-shadow-passes], `scene_mode` 1 and 3). What they are for isn't known.
- An actor's shadow is also left out of a branch in one of the game's first five drawing modes
  ([oracle: spt-fo3-actor-shadow-modes], number 2). What it is for isn't known either.
- The strength in an actor's shadow: how the game chooses it, and how
  it places the actor's light. That is general rendering, not tree code.
- Whether an add-on or a script marks a placed light near a tree as casting shadows.
