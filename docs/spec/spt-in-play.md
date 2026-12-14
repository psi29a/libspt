# Trees in play: what the games do around a grown tree

|  |  |
| -- | -- |
| Specification version | 1 |
| Games | Oblivion, Shivering Isles, Fallout 3 |

What Oblivion and Fallout 3 do with a `.spt` tree outside the tree's own
growth: which tree a placed reference shows, what the game's tree record
changes before growth, how leaves and branches are drawn, and how the engine
animates wind. [spt-growth.md](spt-growth.md) covers growth itself and
*What the games set before growth* there covers size and LOD distances; this
document carries on from there. A library that only grows trees needs the
first two sections; an engine that wants trees to look and move as in the
games needs the rest.

## Versions

| Version | Change |
| -- | -- |
| 1 | First version |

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

## What the games ask of the library

- At start, once for all trees: four wind matrices; the billboard counted
  as an extra LOD (spt-growth.md, *Choosing LODs*); the texture flip setting
  on (spt-format.md, 10003). [decompiled]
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
  is different, for as long as the game keeps the tree. [decompiled] Both
  games do this. [decompiled]
- So in play, a record's references don't vary in shape, only in where they
  stand, how they turn and how they are scaled. Which seed wins depends on
  which reference loads first. [decompiled]

## The tree record's values

The tree record (TREE) has a block of eight 32-bit values (CNAM) and two
floats (BNAM). [game] Before growth the games apply four of them; each
also has an INI override in `[SpeedTree]`, used when it is in range, else
the record's value. [decompiled]

| Record value (CNAM) | INI override, valid range | What it changes | Sources |
| -- | -- | -- | -- |
| 1st float | `fTreeForceCS`, 0 or more | the leaf normals' bend toward the card's corner (*Leaf drawing*, *b*) | [decompiled] [game] |
| 2nd and 3rd float | `fTreeForceMinBudAngle`, `fTreeForceMaxBudAngle`; both used only when 0 ≤ min ≤ max ≤ 90, else both from the record, which must then satisfy the same | nothing: stored with the tree and never read | [decompiled] |
| 4th float | `fTreeForceBranchDimming`, 0 to 1 | the branch colours (below) | [decompiled] [oracle: spt-record-dimming] |
| 5th float | `fTreeForceLeafDimming`, 0 to 1 | replaces field 3010 (leaf shading amount) before growth | [decompiled] [oracle: spt-record-dimming] |
| 6th value (an int) | none | not used on the tree | [decompiled] |
| 7th float | none | leaf rock speed (*Leaf drawing*) | [decompiled] |
| 8th float | none | leaf rustle speed (*Leaf drawing*) | [decompiled] |

A value outside its range is ignored: the tree keeps what the file gives.
The INI defaults are all −1, so the record's values apply. [decompiled]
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

The games' renderers take no colours from branch vertices: Oblivion and
Fallout 3 draw branches without them, so branch dimming shows nowhere in
play. [decompiled] [game]

## Textures

