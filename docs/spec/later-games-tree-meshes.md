# Trees in the later games' meshes

|  |  |
| -- | -- |
| Specification version | 3 |
| Games | Fallout 3, Fallout: New Vegas, Skyrim, Fallout 4 |

What the games after Oblivion keep about trees in NIF meshes and plugin
records, and which of it concerns this library. In short: nothing in a NIF
does. Fallout 4 has no tree format of its own at all.

Version 2 moves Skyrim's swaying trees to their own document.

## Fallout 4's distant trees

- Fallout 4 keeps distant trees as ordinary distant objects. Its trees are
  static records (STAT), not tree records: of the 176 STAT records with a model
  under `Landscape\Trees`, 54 have distant meshes and the flag for it.
  `Fallout4.esm` has a single TREE record, a test cloth. [game]

- A STAT record names up to four distant meshes, one per block level (4, 8,
  16, 32), in its MNAM field: four names of 260 bytes each, zero-padded. The
  trees' are under `Meshes\LOD\Landscape\Trees`. [game]

- Those meshes are already merged into
  `Meshes\Terrain\<worldspace>\Objects\<worldspace>.<level>.<x>.<y>.bto`
  (497 files, levels 4 to 32), textured from
  `Textures\Terrain\<worldspace>\Objects\<worldspace>.Objects.dds` with its
  `_n` and `_s` maps. In the largest worldspace, checked by looking up placed trees: [file]

  | Level | Trees there whole |
  | -- | -- |
  | 4 | 2,348 of 2,365, in 15 files |
  | 8 | 585 of 600, in 10 files |
  | 16, 32 | none to find: 18 of the 54 records name a mesh for these levels, and none of the 18 is placed in that worldspace |

  "Whole" means that at least nine in ten of the vertices of the tree's mesh for that level, turned, scaled and moved
  as the reference says, lie close to one in the file (4 units at level 4, 8 at level 8). Positions in the file are
  the world's. Why a few aren't there wasn't looked into.

- **The game draws distant trees from these files and from nowhere else.** With the matched trees' vertices drawn together to a
  point in the 15 files, those trees are gone and the rest of the land is as before. With all vertices of the 15 files
  drawn together, no distant tree is left in their area. [observed]

- Trees also stand in static collections (SCOL): 78 of 2,617 hold one or more. The collections with trees name no distant mesh of their
  own. [game]

- **A `.bto` file is a NIF** (version 20.2.0.7, user version 130), with
  ordinary nodes, shapes and shader properties and no block type of its own for
  trees. It belongs to the NIF reader, not to this library. [file]

- The two tree type lists, `sanctuaryhillsworld.lst` and `diamondcity.lst`, are
  **empty**: four zero bytes, as in
  [skyrim-distant-trees.md](skyrim-distant-trees.md). There is no `.btt` file,
  and the largest worldspace has no list. So Fallout 4 has the older system's
  files but nothing in them. [file]

- The settings files still give `fTreeLoadDistance` (25,000 on low, 75,000
  otherwise). [game] It has nothing to act on: with 0 the distant trees are the same as with 75,000. [observed]

## Tree data inside NIF meshes

Checked over every mesh in each game's main archive (for New Vegas and Fallout 4,
those of trees and landscape). [file]

| Game | Tree data in the meshes |
| -- | -- |
| Fallout 3, New Vegas | none. The only block type named after trees is a collision shape's search tree, and Fallout 3's two meshes with a wind modifier are particle effects |
| Skyrim | of 121 meshes under `Landscape\Trees`, 35 have a tree node and 11 a leaf animation node as root; the other 75 have the ordinary fading root |
| Fallout 4 | of 360, 90 have a leaf animation node and one a tree node |

- These nodes are blocks of the NIF format, read with the rest of the mesh, and
  they tell the renderer to sway it. In Skyrim the amounts are in the tree
  record: CNAM, 48 bytes, on all 154 TREE records of `Skyrim.esm`. [game]
  [skyrim-grown-trees.md](skyrim-grown-trees.md) says what is known of that.
- So wind and levels of detail of NIF trees stay with the NIF reader and the
  engine. This library needs neither for any of the four games: Fallout 3 and
  New Vegas get both from their `.spt` files, and Skyrim's and Fallout 4's trees
  have nothing to do with SpeedTree 4.

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| Fallout 4's two `.lst` files, read as Skyrim's | no types, no error | [file] |
