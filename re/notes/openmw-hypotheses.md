# Starting hypotheses: OpenMW's SpeedTree notes

**Status: research input, not specification.** This is the description of
`.spt` files and tree growth written for OpenMW's SpeedTree merge request
(!5842) before libspt's clean room existed. The facts tagged [decompiled]
there came from decompiling Oblivion.exe in Ghidra and checking with Unicorn,
and the notes and logs of that work were lost. Nothing here may be copied
into `docs/spec/` as it stands: a research session confirms each fact again,
with an oracle where it was [decompiled], records how, and only then writes
it into the specification.

The text below is unchanged from OpenMW's `docs/speedtree-spt.md`, apart from
formatting.

______________________________________________________________________

# SpeedTree `.spt` files and how a tree grows from them

Oblivion draws its trees with SpeedTree 4 (by IDV). A tree's model is a `.spt` file. It holds no geometry: only the parameters and curves the SpeedTree runtime grows the tree from when the game loads it. This document describes the file and the growth well enough to write a reader and a generator from it alone. It is the specification `components/spt` and `components/sptosg` are written from.

## Sources

Every fact is tagged with where it comes from:

- **[file]**: visible in the `.spt` files themselves, as read by `components/spt`.
- **[editor]**: names and meanings shown in the SpeedTreeCAD 4.x editor and its documentation.
- **[game]**: Oblivion's own data: its settings, records and the layout of its archives.
- **[observed]**: seen by comparing what OpenMW draws with what Oblivion draws.
- **[decompiled]**: found by decompiling `Oblivion.exe`, which contains the SpeedTree runtime, in Ghidra, and checked by running the original functions under the Unicorn emulator against the same inputs. The notes and logs of that research were lost with the machine it was done on, so these facts should be checked again against an oracle before they are relied on.
- **[public]**: published outside the game, with the reference given.
- **[OpenMW]**: OpenMW's own choice, not something the original does. An implementation may differ.

No code of the original is reproduced here, only behaviour, numbers and formats.

## File layout

### Encoding [file]

- Little-endian throughout.
- The file is a sequence of tagged fields. A tag is a signed 32-bit integer. A tag either opens or closes a block, or is followed by one value.
- Values are 32-bit floats, 32-bit signed integers, single bytes (used as booleans), vectors of 2 or 3 floats, or strings.
- A string is an unsigned 32-bit length followed by that many bytes, with no terminator.
- Blocks are closed by their own end tag, usually the opening tag plus one. A reader loops over tags until the end tag and should reject tags it doesn't know inside a block it understands.

### Top level [file]

The file starts with tag 1000, then the version string `__IdvSpt_02_`, then the header block, which ends with tag 1001. After the header, blocks follow until the end of the file. Each starts with a tag that is a multiple of 1000, or one of a few single-value tags.

| Tag | Content |
| -- | -- |
| 7000 | Precomputed leaf cards per leaf LOD |
| 8000 | Lighting: branch, leaf and frond materials |
| 9000 | LOD settings |
| 10000 | Composite map: where each leaf map lies on the combined leaf texture |
| 11000 | Wind |
| 12000 | Collision objects |
| 13000 | Fronds |
| 15000 | Trunk tiling, one entry per level |
| 16000 | Flares, one entry per level |
| 16013, 16014 | Flare seed (integer), leaf transition (float) |
| 18000 | Shadow |
| 19000 | User data |
| 20000 | Global composite map |
| 21000, 21001 | Leaf rock and rustle angle scalars (floats) |
| 22000 | Branch weighting flexibility (byte) |
| 23000 and up | Blocks SpeedTree 4.1 and 4.2 add. Oblivion's files end before 22000 or soon after. |

The full set of fields in each block, including those growth doesn't use, is in `components/spt/file.hpp`. Their names follow the 4.2 editor where they are known [editor], and are `mUnknownNNNN` where they aren't. Only the fields growth needs are described below.

### Header block [file]

The header block holds these sub-blocks:

- **1002 to 1003, tree properties:**
  - 2000: branch texture file name
  - 2001: far LOD distance
  - 2003: near LOD distance
  - 2005: seed (integer)
  - 2006: size
  - 2007: size variance
  - 1014: number of levels
  - 1015: a marker with no value
  - 1016 to 1017: one level block, repeated once per level, trunk first
  - 2002 (byte) and 2004 (integer) are unknown.
- **1004 to 1005, leaf data:**
  - 3007: placement tolerance (float)
  - 3008: placement collision mode (integer)
  - 1009 to 1010: the leaf maps. Inside it, 1006 gives their count and each map is a 1007 to 1008 block. In a map block:
    - 4003: texture file name
    - 4004: origin (vec3)
    - 4005: size (vec3)
    - 4000 to 4002 and 4006 to 4007: blossom flag, color, orientation variance and two unknowns
  - The other 3000-range fields are blossom and lighting settings that growth doesn't use.
