# Skyrim's grown trees

|  |  |
| -- | -- |
| Specification version | 1 |
| Games | Skyrim, Skyrim Special Edition |

Skyrim's near trees are NIF meshes, read by a NIF reader and not by this
library. This document says how their leaves sway, which settings they obey, and
what isn't known, for an engine that draws them next to the
[distant trees](skyrim-distant-trees.md).

## Sources

Tags as in [README.md](README.md). [file] facts come from all 121 meshes under
`Landscape\Trees` in the 2011 edition's archive, and the TREE records of
`Skyrim.esm`, `Dawnguard.esm` and `Dragonborn.esm`. [game] facts come from both
editions' compiled shaders and settings files. The executables are protected and
weren't read.

- **[oracle: skyrim-leaf-sway]**: the 2011 edition's plainest swaying shader, run
  on 90 inputs, with the projection left out.
- [docs: xEdit] is xEdit's definition of the TREE record; [docs: Step] is the Step
  wiki's *Skyrim Tree Settings* guide.

## The meshes

[file]

- 46 of the 121 meshes sway: 35 have a tree node as root, 11 a leaf animation
  node. The other 75 have the ordinary fading root and never sway.
- Each tree node names one trunk bone and 1 to 8 branch bones, and its mesh has the
  tree more than once: one copy skinned to those bones, and one or two without a
  skin. The meshes with
  a leaf animation node have no bones.
- A shape sways when bit 29 of its shader's second flags is set. In the trees
  those are the leaves, which are alpha-tested; trunks and branches don't have
  the bit.
- The alpha of a vertex's colour is how much that vertex sways, 0 to 1.
- 116 meshes outside that folder sway the same way, all with a leaf animation
  node: plants, clutter and other landscape.

## The tree record

CNAM is 12 floats. The names are from [docs: xEdit]; the values are [file].

| Position | Name | Most common value |
| -- | -- | -- |
| 0, 1 | trunk flexibility *T*, branch flexibility *B* | 1, 1 |
| 2 | trunk amplitude | 0.04 |
| 3, 4, 5 | front, back and side amplitude | 0.03, 0.04, 0.034 |
| 6, 7, 8 | front, back and side frequency | 0.5, 0.5, 0.4 |
| 9 | leaf flexibility | 1, in every record |
| 10 | leaf amplitude | 0.5 to 10 |
| 11 | leaf frequency | 0.1 to 2.5 |

In 220 of the 234 records values 2 to 8 are just the common values
multiplied by the flexibility: 0.04 · *T*, then 0.03, 0.04, 0.034, 0.5, 0.5 and
0.4 times *B*. So the products are already in the file, and an engine shouldn't
multiply again. [hypothesis] for that conclusion

## How leaves sway

One formula in all 54 of the 2011 edition's swaying vertex shaders, and in the
Special Edition's. [game] [oracle: skyrim-leaf-sway]

1. The shader gets a time *t*, an amplitude *A* and two more numbers whose
   product is the rate *ω*. All are the same for the whole shape.
2. *p* = *x* + *y* + *z* of the vertex as the mesh has it, before bones and
   placement.
3. wave(*v*) = *s*² · (3 − 2 · *s*), with *s* = | 2 · frac(*v* + 0.5) − 1 |: from 0
   at whole *v* to 1 halfway between, and smooth at both.
4. *W* = wave(0.1 · *ω* · *t* + *p*) + 0.1 · wave(0.25 · *ω* · *t* + *p*).
5. The vertex moves by *A* · (alpha of its colour) · *W* along its own normal,
   then goes through the bones, if any. It only ever moves outwards, by at most
   1.1 · *A*. The normal itself stays as it is.

- That *t* is the time is clear from the Special Edition, whose shaders work the
  formula out for this frame and the previous one with *t* alone replaced.
  [game]
- *A* is the record's leaf amplitude and *ω* has its leaf frequency as one factor.
  [hypothesis] The names and ranges fit; what the other factor is isn't
  known (perhaps the wind). `fLeafAnimDampenDistStart` and
  `fLeafAnimDampenDistEnd` (`[Display]`, 3,600 and 4,600) seem to weaken the
  sway with distance. [hypothesis]
- The trunk and the branches move by their bones. How the game moves the bones
  from the other CNAM values is in the protected code, so it isn't known.

## Settings

| Setting | Effect | Shipped values |
| -- | -- | -- |
| `bRenderSkinnedTrees` (`[Trees]`) | whether near trees use the skinned, more detailed copy | 1 |
| `uiMaxSkinnedTreesToRender` (`[Trees]`) | how many trees do so at once | 20; 40 in the Special Edition |
| `fTreesMidLODSwitchDist` (`[Display]`) | up to which distance they may | 3,600, 3,600, 5,000 and 9,999,999, low to very high; 9,999,999 in the Special Edition |
| `fMeshLODLevel1FadeTreeDistance`, `fMeshLODLevel2FadeTreeDistance` (`[Display]`) | the trees' own distances for the meshes' levels of detail | 2,844 and 2,048 |
| `bEnableTrees`, `bEnableTreeAnimations` (`[Trees]`) | 0 makes every tree a plain, still mesh, and the settings above have no effect | not in the files |
| `fUpdateBudget` (`[Trees]`) | 0 stops all sway | not in the files |

Effects: [docs: Step]. Values: [game]. None of them changes the distant trees.

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| Vertex alpha 0, any time | the vertex stays | [oracle: skyrim-leaf-sway] |
| Three positions, three alphas, five times, two amplitudes | positions within single-precision rounding | [oracle: skyrim-leaf-sway] |
| Time 0 at the origin | no movement | [oracle: skyrim-leaf-sway] |

## Open questions

- How the bones move, and the second factor of *ω*.
- Which copy of a tree is drawn beyond `fTreesMidLODSwitchDist` when it has more
  than two.
