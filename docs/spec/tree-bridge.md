# The tree bridge

|  |  |
| -- | -- |
| Specification version | 1 |
| Games | Oblivion |

A plugin for the original game lets libspt grow its trees (#139). The plugin knows the game and nothing of libspt; the **bridge** is a DLL
that knows libspt and nothing of the game. This document is what they agree on. The interface is our own design, not the original's.
An engine that uses libspt directly doesn't need it.

## Sources

- **spt-growth.md**: every value below is one that spt-growth.md describes, with the oracles named there. Nothing here is a new rule for
  growing.
- **[observed]**: the plugin of `re/plugin` in the running game. With a stand-in for the bridge that hands out trees libspt grew
  beforehand, all 368 combinations of tree and seed in Oblivion's tree records with a seed of their own had the same bits as the game's, in each array below. The picture was the same to the pixel, as far as two runs of the game itself are.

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

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| A tree through the DLL and the same through the library | the same bits in every array | spt-growth.md |
| The same with the x87 set to 24 bits before the call, and called with a stack aligned to four bytes | the same bits again, and the x87's setting as it was | *The DLL* |
| An empty file, one cut short, and one that isn't a tree | not 0, nothing to free, no crash | *The DLL* |
| Growing and freeing one tree 1,000 times | memory use stays the same | *The DLL* |
| A tree without leaves, and one without branches | counts of 0 | *The structures* |
| The names in the DLL's list of exports | the three names, without decoration | *The DLL* |

## Open questions

- Fronds aren't in the interface. No shipped tree grows any (spt-growth.md, *Fronds*), but a mod's tree might.
- Fallout 3: the plugin is for Oblivion only.
