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

## Not compared

Read in OpenMW's code, not measured: bark normals come from the round cross-section
instead of the finished vertices, leaf normals don't use 3001 and 4002, and there
are no branch or leaf LODs and no wind. Every tree grows from the file's seed,
where the games take one from the tree record's list. No shipped tree has fronds.
