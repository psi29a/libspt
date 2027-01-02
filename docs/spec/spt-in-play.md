# Trees in play: what the games do around a grown tree

|  |  |
| -- | -- |
| Specification version | 21 |
| Games | Oblivion, Shivering Isles, Fallout 3 |

What Oblivion and Fallout 3 do with a `.spt` tree outside the tree's own
growth: which tree a placed reference shows, what the game's tree record
changes before growth, how leaves and branches are drawn, and how the engine
animates wind. [spt-growth.md](spt-growth.md) covers growth itself and
*What the games set before growth* there covers size and LOD distances; this
document carries on from there.

## Who needs what

Most of this document is work for the engine: it needs the game's plugins, the
placed references, the camera or a renderer, which a library that grows trees
doesn't have. The table says which part is whose. An engine that uses the
library reads both columns.

| Section | The library | The engine |
| -- | -- | -- |
| What the games ask of the library | grows only the parts asked for | sets it up once, asks for branches and leaves only |
| One grown tree per tree record |  | shares a grown tree between its references |
| The tree record's values | takes them as input before growth | reads them from the plugins and the INI |
| Textures | gives the names in the file | finds the files |
| Drawing branches, Drawing leaves | gives positions, normals, colours and leaf cards | draws them |
| LOD in play | gives each LOD's geometry, and which LODs show at a distance (spt-growth.md, *Choosing LODs*) | sets the distances, draws the LODs and the last billboard |
| Distant billboards, with the `.lod` and `.cmp` files | nothing: no `.spt` file is read | all of it |
| Collision and physics | gives the file's collision objects, and can work out the trunk's capsule from the grown tree | reads the collision NIF, gives the shapes to its physics |
| Wind in the engine | gives each vertex its wind values, and can work out the phases and angles from the wind and the time | passes in its wind and time, moves the vertices |

## Versions

| Version | Change |
| -- | -- |
| 1 | First version |
| 2 | Distant billboards: placement, lighting, fog, fade, alpha test and mipmap bias |
| 3 | Oracles for the physics shapes and the billboards' sizes, fade and cells, and Fallout 3's for growth in play; the alpha test of grown trees; trees are shared by record, not by file; leaf vertices, texture names, wind over time and wind on turned trees |
| 4 | Oracles for the billboards' blending, mipmap bias and city settings, the stand-in, the record's values, texture names and shared trees; when the stand-in comes and goes; which lights rule out the second mipmap bias; whose names rock and rustle are; corrected: branch dimming does show, and distant trees in four worldspaces have a light direction of their own; which precision applies in play |
| 5 | A billboard when the camera looks straight up or down |
| 6 | Corrected: a leaf's shade isn't capped at 0.99; only a green of 255 becomes 0.99 |
| 7 | Corrected: the LOD's alpha test is for leaves, not for branches. New: a stand-in billboard whose reference has lost its flag |
| 8 | Corrected: the games do use the record's sixth value, for the tree's shadow. Oracles for the order of the change from billboard to grown tree, and for the "visible when distant" flag in savegames |
| 9 | Corrected: the settings of the leaves' wind in Oblivion, which `Oblivion.esm` overrides. What becomes of leaves on turned trees, seen in the game. New: the billboard a grown tree becomes far away |
| 10 | The rock and rustle of single leaves, leaning trees and near lamps, measured in both games; the order of a reference's rotations. An oracle for the billboard a grown tree becomes |
| 11 | The billboard a grown tree becomes: when it is drawn next to the last leaves, how it turns, which way its picture and its normal face. Oracles for that in both games |
| 12 | At which distances the billboard replaces the shipped trees, and how light falls on it |
| 13 | The shape that makes trees stop the player: a capsule from the trunk or the body of a NIF, checked in both games, also on scaled and leaning trees |
| 14 | The two kinds of mesh in the trees' collision NIFs, and their units |
| 15 | The games move the mesh of a collision NIF by its body's translation |
| 16 | Where the 0.85 in the light on a grown tree's billboard comes from, and when it doesn't apply. Corrected: the stand-in billboard gets it too |
| 17 | Oblivion's `.cmp` files: which worldspaces have distant trees at all, and which cells have other distant objects. Who needs which section |
| 18 | The flags for trees and distant land in a `.cmp` file, seen in the game; where the fog ends without distant land |
| 19 | What the texture flip setting does, and that it reaches the branches |
| 20 | The flipped bark seen in both games, and that only *v* changes; the precision of both games' threads and trees, watched in the games |
| 21 | Corrected: the distances at which the billboard replaces the grown tree, now for every shipped tree and with the games' approximate square root. Seen in both games, tree by tree and the same both ways. One distance per tree for an engine without the fade |

## Sources

Tags as in [README.md](README.md). In this document:

- **[decompiled]**: read in the games' executables.

- **[game]** for shaders: read in the games' compiled shaders
  (`Data\Shaders\shaderpackage*.sdp`), and checked by evaluating the
  compiled instructions against the formulas given here on random inputs.

- **[oracle: spt-record-dimming]**: the game's growth run with the record's
  branch and leaf dimming written in, for all 149 shipped trees.

- **[oracle: spt-in-play-arrays]**: the game's whole setup before growth
  (spt-growth.md, *What the games set before growth*, with branch dimming 0.5
  and leaf dimming 0.7, the values of most Oblivion records), then branch
  positions and colours and LOD-0 leaf centres, cards, colours and normals.

- **[oracle: spt-fo3-in-play-arrays]**, **[oracle: spt-fo3-record-dimming]**:
  the same runs in Fallout 3.

- **[oracle: spt-billboard-size]**: which widths and heights get a billboard,
  and its corners.

- **[oracle: spt-last-lod-billboard]**: the corners of the billboard a grown tree becomes,
  for the same widths and heights, before it is turned upright: *x* across, *y* up.

- **[oracle: spt-last-lod-turning]**, **[oracle: spt-fo3-last-lod-turning]**: each game making
  that billboard and turning it to a camera, for trees that stand upright, turned and leaning.
  `rotation_ab` is the tree's axis *b* along the world's axis *a*. Corners, texture coordinates
  and normal are as drawn, in the world.

- **[oracle: spt-last-lod-light]**, **[oracle: spt-fo3-last-lod-light]**: each game choosing how to
  draw that billboard and a plain object, without a lamp and with a black one, and the shader it chooses run
  on a white texture. `height` is the sun's, in degrees above the plane the normal stands on; `light_clamped` is from packages 2 to 9,
  `light_high_range` from 10 to 19.

- **[oracle: spt-physics-shapes]**, **[oracle: spt-fo3-physics-shapes]**: each
  game building its physics shape for a shipped tree with an added block
  12000, grown at 10 times its size. `sizes` and `positions` are as in the
  file, objects separated by spaces; `shape_numbers` are floats as bits.

- **[oracle: spt-billboard-light]**: Oblivion's own set-up of the light, then
  its compiled billboard shaders, evaluated on 200 chosen inputs.

- **[oracle: spt-billboard-view]**: the same vertex shader's corner for three
  headings, with the horizontal part of the view from 1 down to 10⁻¹² long.

- **[oracle: spt-billboard-fade]**, **[oracle: spt-billboard-cells]**:
  Oblivion's distant grid, run on chosen settings, fogs and cells.

- **[oracle: spt-billboard-alpha-test]**: the alpha test Oblivion's code sets
  up for the stand-in billboard.

- **[oracle: spt-billboard-blending]**, **[oracle: spt-billboard-mipmap-bias]**,
  **[oracle: spt-billboard-passes]**: Oblivion's code making the billboards'
  blending and alpha test per shader model; its drawing code run with a
  Direct3D device that records every sampler setting; and its choice of
  drawing passes for a plain object, a stand-in and a tree branch.

- **[oracle: spt-billboard-stand-in]**: Oblivion starting to load a tree and
  putting it in place, for every state of its reference.

- **[oracle: spt-billboard-city]**: the distant grid in worldspaces with and
  without a parent, with both sets of settings.

- **[oracle: spt-distant-cells]**, **[oracle: spt-distant-cells-parent]**: Oblivion
  reading made-up `.cmp` files (or none), then its distant grid choosing what to load
  for each cell, also in a worldspace with a parent. The loaded square is 5 cells
  wide, the grid reaches 8 cells from the centre and the trees 5; `asked_when_trees_reach_it`
  is what it asks for next when the trees' range grows to the whole grid.

- **[oracle: spt-distant-cells-file-sizes]**: the same reader given the first bytes of
  one file, or a few too many. `ends` is 0 where it still read after a million
  instructions.

- **[oracle: spt-distant-cells-entries]**: which entries of a made-up `.lod` file
  each kind of request takes.

- **[oracle: spt-fog-without-distant-land]**: Oblivion setting the fog outdoors at noon from a
  made-up weather, with and without distant land and with three sets of view distance settings.
  `view_share` is `fNoLODFarDistancePct`.

