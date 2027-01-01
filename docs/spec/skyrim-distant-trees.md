# Skyrim's distant trees

|  |  |
| -- | -- |
| Specification version | 6 |
| Games | Skyrim, Skyrim Special Edition |

Skyrim has no `.spt` files. Its grown trees are NIF meshes, but the trees
beyond the loaded cells still come from a small format of their own: a list
of tree types per worldspace, blocks of placed trees and one texture atlas.
It is [Fallout 3's](fo3-distant-trees.md) with other file names and two
fields used differently.

All of this is for the engine. A library that grows `.spt` trees needs none of it.

## Versions

| Version | Change |
| -- | -- |
| 1 | First version |
| 2 | The card's shape, size and place; the Special Edition's shaders and its alpha test; where block corners come from; oracles for the 2011 shaders |
| 3 | Seen in the 2011 edition: its alpha test, which way round the picture is, that trees don't turn, and which blocks are drawn |
| 4 | Seen in the 2011 edition: a distant tree makes way tree by tree, all at once; the viewer's height doesn't count at 41,000 units either |
| 6 | Says that the document is for engines. No fact changed |

## Sources

Tags as in [README.md](README.md). [file] facts were checked on every such
file of both editions, with Dawnguard, Hearthfire and Dragonborn: nine type
lists, 386 block files and seven atlases each. [game] facts about drawing come
from both editions' compiled shaders, which are data files. The games' own code
wasn't read, since the executables are protected, so how the game loads the
files is known only as far as said here.

- **[oracle: skyrim-distant-trees]**: the 2011 edition's shaders for
  distant trees, run on 24 chosen inputs. Beyond the table's columns: the
  projection is left out, the sun's *z* component is 0.65, sun colour
  (0.9, 0.8, 0.7), ambient (0.15, 0.2, 0.25), *k* = 1.25, near and far fog colours
  (0.2, 0.3, 0.4) and (0.7, 0.6, 0.5), texture (0.4, 0.55, 0.3) with alpha 0.6.
- **[observed]**: the 2011 edition, run with a made-up atlas whose bands and halves
  tell alpha and left from right. Antialiasing was off. The Special Edition wasn't
  run, so nothing [observed] is known to hold for it.
- [docs: DynDOLOD] is dyndolod.info/Help/Tree-LOD, the manual of a widely used
  generator of these files.

## Files

All numbers little-endian; an int is 32 bits, a float an IEEE single.
[file]

- `Meshes\Terrain\<worldspace>\Trees\<worldspace>.lst`: the tree types.
- `Meshes\Terrain\<worldspace>\Trees\<worldspace>.<level>.<x>.<y>.btt`: the
  trees of one block. [game] Every shipped block is of level 4: it covers 4 × 4
  cells of 4096 units from its corner cell (*x*, *y*). The corners
  count in steps of 4 from the worldspace's own south-west corner, **not from
  (0, 0)**: that is the first two 16-bit ints of
  `LODSettings\<worldspace>.lod`, (−96, −96) for Tamriel and (−39, −1) for
  Deepwood Redoubt, whose blocks are therefore at odd cells. [file]
- `Textures\Terrain\<worldspace>\Trees\<worldspace>TreeLOD.dds`: the atlas.
  [game]

The two editions' `.lst` and `.btt` files are byte for byte the same. The
atlases aren't: [file]

|  | Skyrim | Special Edition |
| -- | -- | -- |
| Tamriel | 1024 × 1024, DXT3, 11 mipmaps | 1024 × 1024, 32 bits per pixel, 10 mipmaps |
| Solstheim | 512 × 512, DXT5, 10 mipmaps | 1024 × 1024, DXT5, 11 mipmaps |
| The other five | 512 × 512, DXT3, 10 mipmaps | 1024 × 1024, 32 bits per pixel, 10 mipmaps |

In the 2011 edition four of the five atlases listed last (all but the hunters'
headquarters) are Tamriel's without its largest mipmap. In the Special Edition
those four are the same picture as Tamriel's. [file]

### The type list

An int, the number of types, then that many records of 32 bytes: [file]

| Offset | Value | Meaning |
| -- | -- | -- |
| 0 | int | the type's number; always equal to its position |
| 4 | float | width |
| 8 | float | height |
| 12 | 2 floats | (*u*₀, *v*₀) of the type's rectangle on the atlas: the top-left |
| 20 | 2 floats | (*u*₁, *v*₁): the bottom-right |
| 28 | int | always 0 |

- Nothing follows the last record.
- Texture coordinates can lie a little outside 0 to 1 (−0.0005 to 1.001), so
  a reader mustn't refuse them.
- The trunk is at *v*₁. The rectangle's proportions are those of
  the card within a sixth or so.
- **The height is the grown tree's height above its origin**, not that of the
  whole mesh with its roots: 1.00 to 1.09 times the highest vertex for all 34
  types of Tamriel, while roots reach up to 1,188 units below. The width is 0.85
  to 1.06 times the mesh's extent along *x*. [file]
- An **empty list** is four zero bytes: no types. Two worldspaces have
  one (the Soul Cairn and Apocrypha), with neither blocks nor an atlas.
- Each type belongs to one tree record. In Tamriel's list all 34 types and 34
  records pair off. A type can have no trees at all (four in Skuldafn).

### The .btt block

An int, the number of groups. Each group: an int, the tree type (a position
in the type list), an int, the number of trees, then that many records of 32
bytes: [file]

| Offset | Value | Meaning |
| -- | -- | -- |
| 0 | 3 floats | position: exactly the placed reference's |
| 12 | float | rotation about the vertical axis, radians, 0 to 2π. Not the reference's: it has no relation to it, so grown and distant tree stand differently |
| 16 | float | scale: the reference's |
| 20 | int | form ID of the tree's reference |
| 24 | int | the group's position in the file in the four worldspaces of the base game; leftover memory in those of Dawnguard and Dragonborn. Ignore it |
| 28 | int | leftover memory, except that its low byte is always 0. Ignore it |

- The low byte at offset 28 is where Fallout 3 keeps its "hidden" flag, which
  the game clears on load. In Skyrim too, a 1 there hides nothing: with the byte set to 1
  for all 59 trees of a group, every one was still drawn. [observed] That other values do
  nothing either is a [hypothesis]; no file has one.
- The form ID's high byte counts the masters of the plugin the files were made
  from: 0 in the base game's worldspaces, 2 in those of Dawnguard and Dragonborn.
  It isn't the place in the player's load order, so translate it before
  comparing it with a loaded reference. [file]
- In 33 files a type appears in more than one group. Groups aren't sorted by
  type.
- Six Dragonborn files have 192 to 2,112 bytes after the last group; two of
  those lengths aren't multiples of 32. Ignore them, as in Fallout 3.
- A tree can stand just outside its block: four do, by at most 0.3
  units or exactly on the far edge.
- 83 of Tamriel's 40,839 trees have a form ID that `Skyrim.esm` doesn't have.
  They have nothing to be replaced by.

## Drawing

1. The card is **two double-sided quads crossing at a right angle**, both with
   the type's whole picture, always upright. [docs: DynDOLOD]
2. Its corners are those of Fallout 3's: with *w* = width / 2 and *h* = height,
   (±*w*, 0) and (0, ±*w*) across, 0 at the foot and *h* at the top. The foot is
   at the reference's position: that follows from the heights above, and the
   pictures fit it. [observed] The picture's left edge, *u*₀, is at −*w* on both
   quads: (−*w*, 0) and (0, −*w*). Seen from the other side the picture is
   mirrored. [observed]
3. A corner (*x*, *y*, *z*) is multiplied by the tree's scale, turned about the
   vertical axis (*x*′ = cos *r* · *x* − sin *r* · *y*, *y*′ = sin *r* · *x* +
   cos *r* · *y*), and moved to the tree's position. The shader gets cos *r* and
   sin *r*, not the camera's direction. [oracle: skyrim-distant-trees] So **a
   distant tree doesn't turn towards the camera**, and the game doesn't change
   the two values either: two trees, turned by 0.2° and 270.6°, stood as the formula
   says from every side they were seen from. [observed] That is Fallout 3's formula, and the
   Special Edition's too. [game]
4. Light *l* = ambient + sun colour · *s*, with *s* the *z* component of the
   sun's direction as the game hands it over: one value for all trees.
   [oracle: skyrim-distant-trees]
5. Fog amount *f* = min(clamp(*d* · *a* − *b*, 0, 1) ^ *p*, *m*), with *d* the
   length of the corner's clip-space (*x*, *y*, *z*) and *a*, *b*, *p* and *m*
   the game's fog values. Fog colour = near colour + *f* · (far colour − near
   colour). [oracle: skyrim-distant-trees]
