# OpenMW's trees against ours

An A/B check from CLEANROOM.md, done on 2026-12-31: the same files and seeds,
grown by libspt's viewer (`--mesh`, built on 2026-12-30) and by OpenMW's
`speedtree-geometry` branch at `fa9df04049`. No question for the specification came
out of it: where they differ, the game is on our side.

## How

- A small program linked to OpenMW's own library grew each file and wrote out
  its branch vertices and leaf centres. OpenMW's worktree wasn't changed.
- All 149 shipped files, each with its own seed, at the games' size (ten times
  the file's). Fallout 3's ten with `--game fallout3` on our side; OpenMW has one
  set of rules.
- "Agrees" means the same number of points and none further off than 0.1 % of the
  tree's size. Leaves are compared with the nearest leaf of the other tree.
- Our side against the game: for all 139 of Oblivion's files the viewer's vertices and
  leaf centres have the hashes of [oracle: spt-in-play], so they are the game's bit for
  bit.

## Result

|  | Trees out of 149 |
| -- | -- |
| Same number of branch vertices | 97 |
| Branches agree | 6 |
| Same number of leaves | 12 |
| Branches and leaves agree | 6 |

The random numbers, the seeds, the order of the draws in a child branch and the
frames are the same: small shrubs agree within a fraction of a unit. In the others
the trunk goes another way and everything on it follows.

## Why

Each cause was switched on in a patched copy of OpenMW's generator, one after
another. All of them are in `docs/spec/spt-growth.md`.

| Added | Branch counts | Branches agree | Leaf counts | Leaves agree too |
| -- | -- | -- | -- | -- |
| nothing | 97 | 6 | 12 | 6 |
| The trunk draws a number for its radius at the base too. OpenMW skips that reading when there is no parent, so every later draw of the trunk is one off | 97 | 24 | 19 | 8 |
| Flares, with their own random source | 97 | 38 | 19 | 8 |
| The number of children computed as (6012 / size) · length in double | 114 | 44 | 20 | 8 |
| Curves read from the table of 500 entries, not clamped to 0…1 | 148 | 148 | 24 | 9 |
| The leaf map picked by a draw up to 1,000,000 modulo the number of maps, and blossoms | 148 | 148 | 20 | 13 |
| Two draws after each leaf that is kept (its group and its colour) | 148 | 148 | 146 | 143 |

With everything on, clamping the table to 0…1 alone brings the last row down to
142, 130, 129 and 125: some curves do leave that range.

Dividing the leaf's distance by the leaf level's 6009 changed nothing in any
shipped file.

The six trees left: `obl/treesilverbirchfreesu` has fewer branch vertices than the game's;
`obl/treesilverbirchforestsu`, its autumn twin, `obl/treewhitepinefree` and
`fo3/oasiselm01` and `02` differ in a leaf or a few. The patched copy doesn't round
every step as the specification says, which is the likely reason; it wasn't traced.

## Leaf light

Measured on 2026-12-31. Both formulas on the same leaves: Oblivion's and Fallout 3's own
growth gave each leaf's normal, shade and card corners, with the leaf dimming and bend
of the tree's record. OpenMW's normal, from the start of the leaf's branch, is what the
game's code gives with fields 3001 and 4002 set to 0. The light is OpenMW's
(ambient + sun · clamp(normal · sun)) against *Leaves* in `docs/spec/tree-lighting.md`,
in the day colours of Oblivion's weather `Clear`, averaged over eight directions of
the sun. 139 trees, 49,101 leaves; six files have no leaves, one has no tree record,
and in three the leaves move when 3001 changes.

Medians over the trees, with the 10th and 90th percentile:

|  | Sun 30° up | Sun 60° up |
| -- | -- | -- |
| OpenMW's light / the game's | 1.51 (1.32 to 1.80) | 1.69 (1.34 to 1.99) |
| The same, with the game's HDR dimmers of 1.3 and 1.2 | 1.28 (1.11 to 1.51) | 1.39 (1.09 to 1.66) |
| Too bright by the missing shade alone | 1.26 (1.13 to 1.55) | 1.26 (1.13 to 1.52) |
| Too bright by the missing bend alone | 1.19 (1.09 to 1.28) | 1.30 (1.09 to 1.56) |
| Difference from 3001 and 4002 alone | 1.00 (0.96 to 1.01) | 1.01 (0.89 to 1.03) |
| The game's light at a card's top corners / its bottom corners (OpenMW: 1) | 1.53 (1.38 to 1.60) | 2.16 (1.84 to 2.47) |

- **The shade** is 0.79 on average and 0.41 for the darkest twentieth of a tree's leaves. This is
  what makes a crown dark inside.
- **The bend** is the record's first value: 2.5 in 137 of the 139 trees and 2 in the others. It outweighs the
  leaf's own normal, so every card is bright at the top and dark at the bottom.
- **The normals** differ by 10° (5° to 27°), which hardly shows.

This is arithmetic, not a comparison of pictures: shadows, tone mapping and the
texture are left out on both sides.

## Not compared

Read in OpenMW's code, not measured: bark normals come from the round cross-section
instead of the finished vertices, and there
are no branch or leaf LODs and no wind. Every tree grows from the file's seed,
where the games take one from the tree record's list. No shipped tree has fronds.
