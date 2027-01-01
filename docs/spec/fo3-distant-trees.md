# Fallout 3's distant trees

|  |  |
| -- | -- |
| Specification version | 7 |
| Games | Fallout 3 |

Fallout 3 draws trees beyond the loaded cells from its own files, not from
`.spt` trees: a list of tree types per worldspace and blocks of placed trees,
each drawn as two crossed textured quads. This document covers both files
and how the game draws them. Oblivion's distant trees are the billboards in
spt-in-play.md.

**None of them is a `.spt` tree.** Of the 27,469 references the shipped files
name, 27,466 are of static models (STAT records), one is of a weapon and two
are not in `Fallout3.esm`. None is of a TREE record, so Fallout 3's `.spt` trees
have no distant form. [file]

All of this is for the engine. A library that grows `.spt` trees needs none of it.

## Versions

| Version | Change |
| -- | -- |
| 1 | First version |
| 2 | Alpha test, blending and mipmap bias |
| 3 | An oracle for the placed corners; the fog; which blocks are loaded, and that level 4 never is |
| 4 | Hiding a tree whose reference is loaded, with which form ID and when it goes wrong; the silhouette shader is for water reflections; the trees are static models, not `.spt` trees; oracles for the atlas and the switches |
| 5 | The light: which way the sun's direction points, and where it's limited; the fog's distance |
| 6 | The other two switches for looking for trees |
| 7 | Says that the document is for engines. No fact changed |

## Sources

Tags as in [README.md](README.md). [file] facts were checked on every such
file Fallout 3 ships (`Fallout - Meshes.bsa`): four type lists and 75 block
files, all for the worldspaces `wasteland`, `dcworld09`, `dcworld18` and
`washmontop`. [game] facts about drawing come from the game's compiled
shaders.

## Files

All numbers little-endian; an int is 32 bits, a float an IEEE single.

- `Meshes\Landscape\LOD\<worldspace>\Trees\TreeTypes.lst`: the tree types.
- `Meshes\Landscape\LOD\<worldspace>\Trees\<worldspace>.Level<n>.X<x>.Y<y>.DTL`:
  the trees of one block of the worldspace's distant land, *n* its level
  (the shipped files use 4 and 8, the game only 8) and (*x*, *y*) its corner. [decompiled]
  [file]
- The texture: one atlas for every type,
  `Textures\Landscape\Trees\TreeSwampLOD.dds` for a worldspace whose name
  starts with `DLC4`, in capitals, else
  `Textures\Landscape\Trees\TreeDeadLOD.dds`.
  [oracle: spt-fo3-distant-tree-atlas]

### TreeTypes.lst

An int, the number of types, then that many records of 32 bytes:
[decompiled] [file]

| Offset | Value | Meaning |
| -- | -- | -- |
| 0 | int | the type's number; equal to its position in the shipped files, and the game looks types up by position |
| 4 | float | width |
| 8 | float | height |
| 12 | 2 floats | texture coordinates (*u*₀, *v*₀) of the type's rectangle on the atlas: the top-left |
| 20 | 2 floats | (*u*₁, *v*₁): the bottom-right |
| 28 | int | 0 in the files; the game puts its own data there |

Bytes after the last record are ignored (the Wasteland list has 32).
[decompiled] [file]

### The .DTL block file

An int, the number of groups. Each group: an int, the tree type (a position
in the type list; a type past the end is skipped), an int, the number of
trees, then that many records of 32 bytes: [decompiled] [file]

| Offset | Value | Meaning |
| -- | -- | -- |
| 0 | 3 floats | position (*x*, *y*, *z*) |
| 12 | float | rotation about the vertical axis, radians |
| 16 | float | scale |
| 20 | int | form ID of the tree's reference (*Hidden trees* says how it is compared) |
| 24 | int | not used: the game overwrites it |
| 28 | 4 bytes | not used: the first is the game's "hidden" flag, cleared on load (the files hold 0, 255, 255, 255) |

A type may appear in more than one group of a file. Bytes after the last
group are ignored; 37 of the 75 shipped files have some. [decompiled] [file]

### Which blocks are loaded

