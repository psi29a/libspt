# Fallout 3's distant trees

|  |  |
| -- | -- |
| Specification version | 3 |
| Games | Fallout 3 |

Fallout 3 draws trees beyond the loaded cells from its own files, not from
`.spt` trees: a list of tree types per worldspace and blocks of placed trees,
each drawn as two crossed textured quads. This document covers both files
and how the game draws them. Oblivion's distant trees are the billboards in
spt-in-play.md.

## Versions

| Version | Change |
| -- | -- |
| 1 | First version |
| 2 | Alpha test, blending and mipmap bias |
| 3 | An oracle for the placed corners; the fog; which blocks are loaded, and that level 4 never is |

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
  starts with `DLC4`, else `Textures\Landscape\Trees\TreeDeadLOD.dds`.
  [decompiled]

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
| 20 | int | form ID of the tree's reference |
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
  `bUseDistantTrees` turns them off as well. [game] [decompiled]
- The four level 4 files, all of `dcworld09`, are therefore leftovers. They
  hold 163 trees, and **each of them is also in that worldspace's level 8 files**
  (which hold 186), of the same type; 158 differ only in rotation. A reader
  that draws both levels draws these trees twice. [file]
- No tree is in two blocks of one level. Two Wasteland trees stand outside their
  block's square; they come and go with the block. [file]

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
3. A tree whose reference is loaded nearby is hidden (drawn with scale 0);
   the game finds it by the form ID.
4. Colour: the texture's colour times (ambient + the sun's diffuse colour ·
   the z of the sun's direction), the same for every tree. It is blended
   toward the fog colour by (1 − clamp((fog end − *d*) / (fog end − fog
   start), 0, 1)) ^ fog power, *d* the distance. [game] The output's
   alpha is the texture's. A second pixel shader draws a silhouette: the
   vertex colour blended toward fog, with the texture's alpha.
5. Alpha test: a pixel is kept when the texture's alpha is **greater than
   128** (of 255). No blending. [oracle: spt-fo3-billboard-alpha-test]
6. Mipmap bias: none. The game reads `fLocalTreeMipMapLODBias` (−0.25) and
   `fLODTreeMipMapLODBias` (−0.75) from its settings, but only a console
   command was found to use them, so they change nothing, on distant or grown
   trees. [decompiled] [hypothesis]

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| Every shipped .DTL file read as above | every group and tree within the file | [file] |
| Wasteland's type list, 292 bytes for 8 types | the last 32 bytes ignored | [file] [decompiled] |
| A tree whose reference is loaded | not drawn | [decompiled] |
| Trees with several rotations and scales, and scale 0 | corners within single-precision rounding; all at the position | [oracle: spt-fo3-distant-tree-corners] |
| Texture alpha 128 and 129 | dropped, kept | [oracle: spt-fo3-billboard-alpha-test] |
| Viewers around a block at three load distances, also exactly at the distance | loaded only when nearer | [oracle: spt-fo3-distant-tree-loading] |
| A level 4 block | never loaded | [oracle: spt-fo3-distant-tree-loading] |
| A worldspace named DLC4… | the swamp atlas | [decompiled] |

## Open questions

- What the extra bytes after the groups were for; the game doesn't read
  them.