- **[oracle: spt-record-values]**, **[oracle: spt-texture-paths]**,
  **[oracle: spt-tree-sharing]**, and the same names with `spt-fo3-`: each
  game's code taking the record's values and INI overrides, naming a tree's
  textures, and answering a series of requests for trees.

- **[oracle: spt-lod-alpha-test]**, **[oracle: spt-fo3-lod-alpha-test]**: each
  game's code giving a series of alpha-test values to a part of a grown tree, with
  the test on as leaves have it.

- **[oracle: spt-part-alpha-test]**, **[oracle: spt-fo3-part-alpha-test]**: the
  same for a branch part and a leaf part as each game makes them.

- **[oracle: spt-stand-in-replaced]**: Oblivion putting a grown tree in place, by
  what the reference showed and whether it has the flag. `attached` is what is
  drawn then, `asked_for_again` whether the tree is loaded once more.

- **[oracle: spt-billboard-hand-over]**: Oblivion's steps, in order, when the
  loaded square moves, with one tree in each of nine cells. Updating the billboards,
  loading a cell's land and queueing a tree were only recorded, not run.

- **[oracle: spt-saved-reference-flags]**: flags of a placed reference before and
  after Oblivion reads the flags in a savegame.

## What the games ask of the library

- At start, once for all trees: four wind matrices; the billboard counted
  as an extra LOD (spt-growth.md, *Choosing LODs*); the texture flip setting
  on. [decompiled] It negates *v* on every branch vertex and on leaves with a quad in
  10002 (spt-growth.md, *Vertices* and *Texture coordinates*), and in 10003
  (spt-format.md). The library does this, and an engine doesn't negate them again; for
  leaves it may still turn the texture over (*Textures*).

  In Oblivion it looks like this: on a shipped tree with a made-up bark, arrows that
  point to the top of the picture point up the trunk and toward the branches' tips.
  With every texel of the normal map leaning to green above 0.5, the trunk is dark under
  the noon sun, and below 0.5 it's bright: the binormal points down the trunk, as the
  grown one does. So only *v* is negated and the binormal stays as it is. In Fallout 3 the
  arrows point up as well; the normal map wasn't tried there. [observed]

- Per tree, branch geometry (each branch LOD) and leaf geometry (each leaf
  LOD) only. Neither game asks for frond geometry or for the library's own
  billboard geometry, so fronds (which no shipped tree grows anyway) and
  field 10003 never show in play. [decompiled]

- The collision objects (block 12000) and the user data string (19002), for
  the games' physics (below). [decompiled]

## One grown tree per tree record

- A placed tree gets its seed as *The tree's seed* in spt-growth.md says:
  from the record's seed list, by the reference's seed byte or a random
  pick. [decompiled]
- The games keep at most one grown tree per tree record. The first reference
  that needs the record's tree has it grown with its seed. Every later
  reference of the same record shows that same tree, even when its own seed
  is different. Both games do this. [oracle: spt-tree-sharing]
  [oracle: spt-fo3-tree-sharing] That lasts for as long as the game keeps the
  tree. [decompiled]
- The thread that asks first grows the tree, and its arithmetic decides the
  result (spt-growth.md, *The x87's precision in the games*). The loading
  threads, which grow the trees of queued references, compute at 53 bits. The
  main thread computes at 24. A reference that is loaded straight away has its
  tree grown on the thread that loads it, which can be the main thread. In
  Oblivion 24 bits give 28 of the 149 files another number of vertices or
  leaves. So one record can look slightly different from one visit
  to the next. Which thread does what is read from the code, and the precisions
  partly from public documentation. [decompiled] [docs] In the running games the
  precisions are these, and every tree seen was grown at 53 bits (spt-growth.md).
  [observed]
- The wind of both games runs on the main thread, and in Oblivion so do the
  choice of LODs and the leaf cards. So for Oblivion the 24-bit rows of
  [oracle: spt-wind-driver] and [oracle: spt-lod-level] are the ones that apply
  in play. [decompiled] [docs]
- Trees are kept by record, not by file: two records that name the same file
  have a tree each, grown with their own seeds. [oracle: spt-tree-sharing]
  [oracle: spt-fo3-tree-sharing]
- So in play, a record's references don't vary in shape, only in where they
  stand, how they turn and how they are scaled. Which seed wins depends on
  which reference loads first. [decompiled]

## The tree record's values

The tree record (TREE) has a block of eight 32-bit values (CNAM) and two
floats (BNAM). [game] Before growth the games apply four of them; each
also has an INI override in `[SpeedTree]`, used when it is in range, else
the record's value. [oracle: spt-record-values]
[oracle: spt-fo3-record-values]

| Record value (CNAM) | INI override, valid range | What it changes | Sources |
| -- | -- | -- | -- |
| 1st float | `fTreeForceCS`, 0 or more | the leaf normals' bend toward the card's corner (*Leaf drawing*, *b*) | [decompiled] [game] [oracle: spt-record-values] |
| 2nd and 3rd float | `fTreeForceMinBudAngle`, `fTreeForceMaxBudAngle`; both used only when 0 ≤ min ≤ max ≤ 90, else both from the record, which must then satisfy the same | nothing: stored with the tree and never read | [decompiled] [oracle: spt-record-values] |
| 4th float | `fTreeForceBranchDimming`, 0 to 1 | the branch colours (below) | [decompiled] [oracle: spt-record-dimming] |
| 5th float | `fTreeForceLeafDimming`, 0 to 1 | replaces field 3010 (leaf shading amount) before growth | [decompiled] [oracle: spt-record-dimming] |
| 6th value (an int) | none | the radius of the tree's canopy shadow ([tree-shadows.md](tree-shadows.md), [fo3-tree-shadows.md](fo3-tree-shadows.md)) | [oracle: spt-canopy-radius] [oracle: spt-fo3-canopy-trees] |
| 7th float | none | leaf rock speed (*Leaf drawing*) | [decompiled] |
| 8th float | none | leaf rustle speed (*Leaf drawing*) | [decompiled] |

Both ends of a range belong to it. A value outside its range is ignored: the
tree keeps what the file gives. [oracle: spt-record-values]
[oracle: spt-fo3-record-values] The INI defaults are all −1, so the record's
values apply. [decompiled]
`fTreeForceLLA` and `fTreeLODExponent` (`[SpeedTree]`) and the game setting
`fTreeWindVariance` exist but nothing reads them. [decompiled]

### Branch colours

Branch vertices carry a colour (spt-growth.md, *Vertices*), white when branch
dimming is 0, which is what the file alone gives. With branch dimming *d*
each ring of a branch gets the grey rounded(*d* · *s* + (1 − *d*)), packed as
in spt-growth.md (*Packing a colour*, without a shade), where *s* depends on
the ring's *x* (the section's position along the branch, *xₖ*):
[decompiled] [oracle: spt-record-dimming]

- On a branch of level 1 or more: *p* is the branch's position factor
  (spt-growth.md, *Children*: the value that starts at the parent's and
  is squared for the trunk's children); *s* = rounded((1 − *p*) · *x* + *p*).
- On the trunk: *p* is 0 for the first ring. For the others, *p* is 1 when
  *x* is below field 6010 of the trunk's level, else rounded(−6010 / (1 −
  6010)), the division in double. Then *s* = rounded((1 − *p*) · *x* + *p*),
  and squared: *s* = rounded(*s* · *s*).

So a trunk is at full brightness up to where its first children may start
and darkest (1 − *d*) there, brightening again to the top; a field 6010 of 1
divides by 0. [decompiled]

The colour does show in play. Both games copy its green byte / 255 into each
branch vertex, next to the wind weight and the wind matrix, and always turn its
use on. [decompiled] The shaders multiply the branch texture by it (*Drawing
branches*). [game] It is seldom 1 all over: every tree record of `Oblivion.esm`
and `Fallout3.esm` has a branch dimming of 0.2, 0.3 or 0.5. [file]

## Textures

- The library hands texture names out without their folders: the part of
  2000 and of each 4003 after the last slash, forward or backward (the files
  hold the authors' full paths). [decompiled] For 4003: \[oracle:
  spt-leaf-drawing\] [oracle: spt-fo3-leaf-drawing]
