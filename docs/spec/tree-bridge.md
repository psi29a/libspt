# The tree bridge

|  |  |
| -- | -- |
| Specification version | 2 |
| Games | Oblivion |

A plugin for the original game lets libspt grow its trees (#139). The plugin knows the game and nothing of libspt; the **bridge** is a DLL
that knows libspt and nothing of the game. This document is what they agree on. The interface is our own design, not the original's.
An engine that uses libspt directly doesn't need it.

## Sources

- **spt-growth.md**: every value below is one that spt-growth.md describes, with the oracles named there. Nothing here is a new rule for
  growing.
- **[observed]**: the plugin of `re/plugin` in the running game. With a stand-in for the bridge that hands out trees libspt grew
  beforehand, all 368 combinations of tree and seed in Oblivion's tree records with a seed of their own had the same bits as the game's, in each array below. The picture was the same to the pixel, as far as two runs of the game itself are.
  With libspt's own bridge the result was the same: *In the running game*.
- **[oracle: spt-too-large]**: Oblivion's growth and its mesh builders, run on the made-up file with more sides, pieces, branches or leaves, with every
  write checked against the buffer it goes to. One row per LOD of the branches and of the leaves. `grown` and `indices_grown` are what was grown,
  `handed_out` and `indices_handed_out` the counts the game's library gives with it, `mesh_vertices` the vertices of the game's leaf mesh. The last two columns say how many
  bytes past the end of a buffer growth and the mesh builder write.

## The DLL

- A 32-bit Windows DLL, `spt-bridge.dll`, which needs nothing but the DLLs that come with Windows.
- Three functions with C linkage and the `cdecl` calling convention, exported under exactly these names:

| Function | Does |
| -- | -- |
| `uint32_t spt_bridge_version(void)` | returns 1, the version of this interface |
| `int32_t spt_bridge_grow(const Request *, Tree *)` | grows a tree and fills *Tree*; returns 0, or another number if it couldn't, and then *Tree* needs no freeing |
| `void spt_bridge_free(Tree *)` | frees what the call before made |

- No exception may leave a function.
- The game calls with a stack that is only aligned to four bytes, and may have set the x87 unit to 24 bits. Trees must be grown as at
  53 bits all the same (spt-growth.md, *The x87's precision in the games*).
- The plugin calls from one thread at a time, but not always from the same one. [observed]

## The structures

Plain C structures with the compiler's normal alignment, in this order. Pointers are 4 bytes. What *Tree* points to belongs to the bridge and stays as it is
until `spt_bridge_free`. An array without items may be a null pointer.

**Request**

| Field | Type | Meaning |
| -- | -- | -- |
| structure size | uint32 | bytes in this structure, set by the caller |
| game | uint32 | whose rules: 0 Oblivion, 1 Fallout 3 |
| file | const void \* | the `.spt` file's bytes |
| file size | uint32 |  |
| seed | uint32 | the tree's seed, never 0 |
| branch dimming | float | as the game gives it to the tree (spt-in-play.md, *The tree record's values*) |
| leaf dimming | float | the same |

Everything else is as the games set it before growth (spt-growth.md, *What the games set before growth*), with four wind matrices.

**Tree**

| Field | Type | Meaning |
| -- | -- | -- |
| structure size | uint32 | bytes in this structure, set by the caller |
| vertex count | uint32 | of all branches |
| positions, normals, binormals, tangents | 4 × const float \* | 3 per vertex |
| texture coordinates | const float \* | 2 per vertex, *v* negated as the games draw it |
| colours | const uint8 \* | 3 per vertex: red, green, blue |
| wind weights | const float \* | 1 per vertex |
| wind matrices | const uint8 \* | 1 per vertex, 0 to 3 |
| branch LOD count | uint32 |  |
| branch LODs | const BranchLod \* | the most detailed first |
| leaf LOD count | uint32 |  |
| leaf LODs | const LeafLod \* | the most detailed first |
| bounds | 7 floats | the box's smallest *x*, *y*, *z*, its largest, and the radius (spt-growth.md, *Bounds*) |
| owner | void \* | for the bridge's own use |

**BranchLod**

| Field | Type | Meaning |
| -- | -- | -- |
| strip count | uint32 |  |
| strip lengths | const uint16 \* | 1 per strip |
| indices | const uint16 \* | all strips' indices, one after the other |

**LeafLod**

| Field | Type | Meaning |
| -- | -- | -- |
| leaf count | uint32 |  |
| positions, normals | 2 × const float \* | 3 per leaf |
| colours | const uint8 \* | 3 per leaf |
| cards | const uint8 \* | 1 per leaf: groups · entry + group (spt-growth.md, *Leaf LOD*) |
| maps | const uint8 \* | 1 per leaf: its map entry |
| corners | const float \* | 8 per leaf: the four corners of its card at this LOD, across and up |
| texture coordinates | const float \* | 8 per leaf: *u* and *v* of the four corners, *v* negated as the games draw it |
| wind weights | const float \* | 1 per leaf |
| wind matrices | const uint8 \* | 1 per leaf, 0 to 3 |

## Trees that are too large

The game counts in 16 bits and never checks. So a tree can be too large in four ways, and the bridge can't make any of them work. This is about the game and its plugin. libspt
itself can grow such a tree, and an engine with 32-bit indices can draw it.

| Too large | What the game does with its own tree | In the running game |
| -- | -- | -- |
| One branch whose own strip has more than 65,535 indices | makes room for the count modulo 65,536 and writes the whole strip: at least 131,071 bytes past the buffer's end, while growing | stops at once [observed] |
| The branches of an LOD that are each short enough, but joined have more than 65,535 | keeps the count modulo 65,536 and draws that many from the start of the joined strip. The other branches are missing | runs, with branches missing [observed] |
| More than 65,535 vertices | hands out the count and the indices modulo 65,536. Its mesh builder marks the vertices in use in a buffer of that count, so a larger index writes past its end | stops at once [observed] |
| 16,384 leaves or more in one LOD | its leaf mesh has 4 vertices per leaf, also counted modulo 65,536. It makes room for that count and writes all of them | stops at once [observed] |

[decompiled] [oracle: spt-too-large] Each was tried with a made-up tree in a cell of its own. The same trees just under the limits load and are drawn:
a trunk of 255 sides with 64,764 indices, and a tree of 14,979 leaves. [observed]

- **A strip can't be split in several.** The game's mesh takes the first strip only [decompiled], and its library never hands out more than one
  [oracle: spt-too-large]. The plugin writes libspt's numbers over the game's own arrays, so it also needs the same strips as the game has. The strip count is 1, or 0 in an LOD without branches.
- **The bridge returns a number other than 0** for a tree with more than 65,535 vertices, or with a longer strip in any LOD. The plugin then leaves the game's own tree
  alone. This doesn't save the game from the crashes above: they happen without the plugin too.
- Leaves don't need a check of their own. The leaf count fits the interface, and the game stops by itself from 16,384.

## In the running game

With the plugin of `re/plugin` and libspt's own bridge in Oblivion, under Proton: [observed]

- All 368 combinations of tree and seed had the same bits as the game's own trees, in every array. So did the two tree records without a seed, which get one
  from the game.
- On foot in six places in Tamriel and the Shivering Isles: 77 trees, all with the same bits. So none of them was
  grown at 24 bits: that gives other last bits (spt-growth.md, *The x87's precision in the games*). When the game does grow one on its main thread, the plugin
  replaces it by the same tree at 53 bits, and its log shows the difference.
- The pictures of the cell with the 368 trees: two starts with the plugin and two without differ in 22 to 51 of 1,228,800 pixels. The two with the plugin differ in 68 from each other, the
  two without in 5.
- Time: libspt took 0.8 s for the 368 trees, the game's own growth 3.2 s. For a single tree that's at most 8.8 ms and 42.4 ms. libspt was faster for each of them, usually about four
  times. The game still grows its own tree first, so with the plugin it waits for both.

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| A tree through the DLL and the same through the library | the same bits in every array | spt-growth.md |
| The same with the x87 set to 24 bits before the call, and called with a stack aligned to four bytes | the same bits again, and the x87's setting as it was | *The DLL* |
| An empty file, one cut short, and one that isn't a tree | not 0, nothing to free, no crash | *The DLL* |
| Growing and freeing one tree 1,000 times | memory use stays the same | *The DLL* |
| A tree without leaves, and one without branches | counts of 0 | *The structures* |
| `65,534 indices in one branch` of spt-too-large.tsv | grown, 32,700 vertices | [oracle: spt-too-large] |
| The cases there with more than 65,535 in `grown` or `indices_grown` | not 0, nothing to free | *Trees that are too large* |
| The names in the DLL's list of exports | the three names, without decoration | *The DLL* |

## Open questions

- Fronds aren't in the interface. No shipped tree grows any (spt-growth.md, *Fronds*), but a mod's tree might.
- Fallout 3: the plugin is for Oblivion only.