- **Only blocks of level 8 are ever loaded.** The distant land is a tree of
  squares, each split into four of half the size, and trees belong to the squares
  of 8 × 8 cells. Larger ones pass the question on to their quarters, smaller ones
  are never asked. [oracle: spt-fo3-distant-tree-loading]
- A square of level 8 has its trees while *d* < `fTreeLoadDistance`, and drops
  them as soon as *d* ≥ that. *d* is the horizontal distance from the viewer to
  the square, 0 inside it: √(*a*² + *b*²), with *a* and *b* the distances outside
  it along *x* and *y*. Height plays no part, and there is no margin between
  loading and dropping. [oracle: spt-fo3-distant-tree-loading]
- The square is 8 · 4096 = 32,768 units wide, from the corner in the file's
  name. [oracle: spt-fo3-distant-tree-loading]
- `fTreeLoadDistance` (`[TerrainManager]`) is 0, 25,000, 26,000 or 40,000 in the
  shipped quality settings, low to very high. At 0 there are no distant trees.
  [game] With `bUseDistantTrees` (`[TerrainManager]`, default on) off, the game
  stops looking for blocks to load or drop.
  [oracle: spt-fo3-distant-tree-switches]
- Two more switches must be on for that, and always are in the unmodified game.
  They stop the distant land as a whole, not only its trees. The oracle's
  `land_manager` is the setting `bUseNewTerrainSystem` (`[TerrainManager]`), on
  both in the program and in the shipped `Fallout_default.ini`. Its
  `distant_land` isn't a setting but a value fixed at on, which no code found
  changes. An engine needs neither. [decompiled] [game]
  [oracle: spt-fo3-distant-tree-switches]
- The four level 4 files, all of `dcworld09`, are therefore leftovers. They
  hold 163 trees, and **each of them is also in that worldspace's level 8 files**
  (which hold 186), of the same type; 158 differ only in rotation. A reader
  that draws both levels draws these trees twice. [file]
- No tree is in two blocks of one level. Two Wasteland trees stand outside their
  block's square; they come and go with the block. [file]

### Hidden trees

A tree that stands in a loaded cell as a real reference must not be drawn from
the block as well, so the game hides it there.

- The game hides a tree when its reference gets its model in a loaded cell, and
  when the reference is disabled. It shows the tree again when the cell is
  unloaded, unless the reference is disabled. Only references whose base record
  has the flag 0x40 in its header take part. [decompiled] The records of all
  but two of those static models' references have it; the two trees without it
  therefore never hide; no TREE record in `Fallout3.esm` has it. [file]
- The tree is found by its form ID, inside the block at the reference's
  position. The ID looked up is the lowest 24 bits of the reference's, plus
  `01` as the highest byte when the plugin the reference comes from has masters
  itself, else `00`. So the load order doesn't matter.
  [oracle: spt-fo3-distant-tree-form-ids]
- A hidden tree is drawn with scale 0. [oracle: spt-fo3-distant-tree-hiding]
- When the block isn't there yet, the reference waits and the tree is hidden at
  a later update, once there is a block. When the block is there but its file
  is not read yet, the ID waits in the block and the tree is hidden as soon as
  the file is read. [oracle: spt-fo3-distant-tree-hiding]
- Showing a tree again does not undo a wait. A tree that is hidden and shown
  again before its file is read is hidden when it is, and stays hidden until
  it is shown once more. [oracle: spt-fo3-distant-tree-hiding] That is a fault
  of the game: a reader that tracks which references are loaded needs none of it.

## Drawing

[decompiled] [game]

1. Each type is two crossed quads with *w* = width / 2 and *h* = height:
   (−*w*, 0, *h*), (*w*, 0, *h*), (−*w*, 0, 0), (*w*, 0, 0) and (0, −*w*, *h*),
   (0, *w*, *h*), (0, −*w*, 0), (0, *w*, 0), with texture coordinates
   (*u*₀, *v*₀), (*u*₁, *v*₀), (*u*₀, *v*₁), (*u*₁, *v*₁) for the four
   corners of each quad, and triangles (0, 1, 2) and (1, 3, 2) of each quad.