- Branches: `Textures\Trees\Branches\` followed by that name with its last
  three characters replaced by `dds`, whatever they are: `bark.targa` becomes
  `bark.tadds`. [oracle: spt-texture-paths] [oracle: spt-fo3-texture-paths]
- Both games also use a normal map for the branches, named after that path by
  the rule they have for any object: without the extension, cut at the last
  underscore of the file name if there is one, then `_n` and the extension,
  with `Data\` in front unless the path starts with a backslash, a drive or
  `data`. So `Pine_Bark.dds` looks for `Pine_n.dds`. Fallout 3's tree code
  loads it itself; in Oblivion the general shading set-up does.
  [oracle: spt-texture-paths] [oracle: spt-fo3-texture-paths] [decompiled]
- Leaves: one texture for the whole tree, `Textures\Trees\Leaves\` followed
  by the tree record's ICON as it is; the file's leaf texture names are not
  loaded. [oracle: spt-texture-paths] [oracle: spt-fo3-texture-paths]
  The leaf texture coordinates (spt-growth.md, *What the games hand out*)
  place each card on it. [decompiled] [game]
- When the tree's leaf maps don't all name the same texture, the engines
  turn the texture over: vertex *k* of a leaf gets (*uₖ*, *v*₃₋ₖ) instead of
  (*uₖ*, *vₖ*). The names are compared without their folders and byte for
  byte, so capitals and the extension count: `Leaves.tga` and `leaves.tga`
  differ, and so do `Leaves.tga` and `Leaves.dds`. \[oracle:
  spt-leaf-drawing\] [oracle: spt-fo3-leaf-drawing] 138 of the 149 shipped
  trees have names that differ. One of them,
  `obl/treems14willowoakyoungsu.spt`, differs only in the extension; none
  differs only in capitals or only in the folder. [file]

## Drawing branches

The engines copy the branch geometry for each branch LOD, replacing any NaN
normal (spt-growth.md, *Vertices*) with (0, 0, 1). [decompiled] They leave out the
vertices that the LOD's strips don't use. [oracle: spt-branch-texture-flip]
[oracle: spt-fo3-branch-texture-flip] Each branch
vertex is moved by wind on the GPU: with *P* the position, *w* the wind
weight and *M* the vertex's wind matrix (spt-growth.md, *Branch wind data*):
*P* + (*M* · *P* − *P*) · *w*. [game]

Branches are lit the way both games light any other object with per-pixel
lighting: the branch shading is built on the games' general lighting shader,
and only the vertex step (the wind above) is the tree's own. [decompiled]
[game] So, per pixel, with the normal map in the tangent space the library
hands out (its normal, tangent and binormal per vertex):

- an ambient pass: the branch texture times the ambient colour;
- the sun: the branch texture times (the normal-map normal · the light
  direction, clamped to 0…1) times the light's colour, added to the ambient;
- each nearby point light likewise, with the light's attenuation, and a
  specular term from the normal map's alpha;
- fog, and on cards that have them, shadows, by the same rules as every
  other object. [game]

In every pass that uses the branch texture, the texture is first multiplied by
the green byte / 255 of the vertex's colour (*Branch colours*). [game]
[decompiled] tree-lighting.md has the formulas. The normal map is the one
*Textures* names. 44 of the 46 branch textures Oblivion ships have one; no
shipped name has an underscore. [game] Without one, Oblivion uses a flat
normal map. [decompiled]

## Drawing leaves

The engines build their own leaf meshes from the leaf geometry of each leaf
LOD: [oracle: spt-leaf-drawing] [oracle: spt-fo3-leaf-drawing]

- four vertices per leaf, all at the leaf's centre with the leaf's normal;
- per vertex, four numbers: the leaf's wind weight; 4 × its wind matrix;
  *corner* + 4 × *card* + *h*, with *corner* the vertex's corner of the card
  (0 to 3; the four vertices take corners 2, 3, 0, 1 in that order), *card*
  the leaf's card byte (spt-growth.md, *What the games hand out*) and *h*
  the leaf's shade, below; and the LOD's size factor rounded(LOD · 9009 +
  1), as in spt-growth.md (*Leaf LOD*, merging);
- texture coordinates: vertex *k* (0 to 3) gets the leaf's *k*-th pair, or
  the turned-over pair (*Textures*). So the numbering differs from the
  corners': vertex 0 has corner 2 and texture pair 0;
- two triangles per leaf: vertices 3, 1, 2 and 0, 1, 3 of the four.

**The shade** *h* is rounded(green / 255), with *green* the second byte of the
leaf's colour, except for a green of 255, which gives 0.99 instead of 1. That
isn't a cap: 253 and 254 stay 253/255 and 254/255 (0.992 and 0.996), so a leaf
with green 254 is slightly brighter than one with 255. A 1 would move the
number on to the next corner, anything less doesn't. The third number is
rounded(*corner* + 4 × *card* + *h*). [decompiled] [oracle: spt-leaf-shades]
[oracle: spt-fo3-leaf-shades]

The shader also gets the corners of every card at LOD 0 (spt-growth.md,
*Corners*, with *S* = 1), four per card in card order, 48 in all. With the
games' leaf group count (spt-growth.md: 2 groups for three leaf maps or
fewer, else 1) a tree with up to six maps has at most 12 cards, which is
what fills those 48. [decompiled]

A tree with more maps has more than 12 cards, and the engines copy only the
first 12; with fewer, the rest are zeros. The shader still looks up the
corner by its index, so a leaf on card 12 or later reads constants that
aren't card corners, and what it draws can't be told from the tree code.
[decompiled] No shipped tree has more than six maps. [file]

*R* and *U* are the camera's right and up vectors in the world, but the
shader uses them in the tree's own space, before the reference's rotation
and scale. [decompiled] [game] On a reference without rotation the cards
face the camera. On a turned or leaning one the cards turn with it: they
face the camera's direction turned by the reference's rotation. Their backs aren't
drawn, so a tree turned about the vertical by an angle *t* against no rotation has leaves that
are narrower by cos *t*, and past 90° **almost no leaves at all**: seen in Oblivion at 40°,
60°, 80°, 95°, 100°, 200° and 300°. [observed] The engines
give a tree its reference's full rotation, as they do any other object
(checked in Oblivion). [decompiled] In `Oblivion.esm` 16,527 of the 141,612
placed trees lean (bushes, 25 records, most by 5° to 45°) and 3 are turned
about the vertical; in `Fallout3.esm` none of the 39,811 has any rotation.
[file] The light's direction and position, unlike the camera's vectors, are
brought into the tree's space first. [decompiled] Trees leaning by 30°, and one leaning about
both axes and turned, look in both games as these rules draw them, leaf by leaf. Cards
that face the camera don't fit. [observed]

A reference's three angles (*x*, *y*, *z*) take a point *P* of the tree to
*Rₓ*(−*x*) · *R*ᵧ(−*y*) · *R*\_z(−*z*) · *P*, with *P* a column and *R*(angle) the usual
counterclockwise turn about that axis. [observed]

The leaf shader computes, per vertex, with *c* the card corner of index
⌊*corner* + 4 × *card* + *h*⌋ (so *h* never changes the corner) scaled by
the LOD's size factor, *R* and *U* the camera's right and up vectors, *z* =
*corner* + 4 × *card* + *h*: [game]

1. Rock angle *a* = *A*ᵣ · *S*ᵣ · sin(π (*z* / 48 + *T*ᵣ)); rustle angle
   *b* = *A*ᵤ · *S*ᵤ · sin(π (*z* / 48 + *T*ᵤ)). *A* are the engine's rock
   and rustle amounts, *T* their times (*Wind in the engine*), *S*ᵣ field
   21001 and *S*ᵤ field 21000. The names are the engines' own, from their
   shaders. [game] The editor calls the fields the other way round (21000
   rock, 21001 rustle; spt-format.md), but this is how both games use them.
   [decompiled] The rock turns the card in its own plane, the rustle turns it
   about the tree's vertical axis.
2. The corner turned by the rock: *c*′ = (cos *a* · *c*ᵧ − sin *a* · *c*\_z,
   sin *a* · *c*ᵧ + cos *a* · *c*\_z).
3. *R* and *U* each turned by the rustle in their first two components:
   (cos *b* · *v*ₓ − sin *b* · *v*ᵧ, sin *b* · *v*ₓ + cos *b* · *v*ᵧ, *v*\_z).
4. Position: the leaf's centre + *c*′₀ · *R*′ + *c*′₁ · *U*′; then moved by
   wind as branches are.
5. Lighting: normal = normalised(*c* / |*c*| · *k* + leaf normal), |*c*| over
   all four of the corner's components and *k* the record's first value;
   light = clamp(normal · light direction, 0, 1) · diffuse · sun dimmer +
   ambient; its red, green and blue are multiplied by *h*.

Per pixel, a leaf is the leaf texture's colour times that light, with the
texture's alpha; one variant then blends toward the fog colour. [game]

The shaders compute sin(π *x*) through a fraction: Fallout 3 as
sin(2π · frac(0.499999583 · *x* + 0.5) − π), Oblivion as cos(2π ·
frac(0.499999553 · *x* + 0.25) − π) with a polynomial for the cosine; the
scale just below 0.5 makes the angle drift slightly as *x* grows. [game]

Films of one tree in each game, in a steady wind, agree with steps 1 to 4 leaf by leaf. The
amounts come out within 4 % and the two times advance as *Wind in the engine* says, each
game with its own settings and not with the other's. [observed]

## LOD in play

Each frame the engines set the tree's camera to the viewer and choose the
tree's LOD as spt-growth.md (*Choosing LODs*) says, with the near and far
distances of *What the games set before growth*; with the INI setting
`bForceFullLOD` (`[SpeedTree]`, default off) they set LOD 1, the highest
detail, instead. [decompiled]

Each part comes with an alpha-test value *a* (84 to 255, spt-growth.md,
*Choosing LODs*). Both games use it the same way:
[oracle: spt-part-alpha-test] [oracle: spt-fo3-part-alpha-test]

- *a* = 255: the part isn't drawn.
- Otherwise a leaf pixel is kept when its alpha is **greater than** *a* (of 255).
  Nothing is blended, so two leaf LODs that fade into each other are both
  drawn with alpha tests only. [oracle: spt-lod-alpha-test] \[oracle:
  spt-fo3-lod-alpha-test\]
- **Branches have no alpha test**: with any *a* below 255 the whole part is drawn.

**The last LOD is a billboard of the games' own.** The games count a billboard as one LOD more
(*What the games ask of the library*). Where the choice falls on it, the tree has no
branches and no leaves, and the engine draws a flat picture instead, with that LOD's
alpha-test value. [decompiled] Seen in Fallout 3. [observed]

- It is the square and the texture of *Distant billboards* below, with side *H* of the record's
  BNAM (1400 when *H* ≤ 0), but every tree has one: the limits on *W* and *H* don't apply. It
  isn't the library's own billboard. In Oblivion: [oracle: spt-last-lod-billboard]
- **When:** the games switch it by itself, with the alpha-test value the library gives its LOD, and
  not at all when that value is 255. So while the last leaf LOD fades out, both are drawn, each with
  its own value, and the branches too. [decompiled] The value is that of the fade in spt-growth.md
  (*Choosing LODs*), and *A* in spt-format.md (*10003*). [oracle: spt-library-billboards]
  [oracle: spt-fo3-library-billboards] Once it is the only LOD the value is 84.
- **Where it turns:** about the **tree's own** up axis, toward the camera's **position**, not
  against the direction the camera looks in (which is what distant billboards do). With *d* the
  camera's position minus the tree's, in the tree's own axes, it faces (*d.x*, *d.y*, 0). The
  reference's turn about that axis so makes no difference, a leaning tree's billboard leans
  with it, and the reference's scale applies. [oracle: spt-last-lod-turning]
  [oracle: spt-fo3-last-lod-turning] Seen in Fallout 3 with turns of 0°, 45°, 90° and 180° and
  scales 1 and 1.5. [observed]
- With the camera exactly above an upright tree, where (*d.x*, *d.y*) is (0, 0), it faces the tree's +*y*. A leaning
  tree with the camera straight above follows the rule before. [oracle: spt-last-lod-turning]
  [oracle: spt-fo3-last-lod-turning]
- **Its picture** is mirrored like a distant billboard's: texture coordinate *u* is 1 on the left
  as seen from the camera and 0 on the right, *v* is 0 at the top. The foot of the square is at the
  tree's position, half of it to each side. [oracle: spt-last-lod-turning]
  [oracle: spt-fo3-last-lod-turning]
- **Its normal** doesn't point at the camera but along the tree's up axis, at all four corners.
  [oracle: spt-last-lod-turning] [oracle: spt-fo3-last-lod-turning]
- **It is lit like flat ground**: ambient + 0.85 · sin(*height*) · sun, times the texture, with *height* the light's angle
  above the horizon and nothing from a light below it. The side the light comes from doesn't matter.
  Measured in rooms of both games without high dynamic range, at nine heights from −30° to 90° and
  from four sides, within 0.01 of the sun's light, with a light of 200 of 255 and in Oblivion also with 50 and 100. [observed]
- **The 0.85 is a number in a shader of its own.** Both games mark this billboard as a tree's, and draw what is
  marked so with a shader that is the one for plain objects, but for the sun's light times 0.85. The ambient light stays whole.
  Shader packages 2 to 9 limit the sum to 1, 10 to 19 don't, and the 0.85 is the same in all. There is no setting for it.
  [oracle: spt-last-lod-light] [oracle: spt-fo3-last-lod-light]
- **With a lamp that reaches the billboard the 0.85 is gone.** It is then drawn like any plain object, with the whole sun,
  plus what the lamp adds. [oracle: spt-last-lod-light] [oracle: spt-fo3-last-lod-light] Seen in Oblivion with a sun of 200
  at 30°: 85 without the lamp, and 115 with one that alone gives 15. [observed]
- That is rare in play. Oblivion leaves out lamps that are small for their distance: with the tree 9500 units away, lamps with a
  radius of 3000 and 4000 next to it changed nothing, one of 8000 did. With the tree 4000 away the one of 3000 lit its leaves.
  [observed] The rule for that wasn't looked for. An engine can always use 0.85.
- The grown tree needn't be as large as *H*. Fallout 3's WhiteOak01 is about 1115 units high with
  the seed used, its billboard 755 of 768, so it shrinks by a third at the change. [observed]

Both games come this far with the settings they ship, in the land around the player that is
fully loaded. That is five cells of 4096 units each way (`uGridsToLoad`), so at least 8192 units
along each axis.

**At which distance.** The billboard shows with the last leaves and the branches from (1 − *λ*) = *n* / (*n* + 1) − 9003
to *n* / (*n* + 1) + 9003, with *n* = 9011, and alone after that (spt-growth.md, *Choosing LODs*).
*λ* comes from √̃, the games' approximate square root, which is up to 6 % above the real one. **So the real
distance is smaller than the formula seems to say**: near + (far − near) · (1 − *λ*) has to be put back through √̃. Done that way
for every shipped tree, with the settings the games ship: [file] [oracle: spt-lod-choice] [oracle: spt-fo3-lod-choice]
[oracle: spt-lod-level] [oracle: spt-fo3-lod-level]

| Game | Trees | The billboard starts to appear at | It is alone from |
| -- | -- | -- | -- |
| Oblivion | 113 | 5571 to 7497 units | 7153 to 8880 |
| Shivering Isles | 26 | 4552 to 7293 | 5594 to 8621 |
| Fallout 3 | 10 | 4989 to 5950 | 6015 to 7200 |

Seen in both games, with copies of a tree at many distances and a billboard of one plain colour. The camera's position was read
from the running game. [observed]

- The edges are where the table under *Test cases* says, within the 6 to 20 units between two pictures.
- Each placed tree changes by itself, by its own distance to the camera, also among copies of one record next to each other.
- Going away and coming back give the same picture at the same place. Nothing is remembered.

An engine that wants one distance without a fade can take the middle, where (1 − *λ*) = *n* / (*n* + 1):

| Leaf LODs in the file (9011) | Oblivion, Shivering Isles | Fallout 3 |
| -- | -- | -- |
| 1 | 5099 units | no such tree |
| 2 | 6605 | 5546 |
| 3 | 7497 | 6144 |
| 4 | 7985 | 6605 |

So in Oblivion a few trees near the border of the loaded land go before their grown form has
faded out.

## Distant billboards

The record's BNAM holds two floats, *W* and *H*. [game] Oblivion gives a
tree a flat billboard for its distant land only when neither 0 < *W* ≤ 200
nor 0 < *H* ≤ 350 holds. So a width or height of 0 or less counts as a large
one. [oracle: spt-billboard-size] The billboard is a square of side
*H* (1400 when *H* ≤ 0), standing on its base and centred: corners (−*H*/2,
0), (−*H*/2, *H*), (*H*/2, *H*), (*H*/2, 0) across and up, with texture
coordinates (1, 1), (1, 0), (0, 0), (0, 1), and the texture
`Textures\Trees\Billboards` followed by the record's model path (MODL, which
starts with a backslash) up to its first dot, also one in a folder's name, then
`.dds`; a path without a dot gets no extension. [oracle: spt-texture-paths]
[oracle: spt-fo3-texture-paths] [oracle: spt-billboard-size] [game]

The rest of this section is Oblivion's. Fallout 3's distant trees are in
[fo3-distant-trees.md](fo3-distant-trees.md); they are not `.spt` trees.

### Placement

Placed trees come from `DistantLOD\<worldspace>_<x>_<y>.lod` in the meshes
archives, one file per cell. All numbers are little-endian. An int, the number
of tree types; then per type an int, the form ID of its record, an int *n*,
*n* × 3 floats (positions), *n* × 3 floats (rotations) and *n* floats (scales,
in percent). Some Shivering Isles files have bytes after the last type.
[file]

The billboard ignores the rotation. [decompiled] Its corner (*a* across,
*u* up) goes to, with *s* = scale / 100, (*x*, *y*, *z*) the position and
(*eₓ*, *eᵧ*) the horizontal part of the camera's view direction, normalised:
[oracle: spt-billboard-light]

(*x* + *a* · *s* · *eᵧ*, *y* − *a* · *s* · *eₓ*, *z* + *u* · *s*)

So every card turns about the vertical axis with the camera's view direction,
not toward the camera's position, and stays upright. [decompiled]

**Looking steeply up or down changes nothing**: only the heading of the view
counts, however short its horizontal part is. [oracle: spt-billboard-view]
Exactly straight up or down there is no heading. The shader then normalises a
vector of length 0, and Direct3D gives infinity for the reciprocal square root
of 0. \[docs: Microsoft, *rsq - vs*\] [game] The card's width becomes 0 · ∞, which
is 0 or not a number depending on the graphics card, and nothing is drawn either
way. [hypothesis] A library can keep the last heading or leave the card out.

### Light

Light is one value per tree, and does not depend on the way the card faces.
The position and scale carry it in their fractions, frac(*v*) = *v* − ⌊*v*⌋:
[oracle: spt-billboard-light]

- direction *n* = 2 · (frac(*x*) − 0.5, frac(*y*) − 0.5, frac(*z*) − 0.5),
  not normalised;
- shade *k* = frac(scale in percent);
- light = (*n* · *L*) · *k* · sun colour + ambient, with *L* the unit vector
  toward the sun (the opposite of the light's direction of travel).

*n* · *L* is not clamped: when negative it takes light away from the ambient.
The sun's and ambient colours are those of the scene's sun; its dimmer is not
used. [oracle: spt-billboard-light] The fractions stay in the position and
scale when the card is placed. [oracle: spt-billboard-light]

The two archives with `.lod` files, the base game's and the Shivering Isles',
place 104,243 trees; Knights of the Nine has none. Another 1,156 entries in the
same files are of other records (1,133 static models, 20 plants, 3 activators)
and aren't billboards. The scale's fraction is 0.97 in every entry. The
position's fractions hold a direction in three ways: [file]

| Fractions of *x*, *y*, *z* | Direction *n* | Trees | Where |
| -- | -- | -- | -- |
| 0.5, 0.5, 0.97 | (0, 0, 0.94), straight up | 97,690 | all of Tamriel and the Shivering Isles, and 34 trees of the four worldspaces below |
| 0, 0, 0.97 | (−1, −1, 0.94) | 6,147 | the cities, the test worldspaces and most trees of the four below |
| different for each tree | close to the land's normal under the tree | 406 | `CamoranParadise` 85, `MS14World` 141, `MS37World` 57, `PalePassWorld` 123 |

- In the first case light = 0.9118 · *L*\_z · sun colour + ambient.
- In the second, light = 0.97 · (0.94 · *L*\_z − *Lₓ* − *Lᵧ*) · sun colour +
  ambient. The direction is 1.7 long, so these trees get up to 1.65 times the
  sun's colour when it stands in the south-west, and less than the ambient light
  when it is low in the north-east. A worldspace with a parent uses the parent's
  files (*Cities* below), so the files of the cities themselves aren't read.
  [decompiled]
- In the third, light = 0.97 · (*n* · *L*) · sun colour + ambient with the
  tree's own *n*, so trees on a slope toward the sun are lighter than those on
  the other side. *n* is the land's normal, of length 1, with its *z* cut off
  at 0.94: it is 4° to 8° from the normal in `Oblivion.esm` for half of the trees
  of each worldspace, against 24° to 32° when the trees are shuffled. [file] So
  flat land gives the first case.

**So the light is not the same for all trees**, and a reader has to take the
direction from each position. Rounding is not the reason. The positions are
floats, and at the largest coordinates that moves the 0.97 of *z* by at most
0.0013. The 406 trees are all within 25,600 units of the middle, where a float's
steps are at most 0.002, and 201 of them have a *z* fraction more than 0.005 away
from 0.97. [file]

### Fog, alpha and fade

- Fog amount *f* = 1 − clamp((fog end − *d*) / (fog end − fog start), 0, 1),
  *d* the length of the vertex's clip-space (*x*, *y*, *z*). Without fog it is
  0\. Colour = (light · texture colour) · (1 − *f*) + fog colour · *f*.
  [oracle: spt-billboard-light]
- A pixel is kept when the texture's alpha is **greater than 0.45** (of 1);
  the others get alpha 0. [oracle: spt-billboard-light]
- Kept pixels get the tree's fade as alpha: 1 up to the fade start, then
  1 − (distance − start) / length, at least 0, with the distance from the
  camera to the tree's position. The shaders for older cards draw kept pixels
  with alpha 1 until the fade reaches 0. [oracle: spt-billboard-light]
- The result is alpha-blended (source alpha, one minus source alpha), with an
  alpha test of greater than 0. On cards of shader model 1 it is not blended,
  only tested. [oracle: spt-billboard-blending]
- Fade end = 4096 · (`uGridDistantCount` + `uGridsToLoad` / 2), with a half
  kept, and fade start = end − `fFadeDistance` (`[DistantLOD]`): 112,640 and
  100,352 with the defaults 25, 5 and 12288. With fog, the end is at most the
  fog's end and the start at most halfway between the fog's start and end. The
  fade's length is end − start, which odd settings can make negative.
  [oracle: spt-billboard-fade]

### Which trees have a billboard

Billboards come and go by whole cells, never tree by tree.

- With *n* the larger of the two distances, in cells along *x* and along *y*,
  from the centre cell, and *g* = ⌊`uGridsToLoad` / 2⌋: a cell's billboards show
  when *g* < *n* ≤ *g* + `uGridDistantTreeRange`. That is 3 to 17 cells with the
  defaults 5 and 15. [oracle: spt-billboard-cells] Nor is there one beyond
  *g* + `uGridDistantCount`, the size of the whole grid.
  [oracle: spt-billboard-city] A worldspace whose `.cmp` file says so has none at
  all (*The .cmp files*).

- **Cities.** A worldspace with a parent worldspace (WNAM), as the walled cities
  have in `Oblivion.esm`, uses `uGridDistantTreeRangeCity` (4) instead of the
  tree range. `uGridDistantCountCity` (4) only matters when it is 0: then no billboard
  shows. The grid's size and the fade still follow `uGridDistantCount`.
  [oracle: spt-billboard-city] The billboards themselves are the parent's.
  [decompiled]

- **So the change to the grown tree happens at the loaded square's border**.
  [oracle: spt-billboard-cells] The order in Oblivion is:

  1. The cell enters the loaded square and all its billboards go at once.
     [oracle: spt-billboard-cells] [oracle: spt-billboard-hand-over]
  2. In the same step the game asks for the land of each cell, and after the last
     one it queues the cells' references for loading.
     [oracle: spt-billboard-hand-over] Until a tree's turn comes, nothing stands in
     its place: the billboards of step 1 are gone, and only the tree's own turn makes a stand-in
     (step 3).
  3. The stand-in billboard below appears when the tree's turn comes, before
     its grown form is asked for, if the tree gets one.
     [oracle: spt-billboard-stand-in]
  4. The grown tree is ready: the stand-in goes and the tree appears, in one
     step. [oracle: spt-stand-in-replaced] So there is never a frame with both
     or with neither.

  Nothing fades into anything else along the way.

- With the defaults and no fog the fade hardly shows. From the middle of the
  centre cell, the last cells end at 17.5 · 4096 = 71,680 units along an axis,
  and only the far corners of the square, up to 101,372 units away, pass the
  fade's start at 100,352. A longer range or fog brings it out.

### The .cmp files

Next to the `.lod` files is at most one `DistantLOD\<worldspace>.cmp` per worldspace. It
says whether the worldspace has distant trees at all. A reader of `.lod` files
needs it; nothing in it is about `.spt` files.

It is a list of cells and a flags value, little-endian, without a count: the
file's size gives it, as ⌊size / 4⌋ − 1 cells. Each cell is two signed 16-bit
numbers, *y* first, then *x*. The 4 bytes after the last cell are the flags, an int;
up to 3 bytes left over are ignored. [oracle: spt-distant-cells-file-sizes] [file]

| Bit | Meaning when set | Source |
| -- | -- | -- |
| 1 | the worldspace has distant trees | [oracle: spt-distant-cells] |
| 2 | it has other distant objects | [oracle: spt-distant-cells] |
| 4 | it has distant land; without it the fog ends at a fixed distance, see below | [decompiled] [observed] |

**Without the file** the flags are 7 and every cell counts as listed.
[oracle: spt-distant-cells]

**Trees only follow the flag.** With bit 1 set, billboards show as in *Which
trees have a billboard*, listed or not; with bit 1 clear, none shows at any
distance. [oracle: spt-distant-cells] So the list is no guide to where the trees are.

Seen in `MS14World`, with 3 × 3 cells loaded and clear weather: with the flags 4 the hill's far
edge is bare, with 5 it is full of trees, and nothing else changes. With the shipped 0, the
fog hides everything that far away. [observed]

**Without distant land the fog ends at the view distance**, *v* = `fNoLODFarDistanceMin` +
`fNoLODFarDistancePct` · (`fNoLODFarDistanceMax` − `fNoLODFarDistanceMin`), all from `[Display]`:
10,240 with the defaults 1700, 1 and 10240. The number of loaded cells doesn't matter. With *n* =
`fNearDistance` (10), a weather's fog from *s* to *e* becomes one from
*n* + (*s* − *n*) · (*v* − *n*) / (*e* − *n*) to *v*. This isn't a limit: fog that ends closer
than *v* moves out to it. With distant land the weather's fog stays as it is.
[oracle: spt-fog-without-distant-land] An engine that draws far trees in such a worldspace
has to decide on its fog as well.

**The list is for everything else** in the `.lod` files, the entries whose record
isn't a TREE. [oracle: spt-distant-cells-entries]

- With both bits set, a cell that isn't listed gets its other objects only when
  the trees' range reaches it, together with its trees. A listed one gets them
  as soon as it is in the grid, and its trees later.
- With only bit 2 set, a cell that isn't listed gets nothing.

[oracle: spt-distant-cells]

**With a parent worldspace**, the flags are the worldspace's own; the parent's are
not looked at. A cell gets its other objects without its trees only if both files
list it, where a missing file again lists every cell. [oracle: spt-distant-cells-parent]
The `.lod` files are the parent's. [decompiled]

Shipped files: 55 in the base game and 1 in the Shivering Isles. 43 have the flags 7,
4 have 6 and 9 have 0. Their lists are exactly the cells whose
`.lod` file has an entry other than a tree, 246 in all. Knights of the Nine has
none. All 13 worldspaces without bit 1 have `.lod` files with trees all the same, 395
in all. No distant tree shows while the player is in one of them: [file]

| Flags | Worldspaces |
| -- | -- |
| 6 | `ICArboretumDistrict`, `ICArenaDistrict`, `ICElvenGardensDistrict`, `ICTalosPlazaDistrict` |
| 0 | `AnvilCastleCourtyardWorld`, `ICTempleDistrict`, `ICTempleDistrictMQ16`, `ICTheArcaneUniversity`, `KvatchEast`, `KvatchEntrance`, `KvatchPlaza`, `MS14World`, `SkingradWorld` |

**A file shorter than 4 bytes hangs the game**: the count becomes −1, and it reads
on for some four thousand million cells. [oracle: spt-distant-cells-file-sizes] A tool that writes these files must always write
the flags; a reader should treat such a file as missing.

### Mipmap bias

Oblivion's executable has two settings that `Oblivion_default.ini` leaves out:
`fLODTreeMipMapLODBias` (−0.75) and `fLocalTreeMipMapLODBias` (−0.25), both
under `[SpeedTree]`. [game]

- The first is the mipmap bias of the distant billboards' texture, set before
  they are drawn and put back to 0 after. [oracle: spt-billboard-mipmap-bias]
- The second does not reach grown trees, despite its name. It applies to the
  stand-in billboard below and to ordinary objects, and only where the sun and
  the ambient light are all that lights them: with one nearby lamp or more the
  passes are others, without a bias. Branches never take the passes that have it.
  [oracle: spt-billboard-mipmap-bias] [oracle: spt-billboard-passes]
- Leaves and branches of a grown tree have no bias: no other code that sets one
  was found.
  [decompiled]

### The stand-in billboard

When Oblivion starts loading a tree's grown form it first puts one billboard in
the tree's place, of the same size and texture as the distant one.

- It does so when the reference has the "visible when distant" flag, shows
  nothing yet, and no loading screen is up. Behind a loading screen, and for a
  tree without the flag, there is none.
  [oracle: spt-billboard-stand-in]
- Then the grown form is queued. When it is put in place the stand-in is taken
  away first, in the same step. [oracle: spt-billboard-stand-in] [decompiled]
- The stand-in is only taken away while the reference still has the flag. Without
  it, the stand-in stays, the grown tree is not drawn, and the game asks for the
  tree again. [oracle: spt-stand-in-replaced] It shouldn't happen in play: the
  only code found that changes the flag turns it on, when the game makes a
  reference of an object that has it. [decompiled] A savegame can't change it
  either: reading one leaves the flag of a placed reference as it was, though it
  does set and clear others. [oracle: spt-saved-reference-flags] An engine can
  always take the stand-in away.
- It stands at the reference's position with its rotation and scale (without
  the scale's sign), a flat card that doesn't turn to the camera. [decompiled]
- It is lit as an ordinary object by the general lighting, with the card's own
  normal, (0, 1, 0) in the tree's space, and a normal map found by the rule in
  *Textures*. No shipped billboard has a normal map, so it is flat. None of the
  formulas for distant billboards above applies, nor their fade.
  [decompiled] [game] It is marked as a tree's billboard like the one a grown tree
  becomes, so without a lamp near it the sun counts 0.85 here too.
  [oracle: spt-last-lod-light]
- Its alpha test keeps alpha **greater than 84** (of 255), without blending.
  [oracle: spt-billboard-alpha-test]

## Collision and physics

The library hands collision objects back as the file has them, not scaled by
the tree's size. [decompiled] The games read them only when the INI setting
`bTreeTops` (`[HAVOK]`) is on; it is off in the executables and in the INI
files both games ship, so by default these objects aren't used. Most
trees then get a capsule made from the trunk, some a shape from a NIF, and low
ones nothing (*The trunk's capsule*, below). [decompiled] [game] With it on, Oblivion and Fallout 3 build the tree's
physics shapes from them, scaling every position and size by `fTreeSizeConversion` (10, as
the tree itself) times the reference's scale, then by the physics unit 0.14287672936916351 (Oblivion
a double, Fallout 3 the float nearest it). Each number *v* becomes
rounded(rounded(*v* · unit) · rounded(10 · scale)):
[oracle: spt-physics-shapes] [oracle: spt-fo3-physics-shapes]

- type 0, a sphere: centre the position, radius the first size;
- type 1, a capsule: radius *r* the first size, upright, from the position
  raised by *r* to the position raised by (second size − *r*), all of them
  scaled first: the top is (*z* + length) − *r*, rounded once at 53 bits and
  after each step at 24 bits and in Fallout 3;
- type 2, a box: half the three sizes, its centre the position raised by
  half the third size.

That is for a tree with one collision object. With more than one, every
object must be a sphere: the spheres (centre and radius, scaled as above)
become one shape made of all of them, and any other type is left out
(Oblivion warns "Multiple bounding volumes around a tree must all be
spheres."; Fallout 3 skips it silently). With several objects and no sphere
among them, that shape has no spheres. Sizes of 0 or less are scaled and
handed on like any other. [oracle: spt-physics-shapes]
[oracle: spt-fo3-physics-shapes]

### The trunk's capsule

With `bTreeTops` off most trees still stop the player, by a shape the games
make themselves. [observed] After growth at the size it has in play, the trunk is measured:
[oracle: spt-trunk-measures] [oracle: spt-fo3-trunk-measures]

- *height* = rounded(6010 of the trunk's level · the trunk's length), so the
  bare part, up to where its first branches may start;
- *thickness* = rounded(2 · the radius of the trunk's first cross-section).

A tree whose height is **more than 64** units gets one capsule on its origin, along the
tree's own *z*. With the reference's scale *s*, *h* = rounded(*height* · *s*) and
*r* = rounded(*thickness* · *s* · 0.5); the limit of 64 is compared before
scaling. [decompiled] [observed] When *h* ≤ 2 · *r*, *h* becomes
rounded(2 · *r* + 1). The capsule has radius *r* and runs from (0, 0, *r*) to
(0, 0, rounded(*h* − *r*)), so from the ground to *h*, each number then times
the physics unit and rounded. It doesn't follow a trunk that grows at a slant.
[oracle: spt-trunk-capsules] [oracle: spt-fo3-trunk-capsules] Branches and
leaves have no shape. [decompiled] [observed]

At *s* = 1, a file `Data\Meshes\Trees\` + the tree's file name with `.nif`
replaces the capsule: its root's collision body is used instead. A tree too
low for a capsule uses that file at any scale, unscaled, and without the file
has no shape; a higher tree at another scale gets the capsule even if it has
the file. [decompiled] [observed] Oblivion's archives hold 7 such files and
the Shivering Isles' 10; Fallout 3's hold none. [game] All 17 are for trees
with a height of 64 or less. [oracle: spt-trunk-measures]

**The shipped NIFs hold their mesh in two ways,** and an engine that reads one of them lets the
player walk through the other game's trees: [file]

| Files | Shape inside the `bhkMoppBvTreeShape` | Vertices in |
| -- | -- | -- |
| Oblivion's 7 | `bhkNiTriStripsShape`, with the mesh in a `NiTriStripsData` | game units |
| the Shivering Isles' 10 | `bhkPackedNiTriStripsShape`, with the mesh in a `hkPackedNiTriStripsData` | Havok units, 7 game units each |

The unit follows from the trees: maniatree06's mesh is 10 wide as stored and 70 wide times 7,
around a trunk 58 thick. What these NIFs draw is no help, it is the same small box-sized
placeholder in all 17. Each body (`bhkRigidBodyT`) is unrotated and has a translation of 4.878
upward, 34 game units, and less than 0.4 sideways. [file]

**The mesh is moved by the body's translation, times 7,** in both kinds; only the vertices of
the first kind are in game units already. Walking at a cottonwood 400 units away in Oblivion, with
changed copies of its NIF: [observed]

| The NIF | The player stops at |
| -- | -- |
| as shipped | 320.0 |
| translation 0 | 311.2 |
| 10 Havok units toward the player | 250.0, so 70 earlier |
| 30 Havok units higher | walks on under it to 580 |
| maniatree06's instead | slides past it, 57 to the side |

The last one fits a mesh of radius 35 and a player of radius 23; as stored, without the 7, its radius
would be 5.

**A leaning reference takes its shape along**, the capsule and the NIF's body alike: they lean
with the tree and don't stay upright in the world. [observed] The player walks at a tree 400
units away, as below; "beside" means that the tree's foot is 150 units to the side of
the path, where an upright capsule would never be in the way:

| Tree and how it leans | Oblivion | Fallout 3 |
| -- | -- | -- |
| oak, white oak in Fallout 3, upright | 334.7 | 327.2 and 330.6 in two runs |
| the same, 30° toward the player | 256.9 | 256.3 |
| the same, 30° away from the player | 355.4 | 355.0 |
| the same, beside, 60° across the path | 334.7 | 327.2 |
| the same, beside, 60° away from the path | walks on to 582 | walks on to 877 |
| cottonwood with its NIF, upright | 320.0 |  |
| the same, 30° toward the player | 225.5 |  |
| the same, 30° away from the player | 366.3 |  |

Seen in Oblivion with the setting off, the player walking at a tree 400 units
away: [observed]

| Tree | Scale | Capsule radius | The player stops at |
| -- | -- | -- | -- |
| none |  |  | walks on to 580 |
| oak | 1 | 41.9 | 334.9 |
| oak | 2 | 83.9 | 293.6 |
| oak | 0.5 | 21.0 | 355.5 |
| birch | 1 | 38.5 | 337.9 |
| redwood | 1 | 89.3 | 289.9 |
| dogwood | 1 | 14.6 | 361.2 |
| daphne, height 1.6 | 1 | none | walks through |
| oak sapling, height 63.0 | 1 and 2 | none | walks through |
| the same with 6010 raised, height 64.3 | 1 | 6.5 | 369.0, past its lowest branches |
| cottonwood, low, with its NIF | 1 and 2 | none | 320.0 at both |
| birch given the cottonwood's NIF | 1 | not used | 320.0 |
| birch given the cottonwood's NIF | 2 | 77.1 | 300.2 |

In Fallout 3, with a wider player: [observed]

| Tree | Scale | Capsule radius | The player stops at |
| -- | -- | -- | -- |
| none |  |  | walks on to 874 |
| pine | 1 | 23.5 | 355.2 |
| pine | 2 | 47.1 | 331.6 |
| pine, 61 high once scaled | 0.25 | 5.9 | 372.8 |
| white oak | 1 | 51.5 | 327.2 |
| sugar maple | 1 | 15.2 | 363.5 |
| oasis elm, height 0, no NIF | 1 | none | walks through its trunk |
| sugar maple given a column's NIF | 1 | not used | 349.4, as at the column itself |
| sugar maple given a column's NIF | 2 | 30.5 | 348.2 |

Fallout 3 only looks for the NIF inside its archives, unless
`bInvalidateOlderFiles` (`[Archive]`, off by default) is on: with it off, the
maple with a loose NIF kept its capsule. Oblivion finds a loose one too.
[decompiled] [observed]

The user data string can carry `~CF` and a digit, which replaces the game
setting `iCollFreq` for the tree's physics in Oblivion (Fallout 3 doesn't
look); every shipped file has empty user data. [decompiled] [file]

## Wind in the engine

The engines drive wind themselves; the tree's own wind code (spt-growth.md,
*Wind on the CPU*) isn't used in play. Each frame, with *v* the weather's
wind speed (0 indoors) and *t* the frame time: [oracle: spt-wind-driver]
[oracle: spt-fo3-wind-driver]

1. For each of four wind matrices *i*: its phase φᵢ = rounded(φᵢ + *t*);
   when *v* ≠ 0, φᵢ = rounded(φᵢ · *v*′ / *v*), *v*′ the speed of the last
   frame (the first frame's own speed at start). The phases start at 0.
2. *w* = rounded(*v* · 20). With the frequencies *F*ᵢ = (0.15, 0.17), (0.25,
   0.15), (0.19, 0.05), (0.15, 0.22): *yaw* = sin(*F*ᵢ,₀ · *w* · φᵢ) and
   *pitch* = cos(*F*ᵢ,₁ · *w* · φᵢ), each product rounded in turn. Oblivion
   takes sin and cos from its C library; Fallout 3 from 512-entry tables,
   entry trunc(rounded(rounded(rounded(*w* · *F*) · φ) · 81.4873275756836))
   modulo 512, filled with rounded(sin *u*ⱼ) and rounded(cos *u*ⱼ) where
   *u*₀ = 0 and *u*ⱼ₊₁ = rounded(*u*ⱼ + 0.012271846644580364).
3. The matrix: Direct3D's yaw-pitch-roll rotation with yaw *yaw* · *A*,
   pitch *pitch* · *A* and roll 0, *A* = rounded(*v* · 0.61) \[docs:
   D3DXMatrixRotationYawPitchRoll\]; positions are rotated as row vectors.
4. For matrix 2 only: *s* = |*yaw*| + |*pitch*|.

Then the leaf values, with six game settings. `Oblivion.esm` overrides all six, and none of
Fallout 3's files does, so the two games **don't** share them in play: [game]

| Game setting | Executables | Oblivion in play | Fallout 3 in play |
| -- | -- | -- | -- |
| `fLeafRockTimeScale` | 2 | 1 | 2 |
| `fLeafRustleTimeScale` | 0.5 | 0.75 | 0.5 |
| `fLeafRockAmountSwayInfluence` | 1 | 0.01 | 1 |
| `fLeafRustleAmountSwayInfluence` | 1 | 0.01 | 1 |
| `fLeafRockSpeedSwayInfluence` | 1 | 0.85 | 1 |
| `fLeafRustleSpeedSwayInfluence` | 1 | 1.5 | 1 |

With *X* one of the four influences, *m*(*X*) = *s* · *X* · 0.5 + (1 − *X*):
[oracle: spt-wind-driver] [oracle: spt-fo3-wind-driver]

- rock amount *A*ᵣ = *m*(rock amount influence) · *v*; rustle amount *A*ᵤ =
  *m*(rustle amount influence) · *v*;
- rock time += `fLeafRockTimeScale` · *t* · *m*(rock speed influence);
  rustle time += `fLeafRustleTimeScale` · *t* · *m*(rustle speed influence);
- per tree, *T*ᵣ = the record's rock speed · rock time and *T*ᵤ = the
  record's rustle speed · rustle time. [decompiled]

**When the wind stops and starts.** A frame without wind still counts: φ
goes on growing by *t*, the amounts are 0, the times go on growing, and the
frame leaves *v*′ = 0. The first windy frame after it therefore multiplies φ
by 0, so every phase starts again from 0, whatever it was. The same happens
when the game starts without wind. While the wind only changes, φ · *v* keeps
its value but for the step of the frame, so the swaying speeds up or slows
down without a jump. [oracle: spt-wind-driver] \[oracle:
spt-fo3-wind-driver\]

**Rounding.** Each product and sum is rounded to a float in Fallout 3. In
Oblivion it follows from the precision the processor is set to; the oracle
has both 24 and 53 bits. The 0.61 is the float nearest to it, also in
Oblivion. [oracle: spt-wind-driver] [oracle: spt-fo3-wind-driver]

**Where the wind turns.** There is one set of matrices for all trees, and
the shaders apply them to positions in the tree's own space, before the
reference's rotation, scale and place. So a tree sways about its own origin,
its rotation turns the wind's direction with it, and its scale enlarges the
sway. [decompiled] [game]

## Inputs of the oracles

- `leaf-shades`: the made-up file (spt-growth.md, *Inputs of the oracles*) with a
  7000 block of two LODs of 256 cards each, in dynamic lighting. `7006` holds
  the first 4 bytes of the card's 7006 in the file's order, `green` the second
  of them, and `card` the leaf's card (0, and 11 from 7011 = 3 and 7007 = 2 with 3
  leaf groups). `third_numbers`: the third of the four numbers, for the leaf's
  four vertices in order, so for corners 2, 3, 0 and 1.

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| Every shipped tree grown as in play (size, dynamic lighting, leaf groups, dimming 0.5 and 0.7) | branch positions and colours, LOD-0 leaf centres, cards, colours and normals bit-exact | [oracle: spt-in-play-arrays] [oracle: spt-fo3-in-play-arrays] |
| Two references of one record with different seeds | both show the tree grown for the first | [oracle: spt-tree-sharing] [oracle: spt-fo3-tree-sharing] |
| Branch dimming 0.5 and 0.15 with leaf dimming 0.3 and 0.85, all 149 shipped trees | branch colours and LOD-0 leaf colours bit-exact | [oracle: spt-record-dimming] |
| Trunk with field 6010 = 0.26 (obl/treescotchpineforest) | full brightness below *x* = 0.26, darkest at the first ring past it | [oracle: spt-record-dimming] |
| Record dimming below 0 or above 1 | ignored | [oracle: spt-record-values] [oracle: spt-fo3-record-values] |
| INI overrides at, inside and outside their ranges | used, else the record's value, else nothing | [oracle: spt-record-values] [oracle: spt-fo3-record-values] |
| Texture names with underscores, several dots, no dot or a long extension | the paths as in *Textures* | [oracle: spt-texture-paths] [oracle: spt-fo3-texture-paths] |
| Min and max bud angles | no effect on any geometry | [decompiled] |
| A NaN branch normal | drawn as (0, 0, 1) | [decompiled] |
| Leaf vertex with *h* = 0.99, and with 254/255, the largest | still the corner ⌊*corner* + 4 × *card*⌋ | [game] [oracle: spt-leaf-shades] [oracle: spt-fo3-leaf-shades] |
| Leaf colours with every green from 0 to 255, on cards 0 and 11 | *h* = rounded(green / 255), but 0.99 for 255; the third number bit-exact | [oracle: spt-leaf-shades] [oracle: spt-fo3-leaf-shades] |
| Leaf shader on random inputs | position within the shaders' sine error (3·10⁻⁷ Fallout 3, 4·10⁻⁴ Oblivion), colour exact | [game] |
| `bTreeTops` off (the default) | the collision objects aren't read | [oracle: spt-physics-shapes] [game] |
| Trunk height and thickness of every shipped file | bit-exact | [oracle: spt-trunk-measures] [oracle: spt-fo3-trunk-measures] |
| A trunk no higher than it is thick, one of radius 0, one of height 0 | the capsule's height becomes 2 · *r* + 1 where needed | [oracle: spt-trunk-capsules] [oracle: spt-fo3-trunk-capsules] |
| Two collision objects, a sphere and a capsule | one shape of the sphere only | [oracle: spt-physics-shapes] [oracle: spt-fo3-physics-shapes] |
| A sphere, a capsule and a box alone, with reference scales other than 1 | bit-exact numbers | [oracle: spt-physics-shapes] [oracle: spt-fo3-physics-shapes] |
| A file with 12000, grown at 10 × its size | the library's collision objects unchanged; the game's shapes 10 × the reference's scale × the physics unit | [oracle: spt-physics-shapes] |
| The game's geometry requests | branches and leaves only, never fronds or the library's billboards | [decompiled] |
| Record BNAM 270 × 270 (a bush) | no distant billboard | [decompiled] [game] |
| Record BNAM 0 × 0 | a billboard of side 1400 | [oracle: spt-billboard-size] |
| The billboard of the last LOD, for 72 pairs of width and height | a square of side *H*, or 1400 when *H* ≤ 0; no size is left out | [oracle: spt-last-lod-billboard] |
| That billboard for eight camera positions, five rotations of the tree and two sizes | the corners within 0.001 units of the rule; 0.6 units for a camera 9000 above and 0.5 aside, from the rounding of the games' quarter turn | [oracle: spt-last-lod-turning] [oracle: spt-fo3-last-lod-turning] |
| The light on that billboard and on a plain object, for eight heights of the sun and four strengths, without a lamp and with a black one | ambient + 0.85 · max(sin(*height*), 0) · sun for the billboard without a lamp, and with 1 for 0.85 otherwise, within 0.005; `light_clamped` is that limited to 1 | [oracle: spt-last-lod-light] [oracle: spt-fo3-last-lod-light] |
| A width of 200 or a height of 350, and the next floats up (200.00002, 350.00003) | no billboard; a billboard when neither size is small | [oracle: spt-billboard-size] |
| 200 billboards: placement, light, fog, fade and alpha | within single-precision rounding of the formulas | [oracle: spt-billboard-light] |
| Fade with 8 settings, each without fog and with 5 fogs | start and length exactly as the formula | [oracle: spt-billboard-fade] |
| Cells around the centre, with loaded squares of 3 and 5 and tree ranges 0, 1, 2 and 9 | billboards only outside the loaded square and within the range | [oracle: spt-billboard-cells] |
| Billboards on shader model 1, and on 2 and up | alpha test only; blended as well | [oracle: spt-billboard-blending] |
| Mipmap bias settings of −0.75 and −0.25, and others | the first on distant billboards, the second on the stand-in, 0 afterwards | [oracle: spt-billboard-mipmap-bias] |
| A stand-in or plain object with 0 to 3 nearby lamps | a mipmap bias only with 0 | [oracle: spt-billboard-passes] |
| A tree loading with and without the flag, with a model, behind a loading screen | a stand-in only with the flag, no model and no loading screen | [oracle: spt-billboard-stand-in] |
| A grown tree arriving where a stand-in is, with and without the flag | the tree alone; the stand-in alone | [oracle: spt-stand-in-replaced] |
| The loaded square moves onto nine cells with a tree each | the billboards go, then the land of nine cells is asked for, then nine trees are queued | [oracle: spt-billboard-hand-over] |
| A savegame with and without the "visible when distant" flag, for a reference with and without it | the reference's own flag stays | [oracle: spt-saved-reference-flags] |
| A worldspace with a parent, tree range 3 and city range 2 or 4 | the city range counts | [oracle: spt-billboard-city] |
| No `.cmp` file, and one with each of the flags 0 to 7 that lists half the cells | trees exactly where the range says when there is no file or bit 1 is set, listed or not; otherwise none | [oracle: spt-distant-cells] |
| A `.lod` file with trees, a static model and a plant | a request for trees takes the trees only, one for other objects the rest | [oracle: spt-distant-cells-entries] |
| The first 0 to 15 bytes of one file | no end below 4 bytes; leftover bytes ignored | [oracle: spt-distant-cells-file-sizes] |
| A worldspace without bit 1 whose parent has it | no distant trees | [oracle: spt-distant-cells-parent] |
| Fog outdoors without distant land, from 20 weathers and three view distances | ends at the view distance, also when the weather's fog ends closer; the start moves in proportion | [oracle: spt-fog-without-distant-land] |
| City count 0; city count 1 with city range 4 | no billboards; four cells of them | [oracle: spt-billboard-city] |
| Billboard texture alpha 0.44 and 0.46 | dropped, kept | [oracle: spt-billboard-light] |
| A view whose horizontal part is 1, 0.5, 10⁻³, 10⁻⁶ and 10⁻¹² long | the same corner for one heading | [oracle: spt-billboard-view] |
| Any shipped tree in Tamriel, sun straight overhead | light = 0.9118 · sun colour + ambient | [file] [oracle: spt-billboard-light] |
| A shipped tree with position fractions 0, 0, 0.97, sun straight overhead | the same: 0.9118 · sun colour + ambient | [file] [oracle: spt-billboard-light] |
| Steady, changing, stopping and starting wind, long frames, other settings | phases, angles, amounts and times bit-exact | [oracle: spt-wind-driver] [oracle: spt-fo3-wind-driver] |
| Wind 0.4, then three frames without, then 0.7 | the phases are 0 in the first windy frame | [oracle: spt-wind-driver] [oracle: spt-fo3-wind-driver] |
| A leaf map name that differs only in capitals, or only in the extension | the texture is turned over | [oracle: spt-leaf-drawing] [oracle: spt-fo3-leaf-drawing] |
| A leaf map name that differs only in the folder, or has a forward slash before the file name | not turned over | [oracle: spt-leaf-drawing] [oracle: spt-fo3-leaf-drawing] |
| The leaf meshes of nine trees, every LOD | every array bit-exact | [oracle: spt-leaf-drawing] [oracle: spt-fo3-leaf-drawing] |
| Wind speed 0 | matrices identity (*A* = 0), amounts 0; *s* = 1 (sin 0 = 0, cos 0 = 1) | [decompiled] |
| Alpha-test value 84, leaf texture alpha 84 and 85 | dropped, kept | [oracle: spt-lod-alpha-test] [oracle: spt-fo3-lod-alpha-test] |
| `treedogwoodsu.spt` in Oblivion, near 614.4, far 9830.4 | the billboard from 5571 units; seen between 5565 and 5583 | [observed] |
| `treescotchpineforest.spt`, the same | the billboard from 5771, alone from 7361; seen between 5753 and 5773, and 7350 and 7369 | [observed] |
| `whiteoak01.spt` in Fallout 3, near 1024, far 8192 | the billboard from 5616, alone from 6780; seen between 5613 and 5619, and 6778 and 6789 | [observed] |
| Alpha-test value 255 | the part is hidden | [oracle: spt-lod-alpha-test] [oracle: spt-fo3-lod-alpha-test] |

## Open questions

- Answered in tree-lighting.md: which shader package the games choose, the
  shaders for fronds (which the games never draw) and the formulas of the
  general lighting. Every leaf vertex shader of both games, in every package,
  moves leaves exactly as *Drawing leaves* says. [game]