- The library hands texture names out without their folders: the part of
  2000 and of each 4003 after the last backslash (the files hold the
  authors' full paths). [decompiled]
- Branches: `Textures\Trees\Branches\` followed by that name with its last
  three characters replaced by `dds`. Fallout 3 also loads a normal map: the
  same name with `_n` before the extension. [decompiled]
- Leaves: one texture for the whole tree, `Textures\Trees\Leaves\` followed
  by the tree record's ICON; the file's leaf texture names are not loaded.
  The leaf texture coordinates (spt-growth.md, *What the games hand out*)
  place each card on it. [decompiled] [game]
- When the tree's leaf maps don't all name the same texture, the engines
  take each vertex's *v* from the opposite corner of the card: corner *k*
  gets (*uₖ*, *v*₃₋ₖ). [decompiled]

## Drawing branches

The engines copy the branch geometry for each branch LOD, replacing any NaN
normal (spt-growth.md, *Vertices*) with (0, 0, 1). [decompiled] Each branch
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

No colour from the branch vertices is used. Fallout 3 loads the branch's
normal map itself (*Textures*). Oblivion's tree code loads only the branch
texture; the general shading set-up then takes its normal map as for any
object: the texture's path without its extension, cut at the last
underscore in the file name if there is one, then `_n` and the extension
(`Data\` put in front unless the path starts with a backslash, a drive or
`data`). [decompiled] 44 of the 46 branch textures Oblivion ships have one;
no shipped name has an underscore. [game]

## Drawing leaves

The engines build their own leaf meshes from the leaf geometry of each leaf
LOD: [decompiled]

- four vertices per leaf, all at the leaf's centre with the leaf's normal;
- per vertex, four numbers: the leaf's wind weight; 4 × its wind matrix;
  *corner* + 4 × *card* + *h*, with *corner* the vertex's corner of the card
  (0 to 3; the four vertices take corners 2, 3, 0, 1 in that order), *card*
  the leaf's card byte (spt-growth.md, *What the games hand out*) and *h*
  the leaf colour's green byte / 255, capped at 0.99; and the LOD's size
  factor rounded(LOD · 9009 + 1), as in spt-growth.md (*Leaf LOD*,
  merging);
- texture coordinates from the card's corner;
- two triangles per leaf: vertices 3, 1, 2 and 0, 1, 3 of the four.

The shader also gets the corners of every card at LOD 0 (spt-growth.md,
*Corners*, with *S* = 1), four per card in card order, 48 in all. With the
games' leaf group count (spt-growth.md: 2 groups for three leaf maps or
fewer, else 1) a tree with up to six maps has at most 12 cards, which is
what fills those 48. [decompiled]

The leaf shader computes, per vertex, with *c* the card corner of index
⌊*corner* + 4 × *card* + *h*⌋ (so *h* never changes the corner) scaled by
the LOD's size factor, *R* and *U* the camera's right and up vectors, *z* =
*corner* + 4 × *card* + *h*: [game]

1. Rock angle *a* = *A*ᵣ · *S*ᵣ · sin(π (*z* / 48 + *T*ᵣ)); rustle angle
   *b* = *A*ᵤ · *S*ᵤ · sin(π (*z* / 48 + *T*ᵤ)). *A* are the engine's rock
   and rustle amounts, *T* their times (*Wind in the engine*), *S*ᵣ field
   21001 and *S*ᵤ field 21000.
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

## LOD in play

Each frame the engines set the tree's camera to the viewer and choose the
tree's LOD as spt-growth.md (*Choosing LODs*) says, with the near and far
distances of *What the games set before growth*; with the INI setting
`bForceFullLOD` (`[SpeedTree]`, default off) they set LOD 1, the highest
detail, instead. [decompiled]

## Distant billboards

The record's BNAM holds two floats, *W* and *H*. [game] Oblivion gives a
tree a flat billboard for its distant land only when neither 0 < *W* ≤ 200
nor 0 < *H* ≤ 350 holds. [decompiled] The billboard is a square of side
*H* (1400 when *H* ≤ 0), standing on its base and centred: corners (−*H*/2,
0), (−*H*/2, *H*), (*H*/2, *H*), (*H*/2, 0) across and up, with texture
coordinates (1, 1), (1, 0), (0, 0), (0, 1), and the texture
`Textures\Trees\Billboards` followed by the record's model path (MODL, which
starts with a backslash) up to its first dot, then `.dds`. [decompiled] [game]

## Collision and physics

The library hands collision objects back as the file has them, not scaled by
the tree's size. [decompiled] The games read them only when the INI setting
`bTreeTops` (`[HAVOK]`) is on; it is off in the executables and in the INI
files both games ship, so by default no physics shape comes from the tree
file. [decompiled] [game] With it on, Oblivion and Fallout 3 build the tree's
physics shapes from them, scaling every position and size by `fTreeSizeConversion` (10, as
the tree itself) times the reference's scale, then by the physics unit 0.14287672936916351 (Oblivion
a double, Fallout 3 the float nearest it): [decompiled]

- type 0, a sphere: centre the position, radius the first size;
- type 1, a capsule: radius *r* the first size, upright, from the position
  raised by *r* to the position raised by (second size − *r*);
- type 2, a box: half the three sizes, its centre the position raised by
  half the third size.

That is for a tree with one collision object. With more than one, every
object must be a sphere: the spheres (centre and radius, scaled as above)
become one shape made of all of them, and any other type is left out
(Oblivion warns "Multiple bounding volumes around a tree must all be
spheres."; Fallout 3 skips it silently). [decompiled]

The user data string can carry `~CF` and a digit, which replaces the game
setting `iCollFreq` for the tree's physics in Oblivion (Fallout 3 doesn't
look); every shipped file has empty user data. [decompiled] [file]

## Wind in the engine

The engines drive wind themselves; the tree's own wind code (spt-growth.md,
*Wind on the CPU*) isn't used in play. Each frame, with *v* the weather's
wind speed (0 indoors) and *t* the frame time: [decompiled]

1. For each of four wind matrices *i*: its phase φᵢ = rounded(φᵢ + *t*);
   when *v* ≠ 0, φᵢ = rounded(φᵢ · *v*′ / *v*), *v*′ the speed of the last
   frame (the first frame's own speed at start).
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

Then the leaf values: with the game settings (defaults) `fLeafRockTimeScale`
(2), `fLeafRustleTimeScale` (0.5) and the four sway influences
`fLeafRockAmountSwayInfluence`, `fLeafRustleAmountSwayInfluence`,
`fLeafRockSpeedSwayInfluence`, `fLeafRustleSpeedSwayInfluence` (all 1),
writing *m*(*X*) = *s* · *X* · 0.5 + (1 − *X*): [decompiled] [game]

- rock amount *A*ᵣ = *m*(rock amount influence) · *v*; rustle amount *A*ᵤ =
  *m*(rustle amount influence) · *v*;
- rock time += `fLeafRockTimeScale` · *t* · *m*(rock speed influence);
  rustle time += `fLeafRustleTimeScale` · *t* · *m*(rustle speed influence);
- per tree, *T*ᵣ = the record's rock speed · rock time and *T*ᵤ = the
  record's rustle speed · rustle time.

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| Every shipped tree grown as in play (size, dynamic lighting, leaf groups, dimming 0.5 and 0.7) | branch positions and colours, LOD-0 leaf centres, cards, colours and normals bit-exact | [oracle: spt-in-play-arrays] |
| Two references of one record with different seeds | both show the tree grown for the first | [decompiled] |
| Branch dimming 0.5 and 0.15 with leaf dimming 0.3 and 0.85, all 149 shipped trees | branch colours and LOD-0 leaf colours bit-exact | [oracle: spt-record-dimming] |
| Trunk with field 6010 = 0.26 (obl/treescotchpineforest) | full brightness below *x* = 0.26, darkest at the first ring past it | [oracle: spt-record-dimming] |
| Record dimming −1 or above 1 | ignored | [decompiled] |
| Min and max bud angles | no effect on any geometry | [decompiled] |
| A NaN branch normal | drawn as (0, 0, 1) | [decompiled] |
| Leaf vertex with *h* = 0.99 | still the corner ⌊*corner* + 4 × *card*⌋ | [game] |
| Leaf shader on random inputs | position within the shaders' sine error (3·10⁻⁷ Fallout 3, 4·10⁻⁴ Oblivion), colour exact | [game] |
| `bTreeTops` off (the default) | the collision objects aren't read | [decompiled] [game] |
| Two collision objects, a sphere and a capsule | one shape of the sphere only | [decompiled] |
| A file with 12000, grown at 10 × its size | the library's collision objects unchanged; the game's shapes 10 × the reference's scale × the physics unit | [decompiled] |
| The game's geometry requests | branches and leaves only, never fronds or the library's billboards | [decompiled] |
| Record BNAM 270 × 270 (a bush) | no distant billboard | [decompiled] [game] |
| Record BNAM 0 × 0 | a billboard of side 1400 | [decompiled] |
| Wind speed 0 | matrices identity (*A* = 0), amounts 0; *s* = | sin 0 |

## Open questions

- Which shader package the games choose on a given graphics card (the
  renderer's choice, outside the tree code). Every leaf vertex shader of
  both games, in every package, moves leaves exactly as *Drawing leaves*
  says; they differ only in lighting: fog, one point light, and the
  packages for older cards leave out the sun dimmer. [game]
- Fronds' shaders aren't specified: the games never draw fronds.
- The exact per-pixel formulas of the games' general lighting (shared with
  every lit object, not tree code).
- The record's sixth value: no use on trees was found.
- Fallout 3's distant trees use its own LOD system (files listed per
  worldspace); not read.
