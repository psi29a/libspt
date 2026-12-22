# Skyrim's distant trees

|  |  |
| -- | -- |
| Specification version | 1 |
| Games | Skyrim, Skyrim Special Edition |

Skyrim has no `.spt` files. Its grown trees are NIF meshes, but the trees
beyond the loaded cells still come from a small format of their own: a list
of tree types per worldspace, blocks of placed trees and one texture atlas.
It is [Fallout 3's](fo3-distant-trees.md) with other file names and two
fields used differently.

## Sources

Tags as in [README.md](README.md). [file] facts were checked on every such
file of both editions, with Dawnguard, Hearthfire and Dragonborn: nine type
lists, 386 block files and seven atlases each. [game] facts about drawing come
from the 2011 edition's compiled shaders, and names from strings in its
executable. The code itself wasn't read, since the executables are
protected, so how the game loads the files is known only as far as said here.

## Files

All numbers little-endian; an int is 32 bits, a float an IEEE single.
[file]

- `Meshes\Terrain\<worldspace>\Trees\<worldspace>.lst`: the tree types.
- `Meshes\Terrain\<worldspace>\Trees\<worldspace>.<level>.<x>.<y>.btt`: the
  trees of one block. [game] Every shipped block is of level 4: it covers 4 × 4
  cells of 4096 units from its corner cell (*x*, *y*). *x* and *y* are
  multiples of 4 only in Tamriel, Sovngarde and Solstheim. In the other
  four worldspaces they are 1 or 3 more, always the same within one
  worldspace, so don't round to a multiple.
- `Textures\Terrain\<worldspace>\Trees\<worldspace>TreeLOD.dds`: the atlas.
  [game]

The two editions' `.lst` and `.btt` files are byte for byte the same. The
atlases aren't: [file]

|  | Skyrim | Special Edition |
| -- | -- | -- |
| Tamriel | 1024 × 1024, DXT3, 11 mipmaps | 1024 × 1024, 32 bits per pixel, 10 mipmaps |
| Solstheim | 512 × 512, DXT5, 10 mipmaps | 1024 × 1024, DXT5, 11 mipmaps |
| The other five | 512 × 512, DXT3, 10 mipmaps | 1024 × 1024, 32 bits per pixel, 10 mipmaps |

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
  the game clears on load. [hypothesis] for Skyrim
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

[game] unless tagged otherwise, from the 2011 edition's vertex and pixel
shaders for distant trees.

1. A corner (*x*, *y*, *z*) of the type's card is multiplied by the tree's
   scale, turned about the vertical axis (*x*′ = cos *r* · *x* − sin *r* · *y*,
   *y*′ = sin *r* · *x* + cos *r* · *y*), and moved to the tree's position. The
   shader isn't given the camera's direction, only four numbers per tree and
   two more that it uses as cos *r* and sin *r*: **a distant tree doesn't turn towards
   the camera.** That is Fallout 3's formula.
2. The card is two crossed quads, as in Fallout 3. [hypothesis] Nothing in the
   files says so; a tree that never turns needs more than one quad.
3. Light *l* = ambient + sun colour · *s*, with *s* the *z* component of the
   sun's direction as the game hands it over: one value for all trees.
4. Fog amount *f* = min(clamp(*d* · *a* − *b*, 0, 1) ^ *p*, *m*), with *d* the
   length of the corner's clip-space (*x*, *y*, *z*) and *a*, *b*, *p* and *m*
   the game's fog values. Fog colour = near colour + *f* · (far colour − near
   colour).
5. Colour = (texture · *l* · (1 − *f*) + fog colour · *f*) · *k*, *k* a factor
   the game hands over with the ambient light. Alpha is the texture's.
6. A second pair of shaders writes only depth, with the texture's alpha.
7. The alpha test isn't in the shaders. Fallout 3's keeps alpha greater than
   128 of 255. [hypothesis] for Skyrim

There is no normal map: the files name no texture and the shader reads only
the atlas.

### Distance

`fTreeLoadDistance` in `[TerrainManager]` is the distance up to which distant
trees are drawn, in units. [docs: dyndolod.info/Help/Tree-LOD] The shipped
settings, low to highest quality: 12,500, 25,000, 40,000 and 75,000 in the
2011 edition; 12,500 and then 75,000 for the other three in the Special
Edition. [game] In Fallout 3 the setting of the same name is compared with
the distance to the edge of the block
([fo3-distant-trees.md](fo3-distant-trees.md), *Which blocks are loaded*).
[hypothesis] for Skyrim

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| All nine lists and 386 blocks, both editions | each group and tree within the file, each type in the list | [file] |
| A list of four zero bytes | no types, no error | [file] |
| Texture coordinates −0.0005 and 1.001 | accepted | [file] |
| Bytes after the last group | ignored | [file] |
| One type in two groups of a block | both groups' trees | [file] |
| A type past the end of the list (none shipped) | the group skipped, as in Fallout 3 | [hypothesis] |
| Block names such as `dlc2solstheimworld.4.12.16.btt` and with negative corners | level 4, corner (12, 16) | [file] |

## Open questions

- The card's shape, the alpha test and the block distance: only running the
  game, or an executable without copy protection, can tell.
- The Special Edition's shaders: its one shader package has no names in it, so
  the distant trees' shader wasn't identified. The files are the
  same, so its drawing is taken to be the same. [hypothesis]
- `fTreesMidLODSwitchDist` (`[Display]`) is about grown trees, not these files,
  going by its name and values (3,600 to 9,999,999). [hypothesis]