- **1011 to 1012:** a block of fixed-size fields that growth doesn't use. Tags 5000 to 5004 hold 12 bytes each, 5005 holds 4 bytes and 5006 holds 1 byte.

### Level block [file] [editor]

Each level holds:

- **Curves:**
  - 6000: disturbance
  - 6001: gravity
  - 6002: flexibility
  - 6003: flexibility profile
  - 6004: length
  - 6005: radius
  - 6006: radius profile
  - 6007: start angle
  - 6017: gravity profile
- **Integers:** 6008 is the cross-section segment count and 6009 the length segment count.
- **Floats:** 6010 is the first generation position, 6011 the last generation position and 6012 the generation frequency.
- **Texture tiling:** 6013 and 6014 are the U and V tiling (floats). 6015 and 6016 are bytes saying whether that tiling is absolute; otherwise it's relative to the branch.

### Curves [file] [editor]

A curve is stored as a string:

`BezierSpline <min> <max> <variance> { <n> <x> <y> <tx> <ty> <len> ... }`

with `n` control points of five numbers each.

- Consecutive control points span one cubic Bezier segment. Its inner control points lie at `(x, y) + (tx, ty) · len` of the first point and `(x, y) − (tx, ty) · len` of the second.
- The x coordinate runs from 0 to 1 along whatever the curve is a function of. The y coordinate is the curve's height between 0 and 1.
- **Height at t:** before the first point or after the last, it's that point's y. Otherwise, find the segment containing t, solve for the Bezier parameter whose x equals t, and take y there, clamped to [0, 1]. A curve with no points has height t. [file] [OpenMW: the solver is bisection, 24 steps]
- **Value at t:** `min + height · (max − min)`.
- **Variance:** what it means depends on the curve; see *Random draws* below.

### Composite map [file] [game]

- 10002, 10003 and 10004 each hold a list of quads, for leaves, billboards and fronds. A list is an unsigned 32-bit count followed by four vec2 texture coordinates per quad.
- Quad *i* of the leaf list is where leaf map *i* lies on the combined leaf texture, which the TREE record names in its ICON field [game].
- The corners are in the order top right, top left, bottom left, bottom right, with a bottom-left origin [observed].

### Trunk tiling and flares [file] [editor]

- **Trunk tiling (15000 to 15001):** each level has one 15002 field (byte: random V offset) followed by one 15003 field (float: twist).
- **Flares (16000 to 16001):** each level has fields 16002 to 16012. An entry ends with its 16012 field. Growth uses only 16002, *segments pack* (float), which defaults to 1 for a level without an entry.

## Units and files the game uses [game]

- One SpeedTree unit is 10 game units. This is Oblivion's `fTreeSizeConversion` setting at its default.
- Size, size variance and the far LOD distance are scaled by it.
- **Textures:**
  - Branch texture: `textures/trees/branches/<name>.dds`, where `<name>` is the file name from tag 2000 without its directory and extension.
  - Leaf texture: `textures/trees/leaves/<name>.dds`, where `<name>` is the TREE record's ICON, or the leaf map's own file name if the record has none.
  - Billboard: `textures/trees/billboards/<spt name>.dds`.
- Dead trees name a leaf texture that doesn't exist; they simply have no leaves [observed].

## The random generator

The runtime draws every random number from one generator \[decompiled\]: Robert Davies' Newran library [public: Newran 02], in its Lewis-Goodman-Miller form, shuffled through a 128-entry table.