2. Each tree: the type's corners times the tree's scale, turned about the
   vertical axis (*x*′ = cos *r* · *x* − sin *r* · *y*, *y*′ = sin *r* · *x* +
   cos *r* · *y*, *z* unchanged), then moved to the tree's position. Steps 1
   and 2: [oracle: spt-fo3-distant-tree-corners]

3. A hidden tree (above) is drawn with scale 0.

4. Colour: the texture's colour times *l* = ambient + the sun's diffuse
   colour · *z*, the same for every tree. It is blended
   toward the fog colour by (1 − clamp((fog end − *d*) / (fog end − fog
   start), 0, 1)) ^ fog power, *d* the length of the vertex's clip-space
   (*x*, *y*, *z*). [game] The output's alpha is the texture's.

   *z* is that of the direction **toward the sun**: the direction the sun's
   light travels in, negated and normalised, so 1 with the sun straight
   overhead. A direction of length 0 stays 0, which leaves the ambient light.
   [oracle: spt-fo3-distant-tree-light]

   *z* isn't limited: light from below makes it negative, and the diffuse
   colour is then taken away from the ambient. [oracle: spt-fo3-distant-tree-light]
   Only the sum *l* is limited to 0…1 per channel, before the texture and the
   fog, because it reaches the pixel shader as a vertex colour and Direct3D 9
   limits those below shader model 3. [game] \[docs: Microsoft, *Writing HLSL
   Shaders in Direct3D 9*\] So a tree is never brighter than its texture.

   A second pixel shader draws a silhouette: the vertex colour blended toward
   fog, with the texture's alpha. It has a drawing mode of its own; every
   other mode uses the shader above, and one draws no distant trees at all.
   [oracle: spt-fo3-distant-tree-passes] The game uses the silhouette mode for
   what is reflected in water, when `bAutoWaterSilhouetteReflections`
   (`[Water]`) or `bForceLowDetailReflections` is on. The first is on by
   default and in every shipped quality setting but the highest, so distant
   trees are reflected as flat shapes there. [decompiled] [game]

5. Alpha test: a pixel is kept when the texture's alpha is **greater than
   128** (of 255). No blending. [oracle: spt-fo3-billboard-alpha-test]

6. Mipmap bias: none. The game reads `fLocalTreeMipMapLODBias` (−0.25) and
   `fLODTreeMipMapLODBias` (−0.75) from its settings, but nothing except a
   console command reads them back, so they change nothing, on distant or
   grown trees. The only bias found in the game's drawing code comes from another
   setting, for the noise on distant land. [decompiled]

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| Every shipped .DTL file read as above | every group and tree within the file | [file] |
| Wasteland's type list, 292 bytes for 8 types | the last 32 bytes ignored | [file] [decompiled] |
| A tree hidden, shown and hidden again, before and after its block and its file are there | scale 0 or its own, the other tree of the block untouched | [oracle: spt-fo3-distant-tree-hiding] |
| Hidden, then shown before the file is read | hidden | [oracle: spt-fo3-distant-tree-hiding] |
| Reference 050A1234 from a plugin with masters, and without | looked up as 010A1234, 000A1234 | [oracle: spt-fo3-distant-tree-form-ids] |
| `bUseDistantTrees` 0 | no block loaded or dropped | [oracle: spt-fo3-distant-tree-switches] |
| The drawing mode of water reflections | the silhouette shader | [oracle: spt-fo3-distant-tree-passes] |
| Trees with several rotations and scales, and scale 0 | corners within single-precision rounding; all at the position | [oracle: spt-fo3-distant-tree-corners] |
| Light travelling straight down, straight up, level, with length 13, and with length 0 | *z* = 1, −1, 0, normalised, 0; *l* before the limit | [oracle: spt-fo3-distant-tree-light] |
| Texture alpha 128 and 129 | dropped, kept | [oracle: spt-fo3-billboard-alpha-test] |
| Viewers around a block at three load distances, also exactly at the distance | loaded only when nearer | [oracle: spt-fo3-distant-tree-loading] |
| A level 4 block | never loaded | [oracle: spt-fo3-distant-tree-loading] |
| Worldspaces named DLC4…, dlc4… and DLC04 | the swamp atlas for the first only | [oracle: spt-fo3-distant-tree-atlas] |

## Open questions

- What the extra bytes after the groups were for; the game doesn't read
  them.
