# Skyrim's grown trees

|  |  |
| -- | -- |
| Specification version | 5 |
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
- **[observed]**: the 2011 edition, run with a made-up flat world, copies of two
  trees' records (an aspen and a pine) with chosen CNAM values, and copies of their
  meshes in which the copies without a skin are smaller, to tell them apart. The Special
  Edition wasn't run, so nothing [observed] is known to hold for it.
- [docs: xEdit] is xEdit's definition of the TREE record; [docs: Step] is the Step
  wiki's *Skyrim Tree Settings* guide.

## The meshes

[file]

- 46 of the 121 meshes sway: 35 have a tree node as root, 11 a leaf animation
  node. The other 75 have the ordinary fading root and never sway.
- Each tree node names one trunk bone and 1 to 8 branch bones, and its mesh has the
  tree more than once: one copy skinned to those bones, and one or two without a
  skin. Only the five aspens have two. There an outer switch holds an inner switch and
  the second copy without a skin; the inner switch holds the skinned copy and the first
  copy without one. The other trees have a single switch of two. The meshes with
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
multiply again. [hypothesis] for that conclusion: the code that uses them is protected,
and none of values 2 to 8 changed anything on screen (see "How branches sway").

## Which copy is drawn

[observed]

- A tree uses its skinned copy up to `fTreesMidLODSwitchDist` from the eye, height
  included. With 3,600, one at about 3,590 did and one at 3,620 didn't, coming and
  going. Each tree changes by itself, at once and **without a fade**: in a film at 60 frames per
  second, three pines walked up to and away from changed five times, each time in a single frame and one tree at a time.
- Of those, only the nearest `uiMaxSkinnedTreesToRender` do. But every tree within about
  half of `fTreesMidLODSwitchDist` does, however many there are: with 3,600 and a limit
  of 1, every tree up to 1,725 away did (six at once in one place), and from 1,912 on only
  the nearest one. With 5,000 and a limit of 2, five trees up to 2,421 away did.
- Every other tree uses a copy without a skin, and with `bRenderSkinnedTrees` 0 all do. For
  the aspens that is the outer switch's copy, seen from 548 to 9,058 units. The inner
  switch's copy without a skin was never seen.
- A copy without a skin stands still: neither its branches nor its leaves
  move. Seen with an aspen and a pine about 1,800 away, whose skinned copies swayed with
  the same values.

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
   then goes through the bones, if any: outwards when *A* is positive, inwards when it is
   negative, by at most 1.1 · |*A*|. The normal itself stays as it is.

- That *t* is the time is clear from the Special Edition, whose shaders work the
  formula out for this frame and the previous one with *t* alone replaced.
  [game]
- *ω* is about 18 times the record's leaf frequency, with *t* in seconds. [observed] Leaf
  frequencies of 0.5, 1, 2 and 4 gave 0.90, 1.80, 3.60 and 7.20 waves a second, which is
  0.1 · *ω*. Films of 55 seconds put the factor within 0.01 of 18. The weather's wind speed
  isn't a factor: 0, 100 and 200 of 255 gave the same.

### The amplitude *A*

[observed] in the 2011 edition, with a made-up tree whose leaves are one square that moves
as a whole

*A* isn't constant. With *a* the record's leaf amplitude, in the mesh's units, and *t* the
same time as above, in seconds:

1. *φ* = 2π · *t* / 66.7
2. *A* = *a* · (sin *φ* + sin 3*φ* + sin 5*φ* + sin 7*φ*) / 4
3. If *A* is positive, multiply it by the distance factor
   (*end* − *d*) / (*end* − *start*), limited to 0 to 1. *d* is the distance from the eye to
   the tree's origin, height included. *start* and *end* are `fLeafAnimDampenDistStart` and
   `fLeafAnimDampenDistEnd` (`[Display]`, 3,600 and 4,600).

- The formula is a fit to what was filmed, not read from the game. Six trees filmed for 55 seconds gave rounds of
  66.64 to 66.70 seconds and 0.248 to 0.255 for each of the four quarters, and it misses the leaves' place by 1
  to 2% of *a*.
- So for 33 seconds the leaves sway outwards from where the mesh has them, in swells of
  different strength, and for the next 33 inwards. |*A*| is at most about 0.735 · *a*.
- **Only the outward half is weakened with distance.** Beyond *end* the leaves stand still for
  33 seconds and then sway at full strength for 33. An engine may prefer to weaken both
  halves.
- The leaf frequency has no effect on the 66.7 seconds: 1 and 2 gave the same.
- Each tree has a *t* of its own: trees side by side are at different places in the round.
  What sets it isn't known.
- The Special Edition wasn't filmed.

## How branches sway

The branches move by their bones. The formula is in the protected code, so it isn't
known. What films of the aspen show, with the leaves' amplitude 0: [observed]

- Only the branch flexibility *B* counts. With *B* 0 the tree stands still, with a
  trunk flexibility of 5 as with the usual values 2 to 8. With *B* 5, a trunk flexibility of 5 or 20, amplitudes
  ten times the usual products and frequencies four times theirs changed nothing
  that could be measured.
- *B* sets both speed and size. The motion is a mix of several rates, and they grow in
  proportion to *B*: two of the strongest are about 0.09 · *B* and 0.19 · *B* a second, for *B* 1, 5 and 10.
  The size grows with *B* too, by a law that wasn't measured.
- The weather's wind speed changes nothing: 0, 100 and 200 of 255 look the same.
- Trees with the same record aren't in step.

## Settings

| Setting | Effect | Shipped values |
| -- | -- | -- |
| `bRenderSkinnedTrees` (`[Trees]`) | whether near trees use the skinned, more detailed copy | 1 |
| `uiMaxSkinnedTreesToRender` (`[Trees]`) | how many trees do so at once; not a hard limit, as every tree within about half of `fTreesMidLODSwitchDist` does too (*Which copy is drawn*) | 20; 40 in the Special Edition |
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
| Leaf frequency 2 | 3.6 waves a second, at wind speed 0, 100 and 200 | [observed] |
| `fTreesMidLODSwitchDist` 3,600, limit 2, the nearest tree | skinned at 3,590, not at 3,620 | [observed] |
| The same distance, limit 20, nine pines from 3,300 to 3,900 away | those up to about 3,585 skinned, those from about 3,602 on not; the same after going away and back | [observed] |
| The same, limit 1, ten trees in a row, the nearest two 1,912 away | one skinned | [observed] |
| Leaf amplitude 100, 4,033 away, dampening 3,600 to 4,600 | *A* up to 41.7 outwards and 73.5 inwards; measured within 2% | [observed] |
| The same, dampening 3,000 to 4,400 | up to 19.3 outwards and 73.5 inwards; the same | [observed] |

## Open questions

- The formula that moves the bones, and whether the trunk flexibility and values 2 to 8 do
  anything in another tree than the aspen.
- When the aspens' first copy without a skin is drawn, if ever.
- What sets each tree's own time *t* for its leaves.
- Whether the Special Edition does the same.