6. Colour = (texture · *l* · (1 − *f*) + fog colour · *f*) · *k*, *k* a factor
   the game hands over with the ambient light. Alpha is the texture's.
   [oracle: skyrim-distant-trees]
7. A second pair of shaders writes only depth, with the texture's alpha. [game]

There is no normal map. [docs: DynDOLOD] [game]

### What the Special Edition changes

[game], from its compiled shaders.

- The colour shader has no fog: it writes texture · *l*. Fog is
  probably added later, over the whole picture. [hypothesis] It also writes how
  far the pixel moved since the last frame, and the same fixed value for every tree
  in a third output.
- **The alpha test is in the shader**: a pixel is dropped when its alpha is
  less than a reference value, so one exactly at the value is kept. Fallout 3
  drops that one. The game hands the value over, so it isn't in the files.
- There are two colour shaders, one with that test and one without. The one
  without would draw the atlas's empty parts too.
- The depth shader always tests alpha, and can also thin a tree out in a 4 × 4
  pattern of pixels, by two values stored with each placed tree after cos *r* and
  sin *r*. With (*q*, *a*) those values and *t* the pattern's value for the
  pixel, the pixel is dropped when *q* + *a* · (0.5 − *t*) < 0.5. The colour
  shaders don't read the two values. In fifteenths, by *y* mod 4 across and
  *x* mod 4 down, *t* is:

|  | 0 | 1 | 2 | 3 |
| -- | -- | -- | -- | -- |
| 0 | 1/17 | 8 | 2 | 10 |
| 1 | 12 | 4 | 14 | 6 |
| 2 | 3 | 11 | 1 | 9 |
| 3 | 15 − 1/17 | 7 | 13 | 5 |

### The alpha reference

The 2011 edition keeps a pixel when its alpha is **greater than 128** (of 255), as
Fallout 3 does: 129 is drawn and 128 isn't. [observed]

The Special Edition's isn't known. If it is 128 too [hypothesis], its shader keeps
128 itself. The choice shows little up close: with 128 or with any value from 85 to 170 at most 9 % of the
pixels of Tamriel's largest mipmap change sides. In the distance it matters more in
the Special Edition, where the smaller mipmaps are plain averages and trees
grow thinner at 128 (covered pixels fall from 24 % to 18 % by the sixth); the 2011
edition's mipmaps grow denser instead (24 % to 31 %). [file]

### Distance

- `fTreeLoadDistance` in `[TerrainManager]` is the distance up to which distant
  trees are drawn, in units, and there are no further levels of detail.
  [docs: DynDOLOD] The shipped settings, low to highest quality: 12,500, 25,000,
  40,000 and 75,000 in the 2011 edition; 12,500 and then 75,000 for the other
  three in the Special Edition. [game]
- It is compared with the horizontal distance *d* from the viewer to the edge of
  the block, 0 inside it: √(*a*² + *b*²), with *a* and *b* the distances outside it
  along *x* and *y*. A block's trees all appear together when *d* gets below the
  setting and go together at the same place, without a margin. The viewer's height
  isn't counted: with the viewer 9,800 to 13,700 units above the block's trees, and
  again with 40,800 to 44,700, more than twice the setting, the limit was 20,000 units
  measured horizontally. That is Fallout 3's rule ([fo3-distant-trees.md](fo3-distant-trees.md),
  *Which blocks are loaded*), with blocks of 4 × 4 cells, not 8 × 8. [observed]
- **Distant trees make way one by one**, each when its own grown tree has been
  loaded, not cell by cell. When a cell was loaded for the first time, the cards
  of trees whose mesh was there went in one frame, while a card of another type
  in the same cell stayed 1.2 seconds longer, until its grown tree
  came. When the meshes were still in memory, all went in the same frame.
  [observed]
- A card goes from one frame to the next, without fading or thinning out in dots.
  The grown tree was drawn from the same frame on, or from one or two frames
  earlier (at 60 frames per second); there was never a gap. [observed]
- The reference is found by the form ID. That goes
  wrong when the order of the plugins changes after the files were made. In a
  small worldspace inside a larger one the larger one's trees stay.
  [docs: DynDOLOD]

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| All nine lists and 386 blocks, both editions | each group and tree within the file, each type in the list | [file] |
| A list of four zero bytes | no types, no error | [file] |
| Texture coordinates −0.0005 and 1.001 | accepted | [file] |
| Bytes after the last group | ignored | [file] |
| One type in two groups of a block | both groups' trees | [file] |
| Type 100 with a list of 34 types (no shipped file has a type past the end) | the group skipped, the block's others drawn, as Fallout 3 does for any such type | [observed] |
| Three corners, four placements, two fogs | position, fog and colour within single-precision rounding | [oracle: skyrim-distant-trees] |
| Atlas alpha 128 and 129, 2011 edition | dropped, kept | [observed] |
| A tree turned by 0.2°, seen from the south and from the east | the picture's left half on the left | [observed] |
| The same tree from the north and from the west | the left half on the right | [observed] |
| `fTreeLoadDistance` 20,000, block (12, 0) of Tamriel, viewer at *y* = 8,192, *z* = 9,000 | no trees at *x* = 29,140, all at 29,165, the same on the way back | [observed] |
| The same at *z* = 40,000 | the same | [observed] |
| The first at *y* = −12,000, *z* = 9,000 | no trees at *x* = 33,130, all at 33,170 | [observed] |
| Tamriel's blocks | corners −96 + 4 · *i*, so multiples of 4 | [file] |
| Deepwood Redoubt's blocks | corners −39 + 4 · *i* and −1 + 4 · *j* | [file] |
| Block name `dlc2solstheimworld.4.12.16.btt` | level 4, corner (12, 16) | [file] |
| Block name `tamriel.4.52.-28.btt` | level 4, corner (52, −28) | [file] |

## Open questions

- The Special Edition's alpha reference. The research notes have a test for it.
- What the Special Edition stores in the two thinning values, and when.