- **State:** an integer state *s* and a table of 128 doubles.
- **Seeding with a value:** set *s* to the value, or to 1 if it is below 1. Then fill the 128 table entries, in order, with raw draws.
- **A raw draw:**
  - Advance *s* to `16807 · (s mod 127773) − 2836 · ⌊s / 127773⌋`, adding 2147483647 if the result is not positive. This is the Lewis-Goodman-Miller sequence `s · 16807 mod (2³¹ − 1)` computed without overflow (Schrage's method).
  - Return `s · 4.656612875e−10`.
- **A shuffled draw:**
  - Take one raw draw *r*. The index is `⌊r · 128⌋`.
  - Return the table entry at that index, then replace that entry with a new raw draw.
- **A draw in [a, b]** is `a + (b − a) ·` (a shuffled draw).

**The order of draws is the whole point.** The same seed grows the same tree only if every draw below happens, in the same order, including draws whose value is then ignored. Where a step says "consume", the draw happens and its value is thrown away.

### Random draws on curves [decompiled]

- **Evaluating a curve with variance at t** is its value at t plus one draw in [−variance, variance]. The draw happens even when the variance is 0.
- **The disturbance curve is used differently:** its variance times its height at t gives a limit *L*, and the result is one draw in [−L, L].

## Growing a tree [decompiled unless tagged otherwise]

### Branch frames

- Every ring of a branch has a frame of three unit vectors in model space:
  - *D* along the branch;
  - *U* and *V*, which span its cross-section.
- The trunk's parent frame is *D* = +X, *U* = +Y, *V* = +Z.
- **Rotating a frame by an angle about a model-space axis** rotates all three vectors about that axis, right-handed.
- **Turning a frame by pitch *p* and yaw *y*** (degrees), with c₁ = cos p, s₁ = sin p, c₂ = cos y and s₂ = sin y:
  - D′ = D·c₁c₂ + U·c₁s₂ − V·s₁
  - U′ = U·c₂ − D·s₂
  - V′ = D·s₁c₂ + U·s₁s₂ + V·c₁
- **Bending a frame by gravity *g*, with the gravity profile at t:**
  1. Let *a* be the angle in degrees between *D* and straight down (−Z).
  2. Let *f* = 1 − |90 − a| / 90. This is 1 for a horizontal branch and 0 for a vertical one.
  3. Let *k* = −2 · (gravity profile evaluated with variance at t − 0.5). This consumes one draw.
  4. The axis is D × (−Z), normalised. If it has zero length, nothing more happens, but the draw in step 3 has already been made.
  5. Rotate the frame about the axis by k · g · a · f degrees.

### The tree

1. Base size = size · 10; variance = size variance · 10.
2. Seed the generator with the file's seed (2005).
3. The tree's size is a draw in [base − variance, base + variance].
4. Seed the generator with the file's seed again.
5. If there is at least one level and the size is positive, grow the trunk as a branch with:
   - level 0;
   - origin at (0, 0, 0);
   - position t = 0 on its parent;
   - the parent frame described above;
   - parent direction +Z;
   - no parent radius.

The branch is grown with the trunk's seed counter starting at the file's seed. Each branch keeps its own seed counter, starting from the value its parent passes it.

### A branch at level *n*

The inputs are:

- the branch's position *t* on its parent, between 0 and 1;
- the attachment point;
- the parent's frame and direction at that point;
- the parent's radius there;
- the branch's seed counter.

All curves are those of level *n*. The steps, in order:

01. **Length:** the length curve with variance at *t*, times the tree's size.
02. **Roll:** a draw in [−180, 180].
03. **Start angle:** the start angle curve with variance at *t*.
04. **Gravity:** the gravity curve with variance at *t*.
05. **Radius scale:** the radius curve with variance at *t*, times the tree's size.
06. **Flexibility:** consume the flexibility curve with variance at *t*.
07. **Radius limit:** this applies only if the branch has a parent radius. Evaluate the radius profile with variance at 0 and multiply by the radius scale. If that is over 0.85 times the parent radius, set the radius scale to 0.85 times the parent radius. Without a parent radius, no draw happens here.
08. **No segments:** if the length segment count is below 1, the branch ends here, with no geometry and no children.
09. **Texture scales** (no draws):
    - **U scale:** the U tiling if U is absolute, otherwise U tiling · radius scale · 2π.
    - **V scale:** the V tiling if V is absolute, otherwise (length / tree size) · V tiling.
    - **Twist:** the level's trunk tiling twist, negated if the seed counter is odd.
    - **V offset:** roll + 0.5 + t if the level's random V offset is set, otherwise 0.
10. **Segment spacing:** *pack* is the level's segments pack (default 1). Ring *i* of *N* lies at fraction (i / N)^pack along the branch.
11. **Ring 0:**
    1. Yaw: one disturbance draw at 0.
    2. Pitch: one disturbance draw at 0.
    3. Position: the attachment point.
    4. Frame: the parent's frame, rotated by the roll about the parent's direction, then turned by (start angle + pitch, yaw).
    5. Radius: the radius profile with variance at 0, times the radius scale.
    6. Consume the flexibility profile with variance at 0.
    7. Bend the frame by gravity at 0.
12. **Rings 1 to N**, each at fraction *f* as in step 10. Note that the draws come in a different order than in ring 0:
    1. Radius: the radius profile with variance at *f*, times the radius scale.
    2. Consume the flexibility profile with variance at *f*.
    3. Frame: the previous ring's frame, bent by gravity at *f*.
    4. Yaw: one disturbance draw at *f*.
    5. Pitch: one disturbance draw at *f*.
    6. Turn the frame by (pitch, yaw).
    7. Distance along the branch: *f* · length.
    8. Position: the previous ring's position, plus the previous ring's *D* times the difference in distance.
13. **Children:** the last level only describes the stalk between a twig and its leaves, so a branch at the last level has no children. A branch at the second-to-last level grows leaves. Any other branch grows branches.
    - **Count:** ⌊generation frequency · length / tree size⌋. [OpenMW: at most 200000 children per tree, against broken files]
    - **For each child:**
      1. Branch children only: add 3 to the seed counter and seed the generator with it.
      2. **Position on this branch:**
         - The first branch child: a draw in [first + 0.85 · (last − first), first + 0.95 · (last − first)], so that the branch doesn't end bare.
         - Every other child, and every leaf: a draw in [first, last].
      3. Branch children only: seed the generator with the counter again, then consume one draw in [0, 100].
      4. **Attachment point:**
         - Distance along this branch = position · length, clamped to [0, length].
         - The ring below is the last ring whose successor's distance is at most that, but never the final ring.
         - Interpolate the point and the radius linearly between that ring and the next.
      5. **The child's own *t*:** (position − first) / (last − first), or 1 if first equals last.
      6. **Grow it:**
         - A branch: at level *n* + 1, with the ring below's frame, that frame's *D* as the parent direction, the interpolated radius and the current seed counter.
         - A leaf: as below, with the ring below's frame and this branch's origin as the twig origin.

### A leaf

The curves come from the last level. The leaf settings come from the header's leaf data.

1. **Stalk length:** the last level's length curve with variance at *t*, times the tree's size, but at least 0.01.
2. **Frame:** start from the ring's frame. Rotate it by a draw in [−180, 180] about its *D*, then turn it by (60°, 0). The 60° bud angle isn't in the file.
3. **Position:** the attachment point plus *D* times the stalk length.
4. **No leaf maps:** if there are none, stop. The draws above have still been made.
5. **Map choice:** with more than one map, the map index is ⌊a draw in \[0, count)⌋, capped at count − 1. No draw happens with a single map.
6. **Placement collision:** this applies in mode 1 or 2.
   - The minimum spacing is max(map size x, map size y) · base size · placement tolerance.
   - The leaf is dropped if an earlier leaf lies closer than that spacing on all three axes. Mode 1 compares only with the earlier leaves of the same twig; mode 2 compares with every earlier leaf of the tree.
7. **Normal:** from the twig origin to the leaf, normalised, so that a twig's leaves are lit as one rounded clump. If that has zero length, use *D*. [observed]

### Branch geometry

- **Vertices:** each ring gets *S* + 1 vertices, where *S* is the level's cross-section segment count (at least 3 [OpenMW]); the first vertex is repeated at the seam. Vertex *k* is at angle θ = 2πk/S:
  - position: ring position + (U·cos θ + V·sin θ) · ring radius;
  - normal: (U·cos θ + V·sin θ);
  - texture coordinate: (k/S · U scale + twist · f, (f + V offset) · V scale), where *f* is the ring's fraction along the branch.
- **Triangles:** each quad between neighbouring rings is two triangles.

## What OpenMW does that the original doesn't [OpenMW]

- **Leaf cards:** the original turns each leaf card to face the camera and rocks it in the wind. OpenMW currently gives each card a fixed random orientation, so the cards can be merged into paged chunks as plain geometry.
  - The orientations come from a second generator seeded with the file's seed: per leaf, one draw for z in [−1, 1] and one for an angle in [0, 2π].
  - A card is map size x by map size y times the base size, with its pivot at the map's origin. It's textured from its composite-map quad when the TREE record names a leaf texture.
- **Far LOD:** beyond the far LOD distance (2001, times 10), the tree is replaced by its billboard image, which turns about its up axis. The billboard is sized to the tree's bounds, not to the TREE record's billboard size. The switch uses horizontal distance, so trees seen from above don't vanish.
- **Ignored fields:** the near LOD distance (2003) is read but not used.

## Not implemented yet

These are needed before the same seed grows the same tree as the original:

- trunk flares;
- fronds;
- blossoms;
- branch and leaf LODs;
- wind;
- the lighting fade;
- per-reference seeds: the TREE record lists more seeds, which needs the seed in the model's cache key.

## Writing code from this document

This document is the only input for code that grows trees. Whoever writes or changes that code works from this document, the `.spt` files and the game's data, and not from any disassembly or decompiled output of the game. If something here is unclear or wrong, fix this document first and then the code. Check the result against oracles: the original runtime's output for the same files and seeds, run under an emulator.
