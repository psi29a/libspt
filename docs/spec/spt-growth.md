# Growing a tree

|  |  |
| -- | -- |
| Specification version | 9 (in progress) |
| Applies to | trees read from `__IdvSpt_02_` files ([spt-format.md](spt-format.md)) |
| Games | Oblivion, Shivering Isles, Fallout 3, Fallout: New Vegas |

How the games turn a tree's values into geometry. This version covers the
random numbers, the curves, the first steps of growth, and the order in which
a branch and its children are grown, down to each branch's cross-sections
and vertex positions. The other vertex arrays, leaf placement, fronds and LOD
follow in later versions.

## Versions

| Version | Change |
| -- | -- |
| 1 | Random numbers, curves, the order of growth, branch cross-sections, flares, branch vertex positions |
| 2 | Corrected: a child past its parent's last cross-section starts from section 0 in Fallout 3 too; only 8004 = 1 is static leaf lighting. New: the 7000 block, seed 1 without a seed, the self-shadow rectangle, LOD fades that divide by 0, values no shipped file has, *Inputs of the oracles*, the x87's precision for each task and thread, growth at 24 bits, *New Vegas* |
| 3 | Corrected: with fewer quads in 10002 than leaf maps, the maps that have one use it; a 7000 card whose group is too large keeps the texture coordinates of its own map, only its corners come from a later entry. New: more quads than leaf maps, the texture flip setting on leaves |
| 4 | Which thread chooses the LOD in Fallout 3 |
| 5 | Corrected: Oblivion's LOD distances in play are 512 and 8192 times the INI's value, not 2048 and 16384. `Oblivion.esm` overrides the executable |
| 6 | Oracles for the thread that chooses the LOD in Fallout 3 |
| 7 | The texture flip setting on branches: in play their *v* is negated |
| 8 | Both games' threads and grown trees watched in the running games: the precisions are as described, and every tree seen was grown at 53 bits |
| 9 | Oblivion's sine and cosine of angles of 2⁶³ radians and more, which only the draws of entry 128 give, and what else those draws do to a tree |

## Arithmetic

The games compute in double precision and round to single precision (IEEE
`float`, round to nearest even) whenever a result is stored. This document
says *rounded* where that happens; elsewhere a value stays in double. Getting
these points right is what makes results identical to the bit; every formula
below that says so is checked bit for bit against the game.
[oracle: spt-random] [oracle: spt-curves]

Converting a number to an integer truncates toward zero. [decompiled]

That is Oblivion's build, and the formulas here are Oblivion's. Fallout 3's
build of the same code uses SSE: every product, quotient, sum and difference
is rounded to single precision on its own, in the order the formula is
written, left to right. [decompiled] Grown that way, every shipped file comes
out as Fallout 3 grows it, bit for bit: every branch vertex array, the leaves
of every leaf LOD with all their arrays, the branch LOD strips, the bounds,
the wind arrays, the leaf wind on the CPU, static leaf lighting, the
self-shadow coordinates, the LOD choice, SetWindStrength, and the fronds of
the frond test files. [oracle: spt-fo3-growth] [oracle: spt-fo3-branch-lods]
[oracle: spt-fo3-leaf-lods] [oracle: spt-fo3-wind]
[oracle: spt-fo3-self-shadow] [oracle: spt-fo3-lod-choice]
[oracle: spt-fo3-wind-strength] [oracle: spt-fo3-leaf-cpu-wind]
[oracle: spt-fo3-leaf-lighting] [oracle: spt-fo3-fronds] Oblivion's results differ from Fallout 3's
in the last bits, at most about 10⁻⁵ of the tree's size, and where a
truncation or a comparison sits right at the edge the structure differs too:
fo3/euonymusbush01 grows one more trunk child (see *Children*).

### The x87's precision in the games

"Double" above is the x87 unit at 53-bit precision. The unit has a precision
setting for each thread. At 24 bits every x87 sum, product, quotient and
square root is rounded to single precision, so a grown tree depends on the
thread that grew it.

What sets it, in both games:

- A thread starts at 53 bits. Microsoft states the starting control word,
  0x027F, in its x64 calling convention page only. Wine's own test, written
  to hold on Windows, expects 0x027F in a new thread of a 32-bit program,
  also when the thread that made it had set 24 bits; and Wine gives new
  threads that word.
  \[docs: Microsoft, "x64 calling convention"; Wine,
  dlls/kernel32/tests/thread.c and dlls/ntdll/unix\]
- The C runtime sets 53 bits on the main thread at start-up. [decompiled]
- The main thread creates the Direct3D 9 device, right after the window, and
  doesn't ask it to keep the x87's precision. [decompiled] Direct3D then sets
  that thread to 24 bits. \[docs: Microsoft, "D3DCREATE",
  D3DCREATE_FPU_PRESERVE\] Wine's Direct3D and DXVK, which Proton uses, do
  the same. \[docs: Wine, dlls/d3d9/tests/device.c; DXVK,
  src/d3d9/d3d9_device.cpp\]
- Nothing else in either executable changes it for longer than one
  calculation: a few functions of the C runtime switch to 53 or 64 bits and
  put the caller's setting back. No thread sets its own. [decompiled]

So the main thread runs at 24 bits and every other thread at 53. No tree is
grown or moved at 64 bits. The start of a thread and the effect of Direct3D
are taken from this documentation. In both running games, under Proton with DXVK, the main
thread has the control word 0x007F, 24 bits, and the game's other threads have 0x027F,
53 bits. [observed]

**The trees in the running games.** Each of the 142 tree records of `Oblivion.esm` and the 9 of
`Fallout3.esm` was placed once in its running game, and its tree looked up in the game's
memory. Every one is the tree this document describes for its seed at 53 bits, with the same
bits in *x* and *y* of all its leaf centres and of every branch vertex that a strip uses. The two
records without a seed list got seeds of their own between 2 and 1000000, as *The tree's
seed* says. [observed]

| Task | Thread | Precision | What depends on it |
| -- | -- | -- | -- |
| Growing a tree for a queued reference | the game's file-loading threads | 53 | nothing to add: this is what the oracles use |
| Growing a tree for a reference loaded straight away | the thread that loads the reference; the main thread is one | 24 on the main thread | the last bits, and in Oblivion the number of branches and leaves of some trees (below) |
| Wind strength and wind matrices, each frame | main | 24 | Oblivion only: [oracle: spt-wind-driver] has both precisions |
| LOD and leaf cards, each frame | main in Oblivion; a helper thread in Fallout 3 (below) | 24 on the main thread | Oblivion only: [oracle: spt-lod-level] has both precisions |

The table's threads: [decompiled]. Fallout 3's own code for the last two
rows has no x87 arithmetic [decompiled], and every row of [oracle: spt-fo3-wind-driver] and
[oracle: spt-fo3-lod-level] came out the same when run at 24 bits, so its
thread doesn't matter for them. [observed]

Fallout 3 chooses the LOD while it updates the scene, not while it looks for what
is visible as Oblivion does. [decompiled] Each update of a tree chooses it when the tree is in the
main camera's view, and also out of view when the update's time is 0. [oracle: spt-fo3-tree-update]
A helper thread does the update in every frame, and the main thread never: with one processor the
game still counts two threads. [oracle: spt-fo3-scene-update-thread] Besides that, a change of cell or
worldspace updates the scene on the thread that makes the change. [decompiled]

A queued loading task is only ever run by the loading threads: the main
thread doesn't run one while it waits. [decompiled]

A tree grown at 24 bits instead of 53: [oracle: spt-main-thread-growth]
[oracle: spt-fo3-main-thread-growth]

| Shipped files | Oblivion's code | Fallout 3's code |
| -- | -- | -- |
| Another number of vertices or leaves | 28 of 149, 27 of them Oblivion's own 139 | si/maniatree09 only |
| Farthest a point moves in the others, median | 1.3 · 10⁻⁴ | 3.2 · 10⁻⁵ |
| Farthest a point moves in any of them | 0.025, in obl/treeweepingwillowsu, 115 across | 0.0033, in si/maniatree02, 148 across |

So in Oblivion the difference can be seen: the main thread's si/dbush04 has
251 leaves where a loading thread's has 155. For
fo3/euonymusbush01 the cause is known: its trunk's number of children sits
right at the edge of a truncation (see *Children*). The others weren't traced. At 24 bits Oblivion's vertex and leaf counts are Fallout 3's
for every file but si/maniatree09. [oracle: spt-main-thread-growth]
[oracle: spt-fo3-growth]

The formulas in this document give the 53-bit result. With every step rounded,
as for Fallout 3, they give the 24-bit counts for every file but
si/maniatree09, in both games, but not the exact positions. [observed] The two
tables hold the results; no exact formula for 24 bits is known. A library
should grow at 53 bits, as the trees streamed in with the world are.

A record keeps one grown tree (spt-in-play.md), so whichever thread comes
first decides for every reference of it. [decompiled]

### Fallout 3's arithmetic

Rounding every step is the rule. These are the places where it needs more
than that. [decompiled] [oracle: spt-fo3-growth] [oracle: spt-fo3-fronds]

- Uniform draws (*low* + *r*·(*high* − *low*)) are still computed in double
  and rounded once, as in Oblivion. A curve reading adds its variance draw
  to the rounded value in double, without rounding the draw first.
- Curve readings: the table index is trunc(rounded(*x*·499)); the spread's is
  trunc(rounded(rounded(*x*·499) + 0.5)).
- The curve table and the Bézier evaluation round every step. The
  difference of two table values is rounded before it is multiplied by the
  fraction.
- In the cross-section loop the turn's first angle (the second spread) is
  divided by 57.29578 in double and kept in double for cos and sin. Every
  other angle, section 0's turn included, is divided in single precision.
- The gravity bend computes its angle in this order:
  rounded(upright · (((2·(*profile* − 0.5))·(−1)·*gravity*)·*degrees*)),
  then divides by 57.29578. Its axis is normalised with the squares summed in
  the order *y*², *x*², *z*².
- A child's *x* is rounded(*position* − *first*) / rounded(*last* − *first*),
  rounded.
- Flares: the random *between* draw is rounded(rounded(*r*·rounded(*high* −
  *low*)) + *low*), and a flare's angle is rounded(rounded(*between*·*i*) +
  phase).
- A frond profile's height is computed on the x87 as in Oblivion:
  rounded(reading · size − base), the product not rounded on its own.
  [oracle: spt-fo3-fronds]
- A guide's length, the arc lengths along extruded and bladed fronds, the
  self-shadow distance along an axis and a positional light's distance sum
  the squares in the order *x*², *y*², *z*², whatever order Oblivion uses
  there. [oracle: spt-fo3-fronds] [oracle: spt-fo3-self-shadow]
  [oracle: spt-fo3-leaf-lighting]
- Fallout 3's pow, cos, sin and arccos are its C library's SSE2 routines.
  Their double results differ from correctly rounded ones in the last bit
  (pow: 40 of 146 calls in fo3/sugarmaple01). Every result is rounded to
  float at once, and on the shipped files that never changes the float.
  [observed]

## Random numbers

All randomness in growth comes from one generator. [decompiled]

### State

- *x*, a whole number from 1 to 2³¹ − 1, kept as a double.
- A table of 128 floats.

### Step

Each **step** truncates *x* to an integer, replaces *x* with
(16807 · *x*) mod (2³¹ − 1), and returns *r* = rounded(rounded(*x*) · 2⁻³¹).
The first rounding turns *x* into a float; the second rounds the product.
[decompiled] [oracle: spt-random]

The games compute the product in 32-bit integers: with *q* = *x* / 127773
truncated, *x* becomes 16807 · *x* − *q* · (2³¹ − 1), wrapped to a signed
32-bit integer, plus 2³¹ − 1 when that isn't positive. For *x* from 1 to
2³¹ − 2 that is the product mod 2³¹ − 1. For *x* = 2³¹ − 1, which only
seeding with 2³¹ − 1 gives, *x* stays 2³¹ − 1 and every *r* is 1.
[decompiled] [oracle: spt-seeds] [oracle: spt-fo3-seeds]

*r* is in (0, 1\], not (0, 1): when *x* is above 2147483584, rounding it to a
float gives 2³¹, and *r* is exactly 1. [oracle: spt-random]

### Seeding

Seeding with an integer *s*:

1. *x* = *s*, but at least 1; *s* is a signed 32-bit integer.
2. Fill the table: 128 steps, in order, the *k*-th result into entry *k*.

[decompiled] [oracle: spt-random]

Seeding with the special value −1 seeds from the clock instead; only the
"random seed" rule of the file's seed uses it (below). [decompiled]

### Drawing a number

A **draw** takes one step, multiplies its result by 128 and truncates that to
an index *i*. The result is table entry *i*; then one more step refills entry
*i*. So each draw takes two steps. [decompiled] [oracle: spt-random]

When the first step's *r* is 1, *i* is 128, one past the table. The games
then use the state itself as entry 128: [oracle: spt-random]

- the result is the low four bytes of *x*'s double, read as a float (for
  most *x* a huge or infinite value; −∞ for *x* = 2147483646);
- the refill step sets *x* as usual, and its float result is then written
  over the low four bytes of *x*'s double, so *x* becomes a slightly different
  number. The next step truncates it as usual.

An implementation that wants identical trees keeps the state as a double and
does the same; it happens for 62 of the 2³¹ − 2 states, about once in 35 million draws.

What such a number does to an Oblivion tree depends on what it was drawn for.
For 18 of the 62 states it is −∞ once it's an angle, for the others it is
finite: [oracle: spt-rare-draws]

- **A finite angle** turns by what *Vectors, matrices and rotations* says about
  large angles. The tree looks like any other, and a library can have all its
  bits.
- **An infinite angle** has a sine and cosine that aren't numbers, and neither
  are the positions that follow from them. The games' LODs of such a tree
  depend on the sign of those NaNs. A library needn't copy them. Vertex count,
  colours, texture coordinates and branch wind weights stay as they are.
- **The position of a child** puts *x* outside 0 to 1, where no curve has a
  value, and Oblivion stops. A library reports an error.
- **The leaf map** is picked with a number of 2⁶³ or more, which gives the
  first entry of the list, see *Leaf placement*.
- **The leaf group** is −2³¹ modulo the number of groups, with the sign of
  the first. With the one or two groups of the games that is group 0. With
  three it is −2, and the leaf's corners come from unrelated memory.

Fallout 3 keeps *x* before the table, not after it, so its entry 128 is the
float that follows the table: a value of another object, 106 from the game's
start. The draw returns that float and the refill step's result is written
over it; *x* isn't changed. Seeding fills entries 0 to 127 only, so the float
carries over from one seeding, and one tree, to the next: once an entry-128
draw has happened in the process, the next tree's result depends on it. A
library takes 106 at the start of every growth. [decompiled]
[oracle: spt-fo3-random]

A **uniform draw** between *a* and *b* is rounded(draw · (*b* − *a*) + *a*).
[decompiled] [oracle: spt-curves]

This is the "minimal standard" generator of Park and Miller with the shuffle
table of Bays and Durham, as in the Newran library, whose error messages the
games contain. [decompiled]

### The tree's seed

Field 2005 of the tree properties ([spt-format.md](spt-format.md)) and the
seed given to growth follow the same rule: 0 picks a seed, 1 keeps the seed
there is, anything else is the seed. [decompiled]

Picking a seed: seed the generator from the clock, take a uniform draw between
2 and 1000000, and truncate it. [decompiled] Growth with a picked seed can't
be reproduced. [oracle: spt-kept-seeds]

A tree starts with seed 1200. So a seed of 1 in the file and 1 given to
growth, or a file without 2005, grows the tree of seed 1200, whatever tree
was grown before it. A seed given to growth other than 1 wins over the
file's, and 0 given to growth picks a seed whatever the file says.
[oracle: spt-kept-seeds] [oracle: spt-fo3-kept-seeds]

A file with seed −1: Oblivion gives an error when it grows the tree, Fallout
3 takes a seed from the clock. [oracle: spt-malformed]
[oracle: spt-fo3-malformed]

Oblivion chooses the seed it gives to growth from its own data:
[decompiled] [oracle: spt-seed-choice]

- A tree grown without a placed reference: 1, so the file's seed.
- A placed tree: the tree record has a list of seeds, and the reference may
  carry one byte, *b*.
  - If the reference has *b* and the list isn't empty: the list's entry
    number *b* mod (length of the list).
  - If the reference has no *b*: a random entry of the list, from the game's
    own random numbers (not the tree generator's).
  - If the list is empty: 0, so a seed is picked (above).

Fallout 3 chooses the same way, from its own record and reference data.
[oracle: spt-fo3-seed-choice] Both keep a reference's missing byte as 255, so
a reference whose byte is 255 gets a random entry too, and a random entry is
the game's random number modulo the length of the list.
[oracle: spt-seed-choice] [oracle: spt-fo3-seed-choice] For New Vegas see *New Vegas*.

In the plugin files the list is the tree record's SNAM, 32-bit seeds, and the
byte the reference's XSED. [file] [decompiled] An XSED may also be 4 bytes
long; both games then use its first byte. [decompiled] What the main plugins
hold: [file]

| Plugin | Tree records, seeds in each | Placed trees with a byte |
| -- | -- | -- |
| `Oblivion.esm` | 142: 1 to 7 seeds, two test trees none | 128,407 inside the list, 855 past its end; 8,158 have no byte, so a random seed |
| `Fallout3.esm` | 9: 1 or 5 | all 39,811, every byte 0 |
| `FalloutNV.esm` | 3: 1 or 5 | 18,415 of 18,418, all inside the list and 0 but one |

The 573 references with 4 bytes are all in `Oblivion.esm`. [file]

One grown tree is kept per record, whatever its file and seed
(spt-in-play.md, *One grown tree per tree record*).

## New Vegas

New Vegas's executable is encrypted by its copy protection and was not read.
Its data files say this: [file]

| Data | Compared with Fallout 3 |
| -- | -- |
| `.spt` files | the same ten, identical byte for byte, so no tag or value Fallout 3 lacks |
| Shader packages | all 16 identical byte for byte |
| Tree, leaf, wind and distant tree settings in the default and quality INI files | identical |
| Tree records | three of Fallout 3's nine (EuonymusBush01, WhiteOak01, WastelandShrub01), identical byte for byte, form IDs included |
| Placed trees | 18,418. The byte that chooses the seed is 0 on 18,414 and 3 on one WhiteOak01, so its fourth seed, 603335; three WastelandShrub01 have none |
| Distant tree files | none |
| Tree textures | 55 names in common, 8 of them identical |

Since the `.spt` files are the same, every `spt-fo3-` oracle over the shipped
files is also New Vegas's file grown by **Fallout 3's** code; all ten grow
without an error. [oracle: spt-fo3-growth] That New Vegas's code does the
same is an assumption that stays one, as its executable isn't studied. [hypothesis] It fits the identical
data. Its lead
designer speaks of building it on Bethesda's engine \[docs: PCGamesN, "Making
Fallout New Vegas was a battle against time and impolite NPCs"\], but no
source found says anything about its tree code.

## Curves

Many tree values are curves: they vary along a branch or along the tree. A
curve has a minimum, a maximum, a variance and a list of points, read from
its text ([spt-format.md](spt-format.md), *Curves*). The minimum, maximum,
variance and every number of a point are rounded when read. [decompiled]

### Points and control points

Each point has a position (*x*, *y*), a direction (*dx*, *dy*) and a length
*l*. The direction is divided by its length, each component rounded; a
direction of length 0 is left as it is. Its length is
rounded(√*q*) with *q* = rounded(rounded(*dx*²) + *dy*²): the sum of squares
is kept as a float after each term. [decompiled] [oracle: spt-file-curves]

The curve through *n* points is made of *n* − 1 cubic Bézier segments. Segment
*k* runs from point *k* to point *k* + 1 with control points:

- point *k*'s position, plus its direction times its length, and
- point *k* + 1's position, minus its direction times its length.

Each product and each sum is rounded. A point uses the same length on both
sides. [decompiled] [oracle: spt-curves]

### Evaluating the Bézier curve at *t*

1. Clamp *t* to [0, 1].
2. *s* = rounded((*n* − 1) · *t*). Let *k* be *s* truncated.
3. If *k* is *n* − 1 or more, the result is the last point's position.
4. Otherwise *u* = rounded(*s* − *k*), and the result is de Casteljau's
   construction on segment *k* with parameter *u*: three steps of linear
   interpolation, *p* + *u* · (*q* − *p*), each result rounded, for *x* and *y*
   separately.

[decompiled] [oracle: spt-curves]

### The curve table

Before use, a curve becomes a table of 500 entries, each an *x* and a *y*.
[decompiled] [oracle: spt-curves]

1. Sample the Bézier curve at *t* = rounded(*j* / 500) for *j* = 0 … 499.
2. Entry 0 is the first point's position.
3. Entries *j* = 1 … 498: *x* = rounded(*j* / 500). Find the sample *m* with
   sample *m*'s *x* ≤ *x* < sample *m* + 1's *x*. The search starts at the
   sample found for the previous entry (0 for entry 1) and goes up to sample
   498; if no sample fits, the previous one is used again. Then
   *f* = rounded((*x* − *x*ₘ) / (*x*ₘ₊₁ − *x*ₘ)), and
   *y* = rounded(*y*ₘ + *f* · (*y*ₘ₊₁ − *y*ₘ)).
4. Entry 499 is the last point's position.

The table's *x* values are spaced 1/500 apart, but reading it (next section)
spaces them 1/499 apart. That is what the games do: keep it.
[decompiled] [oracle: spt-curves]

Equal curve texts give equal tables; the games keep one table per text.
[decompiled]

### Reading a curve at *x*

1. *i* = *x* · 499, truncated.
2. If *i* is 499, *y* is entry 499's *y*. Otherwise
   *f* = rounded((*x* − *i* · *h*) / *h*) with *h* = rounded(1/499), the float
   nearest 1/499 (0.0020040080416947603), used in double precision,
   and *y* = rounded(*yᵢ* + *f* · (*yᵢ₊₁* − *yᵢ*)).
3. *v* = rounded((maximum − minimum) · *y* + minimum).
4. The result is rounded(*v* + a uniform draw between −variance and
   +variance).

Step 4 draws a number even when the variance is 0. A curve without a table
(see *Test cases*) returns 0 and draws nothing. [decompiled]
[oracle: spt-curves] So does a level's curve that the file doesn't have
(spt-format.md, *Values a file doesn't give*). [oracle: spt-malformed]

A curve with a single point has a table of values that aren't numbers, and
so has everything computed from it. The number of children and cross-sections
stays as the rest of the file gives it. When the curve is the leaf level's
6004, the leaves' distance *r* (*Leaf placement*) isn't a number either:
Oblivion takes 0.01 for it, Fallout 3 keeps it. [oracle: spt-malformed]
[oracle: spt-fo3-malformed]

### The spread of a curve at *x*

Some values use only a curve's variance, shaped by the curve:

1. *i* = *x* · 499 + 0.5, truncated: the nearest entry.
2. *y* = entry *i*'s *y*, as stored in the table (not scaled to minimum and
   maximum).
3. The result is a uniform draw between rounded(−variance · *y*) and
   rounded(*y* · variance).

[decompiled] [oracle: spt-curves]

## What the games set before growth

A placed tree isn't grown from the file alone. Both games' tree setup
changes a few of the loaded tree's values first, the same way in each:
[decompiled]

- **Size.** 2006 and 2007 become rounded(*c* · 2006) and rounded(*c* ·
  2007), *c* the game setting `fTreeSizeConversion`, 10 in both games. So
  the trees in play are about ten times the size the file gives, and
  everything that reads 2006 (the size draw, the leaf sizes) reads the new
  value. [decompiled] [oracle: spt-in-play]
- **LOD distances.** 2003 (near) becomes rounded(*m* · *N*) and 2001 (far)
  rounded(*m* · *F*), *m* the INI setting `fLODMultTrees` (`[LOD]`), *N* and *F* the
  game settings `fTreeNearDistanceBase` and `fTreeFarDistanceBase`. The file's 2001 and 2003
  aren't used in play, and the reference's scale changes neither. [decompiled] [observed]
  - **Oblivion: *N* = 512 and *F* = 8192**, from `Oblivion.esm`, which overrides the
    executable's 2048 and 16384. [game] *m* is 1.2 in the executable and in the INI it ships, so
    614.4 and 9830.4 by default.
  - **Fallout 3: *N* = 2048 and *F* = 16384.** Its data changes neither. [game] *m* is 0.5 in the
    INI it ships, over the executable's 1.2, so 1024 and 8192.
- **Leaf groups.** 2 when the tree has three leaf maps or fewer, else 1
  (*Leaf placement*). [decompiled]
- **Lighting.** Branch, leaf and frond lighting all dynamic: 8004 becomes 0
  whatever the file says, so leaves hand out normals and their colours
  aren't statically lit. [decompiled]
- **Wind.** Branch, leaf and frond wind all computed by the engine on the
  GPU (wind data handed out; *Branch wind data*, *Leaf placement*); the wind
  strength set to 0 with the previous strength and phase left as they are
  (*Wind settings*). [decompiled]
- **The tree record's values.** Leaf dimming replaces 3010, and branch
  dimming shades the branch colours (spt-in-play.md, *The tree record's
  values*). [decompiled] [oracle: spt-record-dimming]

Then they grow it with the seed of *The tree's seed*. What the games do
with the grown tree, and the global settings they make at start, are in
[spt-in-play.md](spt-in-play.md). [decompiled]

## Growth: the first steps

In order: [decompiled]

1. Apply the seed rule to the seed given to growth.
2. Seed the generator with the tree's seed.
3. The tree's size: a uniform draw between size − size variance and size +
   size variance (fields 2006 and 2007).
4. Seed the generator with the tree's seed again. Separately, seed the flare
   source (*Flares*) with field 16013.
5. Grow the trunk: the branch of level 0, at *x* = 0, with the tree's seed
   (see *Growth: a branch*).

Results of the whole growth, for every shipped file grown with its own seed:
[oracle: spt-branches] [oracle: spt-leaves]; and with three other seeds:
[oracle: spt-seeds] [oracle: spt-fo3-seeds].

## Growth: a branch

A branch is grown from its level, its seed, its position *x* along its parent
(0 for the trunk) and the tree's size from step 3. Its curves (fields 6000 to
6007 and 6017) are read with *Reading a curve at x* and *The spread of a curve
at x*, so every reading and every spread takes one draw.
[decompiled] [oracle: spt-growth-trace]

In order:

1. The length: rounded(reading of 6004 at *x* · size).
2. A uniform draw between −180 and 180: *r*, the branch's turn about its
   parent, which with 15002 on also shifts its texture (*Vertices*).
3. Readings of 6007, 6001, 6005 and 6002 at *x*.
4. A reading of 6006 at 0, then two spreads of 6000 at 0.
5. The cross-sections: *n* = field 6009 + 1 of them, *k* = 0 to *n* − 1, at
   *x₀* = 0 and, from *k* = 1, *xₖ* = rounded(rounded(*k* / (*n* − 1)) ^ *e*),
   where *e* is the level's field 16002 (with *e* = 0 every section from
   *k* = 1 is at 1, but section 0 stays at 0). At each: readings of 6006, 6003 and 6017 at *xₖ*; then, except
   at *k* = 0, two spreads of 6000 at *xₖ*.
6. The children (below).

[decompiled] [oracle: spt-growth-trace]

With 6009 = 0 or less, a branch takes the draws of steps 1 to 4 and then
ends: it has no cross-sections, no vertices and no children. A ring has 6008

- 1 vertices, also when 6008 is 1 or 0; with fewer than 2 segments the branch
  has no strips. [oracle: spt-malformed] [oracle: spt-fo3-malformed]

### Vectors, matrices and rotations

Vectors have three floats and matrices nine, stored by rows. Products of two
floats are exact in double, so the rounding points below are all there is:
[decompiled] [oracle: spt-cross-sections]

- *A* · *B* (matrix product): entry (*i*, *j*) is
  rounded((*Aᵢ₀B₀ⱼ* + *Aᵢ₁B₁ⱼ*) + *Aᵢ₂B₂ⱼ*).
- *M* applied to *v*: component *i* is rounded((*Mᵢ₀v₀* + *Mᵢ₁v₁*) + *Mᵢ₂v₂*).
- The direction of *M*: the up axis *u* = (1, 0, 0) as a row vector times *M*,
  component *j* = rounded((*M₀ⱼu₀* + *M₁ⱼu₁*) + *M₂ⱼu₂*); that is, row 0.
- Dot product: rounded((*v₀w₀* + *v₁w₁*) + *v₂w₂*). Cross product *v* × *w*:
  each component rounded once, (*v₁w₂* − *v₂w₁*, *v₂w₀* − *v₀w₂*,
  *v₀w₁* − *v₁w₀*).
- Normalising *v*: *l* = rounded(√rounded((*v₀²* + *v₁²*) + *v₂²*)),
  *i* = rounded(1 / *l*), then each component rounded(*vₖ* · *i*).

Angles are in degrees. An angle *a* becomes radians as rounded(*a* / *D*),
where *D* = 57.295780181884766 is the float nearest 180/π, used in double;
then *c* = rounded(cos) and *s* = rounded(sin) of that. [decompiled]

**Rotation about an axis** (*x*, *y*, *z*) by *a*: with *t* = rounded(1 − *c*),
and every entry rounded once:

|  |  |  |
| -- | -- | -- |
| *tx*·*x* + *c* | *zs* + *tx*·*y* | *tx*·*z* − *ys* |
| *tx*·*y* − *zs* | *ty*·*y* + *c* | *ty*·*z* + *xs* |
| *tx*·*z* + *ys* | *ty*·*z* − *xs* | *tz*·*z* + *c* |

where *tx* = *t* · *x* and so on, each an exact product, multiplied again in
double. [decompiled] [oracle: spt-cross-sections]

**Turn** by two angles *a₁*, *a₂* (*c₁*, *s₁* from *a₁*; *c₂*, *s₂* from *a₂*):

|  |  |  |
| -- | -- | -- |
| rounded(*c₁c₂*) | rounded(*c₁s₂*) | −*s₁* |
| −*s₂* | *c₂* | 0 |
| rounded(*s₁c₂*) | rounded(*s₁s₂*) | *c₁* |

[decompiled] [oracle: spt-cross-sections]

**Bending toward gravity** with gravity value *g* and profile value *q*, for
a frame *M* with direction *d* and the gravity axis *G* = (0, 0, −1):
[decompiled] [oracle: spt-cross-sections]

1. *δ* = rounded(rounded(arccos(*d* · *G*, clamped to −1…1)) · *D*): the angle
   to straight down, in degrees.
2. *h* = rounded(1 − rounded(|rounded(90 − *δ*)|) · *k*), *k* the float
   nearest 1/90 (0.011111111380159855): 1 when the branch is horizontal,
   0 when it points straight up or down.
3. *θ* = rounded(((rounded(−2 · (*q* − 0.5)) · *g*) · *δ*) · *h*).
4. *M* becomes *M* · (rotation about normalised(*d* × *G*) by *θ*).

The games take cos, sin and arccos from the C library through the x87 unit;
results are rounded to float right away, so a correctly rounded double
function gives the same floats except in the rarest ties. [decompiled]
Oblivion's C library has two versions of cos, sin, arccos and pow: x87 code,
which the oracles ran, and SSE2 code, which it takes on any processor with
SSE2. Grown with the SSE2 versions, every shipped file gives the same branch
arrays and leaves, bit for bit. [decompiled] [observed]

**Large angles.** Both versions give up on an angle of 2⁶³ radians or more, in
either direction, and reduce it in two steps. Only a draw of entry 128 gives
such an angle (see *Drawing a number*). In the order given:
[decompiled] [oracle: spt-rare-draws]

1. *r* = the angle less the nearest multiple of *P* = 14488038916154245685,
   which is π · 2⁶² rounded to 64 bits. This is exact.
2. *s* = *r* less the nearest multiple of 2*p*, where *p* is the processor's own
   π: 57952155664616982739 / 2⁶⁴. This is exact too. [observed]
3. The result is the cosine or sine of *s*, rounded to float.

Both are approximations of π, so the result has little to do with the sine of
the true angle: of the 44 finite angles that −180 to 180 gives with the 62
states, every one comes out different. A small tree can show it in one leaf
that points another way. An infinite angle gives a NaN (bits ffc00000).
The running game and an AMD processor give the same numbers.
[game] [observed]

### Branch geometry

A branch's start comes from its parent: a position *P*, a frame *F*, an axis
*A* (a vector in *F*'s terms), a wind weight *w* and the parent's radius *ρ*
there. The trunk starts at (0, 0, 0) with *F* the identity, *A* = (0, 0, 1),
*w* = 1 and *ρ* = −1. [decompiled] [oracle: spt-cross-sections]

With the values from the steps above (length *L*, rotation *r*, start angle
*α* = 6007(*x*), gravity *g* = 6001(*x*), flexibility *φ* = 6002(*x*)):

1. The radius: *R* = rounded(6005(*x*) · size). The base check: if *ρ* > 0
   and rounded(6006(0) · *R*) > *ρ* · *m* (in double), *R* becomes
   rounded(*ρ* · *m*), *m* = 0.8500000238418579, the float nearest 0.85: a
   child's base is never thicker than 0.85 of its parent there.
2. The two spreads of 6000 at 0 are *s₁*, *s₂*. The frame:
   *M* = (rotation about *F* applied to *A* by *r*) · *F*, then
   *M* = (turn by rounded(*s₂* + *α*), *s₁*) · *M*.
3. Each cross-section *k* in turn, at *xₖ* as in step 5 above:
   - its step along the branch: *σ* = rounded(*xₖ* · *L* − distance so far);
   - radius: rounded(6006(*xₖ*) · *R*);
   - *f* = rounded(6003(*xₖ*) · *φ*);
   - *M* is bent toward gravity with *g* and *q* = 6017(*xₖ*);
   - from *k* = 1: two spreads of 6000 at *xₖ*, *s₁* then *s₂*, and
     *M* = (turn by *s₂*, *s₁*) · *M*; the position is the previous
     section's position plus rounded(previous direction · *σ*), component by
     component, rounded; the distance grows by *σ*, rounded;
   - section 0 is at *P*, distance 0;
   - the wind weight, with *W* the wind level 11002 (1 when the file has
     no 11000 block [oracle: spt-missing-blocks]): 1 on levels below *W*;
     on level *W* rounded(1 − *f* · *xₖ*); on levels above, when the
     tree's flag 22000 is set, rounded(*w* + (0 − *w*) · *f*), and 0 when
     it isn't. The trunk's *w* is 1.

A cross-section holds its direction (row 0 of *M*), position, radius, the
frame *M*, the distance along the branch and the wind weight. Matches the
game bit for bit for every branch of both traced trees.
[decompiled] [oracle: spt-cross-sections]

### Flares

Flares widen a branch along a few directions around it, toward its base.
Their random numbers don't come from the tree's generator but from a second
source: the C library's `rand` of the games' compiler, seeded with the tree's
field 16013 when growth starts. [decompiled] [oracle: spt-branches]

- Step: *state* = (*state* · 214013 + 2531011) mod 2³²; the number is bits
  16 to 30 of *state*, 0 to 32767.
- A fraction: rounded(number / 32767).
- A value between *lo* and *hi*: rounded(*lo* + fraction · rounded(*hi* − *lo*)).

When a branch starts (before its first reading), with *c* = field 16003 of
its level and nothing done when *c* = 0: [decompiled] [oracle: spt-branches]

1. Phase: rounded(0 + fraction · 2π), with 2π as the float
   6.2831854820251465; step *t* = rounded(2π / *c*).
2. For each flare *i* = 0 to *c* − 1, in this order:
   - angle: rounded(a value between rounded(*t* · 16004) and *t*, times *i*,
     plus the phase); if above 2π, rounded(angle − 2π);
   - width: rounded(a value between rounded(16005 − 16006) and
     rounded(16006 + 16005), divided by *D*): degrees to radians;
   - length: a value between rounded(16010 − 16011) and rounded(16011 + 16010);
   - amplitude: a value between rounded(16008 − 16009) and
     rounded(16009 + 16008).

16007 and 16012 are kept as the flare's exponents across and along.

A flare's effect at angle *θ* and position *x* along the branch: [decompiled]
[oracle: spt-branches]

1. If |rounded(*θ* − angle)| > π (the float nearest, in double): add 2π
   (rounded) to the angle when angle ≤ *θ*, otherwise to *θ*.
2. *δ* = |rounded(*θ* − angle)|; *h* = rounded(length − *x*).
3. If not *δ* < width, or not *h* > 0: 0. Otherwise
   rounded(rounded(rounded(*h* / length) ^ 16012) ·
   (rounded(rounded(1 − *δ* / width) ^ 16007) · amplitude)).

### Vertices

Each cross-section, as it is made, gives a ring of *N* + 1 vertices, *N* the
level's field 6008; the last repeats the first's angle. With *u* starting at 0
and growing by rounded(1 / *N*) (rounded each time), for each vertex:
[decompiled] [oracle: spt-branches]

1. *θ* = rounded(*u* · 2π); *c* = rounded(cos *θ*), *s* = rounded(sin *θ*).
2. Normal *n*: component *i* rounded(*s* · *M₂ᵢ* + *c* · *M₁ᵢ*), rows 1 and 2
   of the section's frame.
3. Scale: the effects of the branch's flares at *θ* and the section's *xₖ*,
   summed in flare order as *S* = rounded(effect + *S*) from 0; then
   rounded(*S* + 1).
4. Position: when the scale is 1, rounded(*r* · *nᵢ* + *Pᵢ*); otherwise
   rounded((*nᵢ* · *r*) · scale + *Pᵢ*), with *r* the section's radius and
   *P* its position.
5. Tangent: as the normal, at rounded(*θ* + *h*), *h* = 1.5707963705062866
   (the float nearest π/2).
6. Binormal: tangent × normal, each component rounded once:
   (*t₁n₂* − *t₂n₁*, *t₂n₀* − *t₀n₂*, *t₀n₁* − *t₁n₀*).
7. Texture coordinates: (rounded(*xₖ* · *τ* + rounded(*u* · *a*)),
   rounded(*b* · (*xₖ* + *o*))), with *xₖ* + *o* in double. **With the games'
   texture flip setting on, as both have it in play** (spt-in-play.md), the
   *v* of every branch vertex is negated, a 0 to −0. Nothing else of the
   vertex changes. [decompiled] [oracle: spt-branch-texture-flip]
   [oracle: spt-fo3-branch-texture-flip]

The engines draw that *v* as it is. [oracle: spt-branch-texture-flip]
[oracle: spt-fo3-branch-texture-flip] So without the negation the bark's picture is
upside down. Its normal map is wrong as well: the binormal points the way the
negated *v* grows, in all triangles of the 13 trees looked at. [observed]

[oracle: spt-branches] and [oracle: spt-fo3-growth] ran with the setting off, so their
texture coordinates are the ones before the negation.

The branch's texture values, fixed when it starts: [decompiled]
[oracle: spt-branches]

- *a* (around): field 6013 when flag 6015 is set; otherwise
  rounded(6013 · *R* · 2π), *R* the radius before the base check.
- *b* (along): field 6014 when flag 6016 is set; otherwise
  rounded(*L* / size · 6014), the division in double.
- *τ* (twist): field 15003, negated when the branch's seed is odd.
- *o* (offset): when flag 15002 is set, rounded(*r* + 0.5 + *x*), with *r*
  the branch's rotation draw and *x* its position on the parent; otherwise 0.

Vertices are stored branch by branch in the order branches are grown, and
section by section within a branch. Positions, tangents, binormals and
texture coordinates match the games' final branch geometry bit for bit for
all 149 shipped trees.

**Normals.** Once all of a branch's rings exist, each vertex *j* of ring *k*
gets its normal from its neighbours, using the final positions *P*:
[decompiled] [oracle: spt-branches]

1. Around: normalised(*P*\[*k*\]\[*j*′\] − *P*\[*k*\]\[*j*″\]), each difference
   component rounded, where *j*′ = *j* + 1 (1 for the last vertex) and
   *j*″ = *j* − 1 (*N* − 1 for the first): the last vertex repeats the first.
2. Along: normalised(*P*\[*k*′\]\[*j*\] − *P*\[*k*″\]\[*j*\]), *k*′ = *k* + 1 and
   *k*″ = *k* − 1, each clamped to the branch's sections.
3. Normal: around × along, each component rounded once; not normalised again.

A difference of length 0 (a ring of radius 0, or a branch of length 0)
divides by 0 as IEEE does: the inverse length is infinite, 0 · ∞ gives NaN,
and the games store NaN normals for those vertices. The x87's NaN is the
negative quiet NaN (bits ffc00000). [decompiled] [oracle: spt-branches]

Normals are stored in the same order as the vertices. Matches the games bit
for bit for all 149 shipped trees, NaNs included. [oracle: spt-branches]
[oracle: spt-branches]

### Branch wind data

When the engine asks for wind data, each branch vertex also gets a wind
weight and a wind matrix, a whole ring at a time from its cross-section:
[decompiled] [oracle: spt-branch-wind]

- weight: rounded(1 − *w*), with *w* the section's wind weight, or the
  branch's incoming *w* on levels above the wind level 11002 when 22000 is
  off (the section's own is 0 there);
- matrix: (low byte of the branch's wind matrix input modulo the engine's
  matrix count) plus its first matrix, a byte (inputs as for leaves).

### Branch strips and branch LOD

**A branch's strip.** With *b* the index of the branch's first vertex, *N*
its level's field 6008 and *n* its number of sections: for each row
*q* = 0 to *n* − 2, with *v* = *b* + *q*(*N* + 1), the pairs
(*v* + *j* + *N* + 1, *v* + *j*) for *j* = 0 to *N*, then *v* + *N* + 1 twice.
[decompiled] [oracle: spt-branch-lods]

**Weight.** Each branch's weight is a sum over its segments, from 0, in
section order: *W* = rounded((*rₖ* + *rₖ₊₁*) · √̃*s* + *W*), where *s* is
rounded((*dy²* + *dx²*) + *dz²*) for the difference *d* between the two
sections' positions (in double), and √̃ is the games' approximate square
root: the float's 32 bits as a signed integer, shifted right by one, plus
532676608 (127 · 2²²), read back as a float. [decompiled] [oracle: spt-branch-lods]

**Which branches each LOD keeps.** After the whole tree is grown, with the
branches in the order they were grown (each followed by its children) and
the 9000 block's 9005 values: [decompiled] [oracle: spt-branch-lods]

1. Total: the weights summed in that order, each sum rounded; the largest
   weight *w*max.
2. Branches with *w* > rounded(1 − 9014) · *w*max (in double) are *big*. Each
   other branch, in order, gets a key: *u* a uniform draw between 0 and 9013
   from the tree's generator, key rounded((1 − *u*) · *w* + *u* · *w*max),
   in double, 0 if not above 0. Big branches take no draw. With 9013 = 0 the
   key is the weight, but the draws are still taken.
3. The order: the big branches, last first, then the others by key, highest
   first.
4. For each LOD *i* of the 9007: with fewer than two LODs the share is 1;
   otherwise rounded((9008 − 9012) · rounded(*i* / (9007 − 1)) + 9012). The
   target is rounded(share · total). Branches are taken in order while the
   target is greater than the sum of the weights taken so far (each sum
   rounded).
5. The LOD's strip joins the taken branches' strips in that order; between
   two strips go the last index of the first and the first index of the
   second.

The geometry the games hand out for a branch LOD is that joined strip, with
all the tree's vertices. [oracle: spt-branch-lods] Oblivion counts both in 16 bits, and a tree that's too large for that
breaks the game ([tree-bridge.md](tree-bridge.md), *Trees that are too large*). A library has no reason to do the same. [oracle: spt-too-large]

The draws continue the generator where growth left it. Before them the games
seed the generator from the clock, but only the first time in the process:
a flag of theirs remembers it. Every tree after the first therefore gets
reproducible keys, and the oracles run in that state. A library should
continue from growth. [decompiled] [oracle: spt-branch-lods]

**The sort.** The games sort the keys with their C++ library's sort, which
is not stable; matching it matters when keys tie. With *a* before *b* when
*a*'s key is greater: [decompiled] [oracle: spt-branch-lods]

1. With *n* items and a budget *β* = *n*: while more than 32 items remain
   and *β* > 0, partition the range, set *β* to ⌊*β*/2⌋ + ⌊⌊*β*/2⌋/2⌋, sort
   the smaller side by these rules and go on with the larger one. A range of
   more than 32 with no budget left is heap-sorted (no shipped tree gets
   there); 2 to 32 items are insertion-sorted.
2. Partition of \[*f*, *l*): *m* = *f* + ⌊(*l* − *f*)/2⌋. The median of
   three orders the items at positions *x*, *y*, *z* by swapping: *x* and
   *y* when *y* goes before *x*; then *y* and *z* when *z* goes before *y*,
   and after that *x* and *y* again when needed. With more than 40 items
   (*l* − 1 − *f* > 40) and *s* = ⌊(*l* − *f*)/8⌋, it is done on (*f*, *f* +
   *s*, *f* + 2*s*), (*m* − *s*, *m*, *m* + *s*), (*l* − 1 − 2*s*, *l* − 1 −
   *s*, *l* − 1), then (*f* + *s*, *m*, *l* − 1 − *s*); otherwise on (*f*,
   *m*, *l* − 1).
3. The pivot range starts as \[*m*, *m* + 1) and grows over neighbours equal
   to the pivot on both sides. Then, scanning up from its end, items equal
   to the pivot are swapped onto the range's end and the scan stops at the
   first item that goes before the pivot; scanning down from its start, the
   same mirrored, stopping at the first item the pivot goes before. When both
   scans stop inside, those two items swap and both scans go on. When only
   the downward scan reached *f*: if the range's end isn't the stopped item,
   the range's first item swaps with its end; the range then grows by one at
   the end, its first item swaps with the stopped item, and the range moves
   up by one. When only the upward scan reached *l*: mirrored (the item
   below the range and the range's last move). When both finished, the
   pivot range splits the items: before it the ones that go first.
4. Insertion sort: each item in turn, when it goes before the first, moves
   to the front; otherwise it moves down past the items it goes before.

Frond LOD uses the same sort on its keys. [decompiled]

### Children

The number of children is (field 6012 / size) · length, truncated, computed
in double. Fallout 3 computes it in single precision: rounded(rounded(6012 /
size) · length), truncated; for fo3/euonymusbush01's trunk that is 8 where
the double gives 7.99999986, so 7. [decompiled] [oracle: spt-fo3-growth]
The truncation is x86's: a count that isn't a number (Oblivion's size is a
NaN for seed 2³¹ − 1) or doesn't fit in 32 bits gives −2³¹, so no children.
[oracle: spt-seeds] Children are branches of the next level, except when the next
level is the last one: then they are leaves. [decompiled]
[oracle: spt-growth-trace]

With *a* and *b* the fields 6010 and 6011 of the branch's own level, each
child in turn:

| Step | Branch child | Leaf |
| -- | -- | -- |
| 1 | the seed goes up by 3, as a signed 32-bit integer, and the generator is seeded with it | no seeding |
| 2 | position *p*: a uniform draw between *a* and *b*; for the first child between rounded((*b* − *a*) · *c₁* + *a*) and rounded((*b* − *a*) · *c₂* + *a*) | position *p*: a uniform draw between *a* and *b* |
| 3 | *x* = rounded((*p* − *a*) / (*b* − *a*)), or 1 when *a* = *b* | the same |
| 4 | the generator is seeded with the same seed again, and one uniform draw between 0 and 100 is thrown away | a reading of the leaf level's 6004 at *x*, then a uniform draw between −180 and 180 |
| 5 | the child is grown as a branch with that seed, at *x* | leaf placement (below) |

**Where a child branch starts.** Its parent's cross-sections *i* and *i* + 1
around *λ* = rounded(*p* · *L*): *i* + 1 is the first section whose
distance is greater than *λ*; when none is, *i* is 0 (and the fraction below
is then larger than 1), in both games. [oracle: spt-malformed]
[oracle: spt-fo3-malformed] The fraction *t* = rounded((*λ* − distanceᵢ) /
(distanceᵢ₊₁ − distanceᵢ)). Then:

- position: rounded(rounded(rounded(*Pᵢ₊₁* − *Pᵢ*) · *t*) + *Pᵢ*), per component;
- frame and axis: section *i*'s frame and direction;
- parent radius: rounded(*rᵢ* + (*rᵢ₊₁* − *rᵢ*) · *t*);
- wind weight: interpolated the same way from the sections' weights when the
  parent is on the wind level 11002 or flag 22000 is set; otherwise the
  parent's own *w*;
- a position factor rounded(*v* + (1 − *v*) · *x*), *v* the parent's (0 for
  the trunk), squared (and rounded) for children of the trunk. Not used by
  the cross-sections; it is passed on for the geometry built from them.

[decompiled] [oracle: spt-cross-sections]

*c₁* and *c₂* are the floats nearest 0.85 and 0.95 (0.8500000238418579 and
0.949999988079071), used in double. The seed in step 1 is the branch's own:
the first child gets the branch's seed + 3, the second + 6, and so on, so
each child's draws are independent of what its siblings drew.
[decompiled] [oracle: spt-growth-trace] Past 2³¹ − 1 the seed wraps to a
negative number, which seeding takes as 1: a tree seeded with 2147483600 has
children seeded with 1 from its sixteenth child of the trunk on.
[oracle: spt-seeds] [oracle: spt-fo3-seeds]

### Leaf placement

Each leaf is a candidate first: it gets a centre, then a leaf map, then the
collision test may drop it. Accepted leaves are kept in the order they are
made, and that order is the order of the leaf centres the games hand out.
[decompiled] [oracle: spt-leaves]

**Leaf maps.** Once per tree, before the trunk grows, every leaf map *i*
gives two entries, 2*i* and 2*i* + 1: into the blossom list when its 4000
is set, else into the leaf list, in map order. A leaf records its entry; the
map is entry / 2, and an odd entry of a map with a quad in 10002 has its
texture mirrored (*Texture coordinates* below). Each map's size
is (rounded(4005ₓ · *S*), rounded(4005ᵧ · *S*)), *S* the tree size 2006 (not
the drawn size), each a float product. [decompiled] [oracle: spt-leaves] When
2006 is 0 or less, the sizes are the map's 4006 as it is.
[oracle: spt-malformed] [oracle: spt-fo3-malformed]

**The centre.** For a leaf of branch *B* at *x*, with the leaf level's 6004
and 6009, the tree's drawn size *z*, and the point, frame *F* and direction
*d* where the leaf grows (found exactly as for a child branch, from *λ* =
rounded(*p* · *L*); see above): [decompiled] [oracle: spt-leaves]

1. *r* = rounded(6004(*x*) · *z*), then *r* = rounded(max(*r* / 6009, 0.01)),
   the division and the comparison in double (0.01 a double); with 6009 = 0
   the division gives infinity, and a leaf infinitely far away;
2. *a*: the uniform draw between −180 and 180 of step 4 above;
3. *R* = (rotation about *F* applied to *d*, by *a*) · *F*, as for a branch's
   start frame;
4. *R* = *Y* · *R*, with *Y* the rotation about y by 60 degrees: rows
   (*c*, 0, −*s*), (0, 1, 0), (*s*, 0, *c*), *c* and *s* from 60 as above;
5. centre *C*ₖ = rounded(*P*ₖ + rounded(*o*ₖ · *r*)), *o* the direction of
   *R*, *P* the point.

**The map.** With *v* = *x* when 3001 ≠ 0, and otherwise the *x* at which
*B* itself grows on its parent (0 for the trunk): [decompiled] [oracle: spt-leaves]

1. If the blossom list isn't empty and 3000 < *v*: one uniform draw between
   0 and 1; the leaf is a blossom when the draw ≤ 3002. No draw when
   3000 ≥ *v*.
2. A blossom takes its entry from the blossom list, other leaves from the
   leaf list. When there are no maps at all, or the list is empty, there is
   no leaf and no further draws.
3. With two or more entries, a uniform draw between 0 and 100000 (blossoms)
   or 0 and 1000000 (leaves), truncated to an integer, modulo the list's
   length, picks the entry; with one entry, no draw. Oblivion truncates to
   64 bits here and takes the low 32 as an unsigned number; from 2⁶³ on that
   is 0. [decompiled] [oracle: spt-rare-draws]

**The collision test.** 3008 picks it: 0, no test; 1, against the leaves
already accepted on *B*; 2, against every leaf already accepted in the tree.
With *e* = rounded(3007 · max(width, height)) of the candidate's map, the
candidate is dropped when some earlier leaf at *Q* has *Q*ₖ − *e* < *C*ₖ \<
*Q*ₖ + *e* for all three *k*, sums in double (Fallout 3: rounded). A dropped
leaf takes no further draws. [decompiled] [oracle: spt-leaves]
[oracle: spt-fo3-growth]

**An accepted leaf** takes two more draws, in this order, and gets these
values: [decompiled] [oracle: spt-leaf-lods] [oracle: spt-growth-trace]

1. Group: a uniform draw between 0 and 10000, truncated to an integer,
   modulo the number of leaf groups. That number isn't in the file; it is an
   engine setting, 3 unless the game changes it; both games set 2 with three
   leaf maps or fewer, else 1. [decompiled]
2. Shade *h*: 1 when 3009 is off. Otherwise, with *e* the branch's depth
   (below), *t* = rounded((1 − *e*) · *x* + *e*), *t*³ = rounded(*t* · *t* ·
   *t*), and *h* = rounded(*t*³ + rounded(1 − 3010) · (1 − *t*³)). The shade
   byte is *h* · 255 truncated.
3. Normal: with *n* = normalised(rounded(*C* − *P*)) and *m* = normalised
   of rounded(*C* − *B*), where *B* is the position of section 0 of the
   branch 3001 levels up from the leaf's (the leaf's own branch when there
   aren't that many): when √̃ of rounded((*n₀²* + *n₁²*) + *n₂²*) is not
   below 0.0001 (a double), *v*ₖ = rounded(*m*ₖ + rounded(rounded(*n*ₖ −
   *m*ₖ) · 4002)), else *v* = *m*; the normal is normalised(*v*).
4. Colour: *o*, a uniform draw between −4002 and 4002; the colour is
   rounded(4001ₖ + *o*) per channel, then shaded and packed (below).
5. Wind weight: the wind weight at the leaf's point, found exactly as for a
   child branch. Wind matrix input: the input of the leaf's branch. A
   branch on the wind level 11002 takes the next value of a counter that
   starts at the tree's seed (after the seed rule) and goes up by one per
   such branch, in growth order; every other branch takes its parent's (the
   seed for a trunk below the wind level).

**Depth** of a branch: 0 for the trunk and for a branch with no parent;
otherwise rounded((1 − *e*ₚ) · *x* + *e*ₚ), with *e*ₚ the parent's depth and
*x* where the branch grows on it. [decompiled] [oracle: spt-leaf-lods]

**Packing a colour** (*r*, *g*, *b*), with a shade byte *s* or without:
with it, each channel becomes rounded(channel · rounded(*s* / 255)). Each
channel is clamped to 0…1 and multiplied by 255 in double, truncated; the
bytes in memory are red, green, blue, then 255. Unpacking gives
rounded(byte / 255) per channel. [decompiled] [oracle: spt-leaf-lods]

### Leaf LOD

LOD 0 holds every accepted leaf in the order made. Each further LOD, up to
9011 of them, merges pairs of the LOD before. [decompiled] [oracle: spt-leaf-lods]

**Reach.** Start from −1; for each leaf map, *c* = 3007 · max(width,
height) in double; when *c* is above the reach so far, the reach becomes
rounded(*c*). A reach still at −1 becomes 10. Then *R* = rounded(reach ·
10).

**Pairs**, over the previous LOD's leaves in order: no leaf is *taken* at
first. For each leaf *i*, look at the leaves *j* = *i* + 1, *i* + 2, … and
stop at the first one that is taken. For each looked at: *s* =
rounded(((*xⱼ* − *xᵢ*)² + (*yⱼ* − *yᵢ*)²) + (*zⱼ* − *zᵢ*)²), differences and
squares in double; *d* = √̃*s*. The partner is the *j* with the smallest
*d* < *R*, the first on a tie. When there is one it becomes taken and (*i*,
*j*) is a pair. Leaf *i* itself can be taken already and still pair.

**Merging.** For LOD *k*, with *S* = rounded(*k* · 9009 + 1) (9009 default
0.5), each pair in order takes a uniform draw between 0 and 1, and is merged
when the draw is above 9010 (0 stands for 0.1). LOD *k* is the merged leaves
only, in order. A merged leaf copies the first leaf's values, except:

- centre: *T*ₖ = rounded(second + first) per component; *x* and *y* are
  rounded(*T* · 0.5); *z* = rounded(rounded(*h* · *S* · 0.5 · (4004ᵧ −
  0.5)) + rounded(*T*\_z · 0.5)), with *h* the first leaf's map height and
  4004 its origin, the product in double;
- colour: per channel rounded(rounded(first + second) · 0.5) of the unpacked
  colours, packed without a shade.

**Draws after growth**, in order: the branch LOD keys, the merge draws of
LOD 1, 2, …, then one uniform draw between 0 and 10000 per leaf group (the
groups' wind phases). [oracle: spt-growth-trace]

**Static lighting.** When 8004 is 1 (any other value is dynamic), the games
light each leaf of each LOD once, after the merges, and leave out the normals
(below). With *P* the
centre of the tree's box as it stands then (on the first compute, the box
from (0, 0, 0) to (1, 1, 1), so *P* = (0.5, 0.5, 0.5)), and 8007's bits:
[decompiled] [oracle: spt-leaf-lods]

- bit 1: the colour becomes the sum, over the engine's lights that are on,
  of each light's contribution, clamped to 0…1, packed without a shade.
  With no lights on (the default), black.
- bit 2: *u* = normalised(rounded(*C* − *P*)), *v* = normalised(rounded(*L*
  − *P*)) with *L* the brightest light's position, (0, 0, 0) with none on;
  *q* = rounded((rounded(cos(angle between *u* and *v*)) + 1) · 0.5); the
  level is rounded(8006 + *q* · (1 − 8006)); the colour becomes the
  unpacked colour times the level, each rounded, packed with the shade.

**A light's contribution.** Each of the engine's 8 lights is 16 floats: a
position (or direction) *p*, a diffuse colour *c*, a second colour *k*,
three unused, a positional flag, and attenuation factors *a₀*, *a₁*, *a₂*.
For each light that is on, in order, with the leaf's normal *n* and centre
*C*: [decompiled] [oracle: spt-leaf-lighting]

1. *t* = normalised(rounded(*p* − *C*)) for a positional light, else
   normalised(*p*); *d* = rounded((*n₂t₂* + *t₀n₀*) + *n₁t₁*). The light with
   the largest *d* (the first on a tie; none above −1) is the brightest, for
   bit 2.
2. *d* = max(*d*, 0); level *ℓ* = rounded(8006 + (1 − 8006) · *d*).
3. The second colour times the material's ambient colour: *s*ₖ =
   rounded(*k*ₖ · 8005₃₊ₖ).
4. Gain *g* = 1; for a positional light, with *r* = √̃ of
   rounded((*Δz²* + *Δx²*) + *Δy²*) of *Δ* = rounded(*p* − *C*): *g* =
   rounded(1 / rounded(*a₂* · *r* · *r* + *a₀* + *r* · *a₁*)) unless that
   sum is 0.
5. Lit: rounded(*colour₀* · *ℓ* · *c₀*), rounded(*c₁* · *ℓ* · *colour₁*),
   rounded(*ℓ* · *c₂* · *colour₂*), products in double in that order.
6. Each channel's sum so far becomes rounded(rounded(rounded(*g* ·
   rounded(lit + *s*)) + 8005₉₊ₖ) + sum).

**What the games hand out** for a leaf LOD, per leaf: [decompiled] [oracle: spt-leaf-lods]

| Array | Value |
| -- | -- |
| entry | the map entry, a byte |
| card | (groups · entry + group), a byte |
| centre | 3 floats |
| texture coordinates | 8 floats, see below |
| corners | 16 floats, see below |
| colour | 4 bytes |
| normal, tangent | the normal, twice; absent when 8004 is 1 |
| binormal | three NaNs (bits ffc00000): the games normalise the normal crossed with itself; absent when 8004 is 1 |
| wind weight | 1 − the leaf's wind weight, when the engine asks for wind data |
| wind matrix | (seed's low byte modulo the engine's matrix count) plus its first matrix, a byte, likewise |

[oracle: spt-leaf-wind]

**Texture coordinates** of entry *e*, which belongs to leaf map *m* = ⌊*e* /
2⌋, counted from 0. Each map is on its own: whether it has a quad in 10002
doesn't depend on the other maps. [decompiled] [oracle: spt-leaf-lods]
[oracle: spt-leaf-textures] [oracle: spt-fo3-leaf-textures]

- 10002 has more than *m* quads: quad *m*, (*u₀*, *v₀*, …, *u₃*, *v₃*), as it
  is for an even *e*; for an odd *e* the *u*s of corners 0 and 1, and of 2 and
  3, change places: (*u₁*, *v₀*, *u₀*, *v₁*, *u₃*, *v₂*, *u₂*, *v₃*).
- Otherwise, also without a 10000 block: (0, 1), (1, 1), (1, 0), (0, 0), for
  an even and an odd *e*. So with two quads for three maps, the first two maps
  use theirs and only the third gets these.
- With the games' texture flip setting on, as both have it in play
  (spt-in-play.md), every *v* of a quad is negated. The coordinates of a map
  without a quad are not.

**More quads than leaf maps.** The quads past the last map belong to no leaf:
the maps get the same coordinates as without them, so a single map with two
quads uses the first. But both games write the extra ones into memory behind
their array, 64 bytes for each. Whether that does harm depends on what lies
there; it can crash the game when it hands out the leaves. A library ignores
the extra quads. [decompiled] [oracle: spt-leaf-textures]
[oracle: spt-fo3-leaf-textures] Every shipped file has either no quad or as
many as leaf maps. [file]

**Corners** of entry *e* at LOD *k*, with *S* = 1 at LOD 0 and as above
otherwise, (*w*, *h*) the map's size and 4004 its origin (*a*, *b*): for an
even *e*, *a* becomes rounded(1 − *a*). Then *X₁* = rounded((1 − *a*) · *S* ·
*w*), *Y₁* = rounded((1 − *b*) · *S* · *h*), *X₂* = rounded(−(*a* · *w* ·
*S*)), *Y₂* = rounded(−(*b* · *h* · *S*)), products in double in that order;
the corners are (0, *X₁*, *Y₁*, 0), (0, *X₂*, *Y₁*, 0), (0, *X₂*, *Y₂*, 0),
(0, *X₁*, *Y₂*, 0). The same for every group. [oracle: spt-leaf-lods]

**The 7000 block** replaces all of this growth: when a file has one, no
leaves are placed (no leaf draws, no 6004 readings for them), its LODs become
the leaf LODs, and nothing is merged. spt-format.md (*7000: leaf LOD*) says
how many LODs there are and which field sets what.
[oracle: spt-malformed] [oracle: spt-fo3-malformed]

- The arrays above are filled from the cards as from grown leaves, with the
  entry 7011 and the group 7007.
- A group at or past the number of leaf groups isn't an error. The texture
  coordinates are still those of entry 7011. The corners belong to entry
  ⌊card / groups⌋, with *card* = groups · 7011 + 7007, so they move on to a
  later entry. With 2 groups, 7011 = 0 and 7007 = 7, the card is 7: the
  texture coordinates of entry 0 on the corners of entry 3. Grown leaves have no
  such groups. [decompiled] [oracle: spt-leaf-textures]
  [oracle: spt-fo3-leaf-textures]
- When that later entry is past the last map, the corners are whatever lies
  in memory (`undefined` in the oracles). A library reports an error, as for
  a map entry that is too large.
- Unless 8004 is 1, the colour is 7006 as it is and the normal 7010 as it is,
  not normalised.
- With static lighting, the colour is computed as above from 7006.

### Choosing LODs

The games pick the LODs to draw from the tree's LOD level *λ*: 1 near, 0
far, rounded(1 − (√̃*s* − near) / (far − near)) clamped to 0…1, with *s* the
rounded squared distance from the camera and near and far the tree's 2003
and 2001 (in play, the games' own values: *What the games set before
growth*). [oracle: spt-lod-level] [oracle: spt-fo3-lod-level] When near and
far are equal, *λ* is 1 closer than that, 0 further away, and not a number at
exactly that distance. Each part comes with an alpha-test value: 84, the games'
alpha-test setting, for a LOD drawn alone, rising toward 255 as a LOD fades
out. [decompiled] [oracle: spt-lod-choice]

**After loading**, a tree with 9002 = 2 is kept as 9002 = 1 with fade offset
0.5, whatever 16014 says. Otherwise the fade offset *o* is 16014 (0 when
absent [oracle: spt-missing-blocks]). [decompiled] [oracle: spt-lod-choice]

**The fade** over *n* LODs: *σ* = rounded(1 / *n*), *p* = rounded((1 −
*λ*) / *σ*), *k* = *p* truncated, plus 1 when rounded(*p* − *k*) ≥ 0.5; *δ* =
rounded((1 − *λ*) − *k* · *σ*). When *k* is 0 or *n*, or 9003 < |*δ*|: one
LOD, min((1 − *λ*) · *n* truncated, *n* − 1), alpha 84. Otherwise two: with
*β* = rounded(1 − (9003 − *δ*) / (2 · 9003)), LOD *k* − 1 with *f* =
rounded(1 − (*β* − *o*) / (1 − *o*)) and LOD *k* with *f* = rounded(*β* /
(1 − *o*)), each *f* capped at 1; alpha rounded(rounded(pow(rounded(1 −
*f*), 9004)) · (255 − 84) + 84).

When a fade divides by 0, it follows IEEE arithmetic, without an error:
[oracle: spt-lod-fades] [oracle: spt-fo3-lod-fades]

- 9003 = 0: the fade is only reached where *δ* is exactly 0; *β* isn't a
  number then, and neither is either *f*.
- *o* = 1: the divisions by 1 − *o* give plus or minus infinity, or not a
  number.
- An *f* that isn't a number is capped at 1 like one that is too large.
- pow(0, 9004) is 0 for a positive 9004, 1 for 9004 = 0 (so alpha 255) and
  infinity for a negative one (alpha infinity).
- With a negative 9003 nothing fades.

**Leaves**, with *n* = 9011, plus 1 when the engine counts its billboard as
the last LOD (a setting of the games'):

- 9002 = 3: LOD 0, alpha 84.
- 9002 = 1: the fade over *n*; a LOD at or past 9011 is left out (it is the
  billboard).
- Otherwise: one LOD, *k* = (1 − *λ*) · *n* rounded to nearest, ties to
  even, and *n* − 1 when that gives *n*; alpha 84; left out at or past 9011.

**Branches and fronds**: LOD (1 − *λ*) · 9007 truncated, minus 1 when that
gives 9007; fronds the same with 13009. Alpha 84. When the engine counts its
billboard, take the fade over 9011 + 1 LODs: when its first LOD is the last
(the billboard), neither branches nor fronds are drawn (LOD −1, alpha 255);
when it is the one before, their alpha is that LOD's fade alpha.

### Fronds

No shipped tree grows fronds: only one sets 13007, and its frond level is
its leaf level. The oracle grows shipped trees with frond fields changed.
[oracle: spt-fronds]

**Frond branches.** When 13007 is set, every branch on a level at or above
13002 is a frond branch. It is grown like any branch, with these
differences: it makes no flares (so no C library `rand` draws), no vertices,
no normals and no strip; it is left out of the branch LOD; its children
grow as usual. Instead it becomes a *guide*. [decompiled] [oracle: spt-fronds]

**A guide** holds one point per cross-section, in order: position, frame,
and wind weight, plus the branch's wind matrix input. The wind weight is the
section's, except on levels above the wind level with 22000 off, where it is
the branch's incoming *w* (the section's own is 0). After the sections, from
the branch's generator: [decompiled] [oracle: spt-fronds]

1. Length *L*: from 0, for each pair of consecutive points
   rounded(√̃rounded((*Δz²* + *Δx²*) + *Δy²*) + *L*), differences and squares
   in double; 0 for a single point.
2. With no frond textures (13008 empty): texture 0, size rounded(*L* · 0.5),
   offset 0. Otherwise: texture = a uniform draw between 0 and 100000,
   truncated, modulo the number of textures; size rounded(14003 · *L* · 0.5),
   then rounded(14004 · size), of that texture; offset a uniform draw between
   its 14005 and 14006, negated when this guide is the 1st, 3rd, 5th… of the
   tree.
3. Weight: rounded(*r* · *L*), *r* the branch's radius (after the clamp).

**Frond LOD**, after the leaf LODs, with the guides in growth order:
[decompiled] [oracle: spt-fronds]

1. Total: the weights summed, each sum rounded; *w*max the largest; *q* =
   rounded(*w*max²).
2. A guide with *w* ≤ (1 − 13013) · *w*max, in double, gets a key from a
   uniform draw *u* between 0 and 13012: rounded((1 − *u*) · *w* +
   rounded(*q* · *u*)). The others are big and take no draw.
3. The order: the big guides, last first, then the others by key, highest
   first.
4. For each LOD *i* of the 13009: the share is 13010 when there is one LOD,
   else rounded((13011 − 13010) · rounded(*i* / (13009 − 1)) + 13010). When
   share · total is above 0, guides are taken in order while the sum of the
   weights taken so far (each sum rounded) is not above share · total, so
   the guide that crosses it is taken too.

The draws come between the leaf LOD merges and the leaf groups' wind
phases. [decompiled]

**Frond geometry** is made after the frond LOD keys, for the guides of
frond LOD 0 in their order; every LOD uses those vertices with its own
strips. Colours are white (all bytes 255). [decompiled] [oracle: spt-fronds]

**Extrusion** (13003 = 1). Per guide, with size *z* and *n* = 13006:
[decompiled] [oracle: spt-fronds]

1. Profile: *b* = rounded(13005(0) · *z*); for *i* = 0 … *n* − 1, *t* =
   rounded(1 − *i* / (*n* − 1)), point (0, rounded(−*t* · *z*),
   rounded(13005(*t*) · *z* − *b*)), the product in double; then the
   points *n* − 2 … 0 again with *y* negated. Each reading of 13005 takes
   its draw, in that order. *P* = 2*n* − 1 points.
2. Profile normals: the angle of a step from point *a* to *b* is
   rounded(atan2(rounded(*b_z* − *a_z*), rounded(*b_y* − *a_y*))). For
   point *j*: π/2 (the float) when *j* = *n* − 1; the next step's angle +
   π/2 for the first; the previous step's + π/2 for the last; otherwise
   rounded((previous + next) · 0.5 + π/2). The normal is (0, *c*, *s*) of
   that angle, normalised.
3. Turn: *X* = rows (1, 0, 0), (0, *c*, *s*), (0, −*s*, *c*) of the guide's
   offset in degrees. For guide point *k* (of *m*), *M* = *X* · its frame
   and *M'* = *X* · the frame of point *k* − 1 (its own for *k* = 0).
4. For profile point *p* with normal *q*: *M p* = (rounded((*M*₃*p*₁ +
   *M*₀*p*₀) + *M*₆*p*₂), rounded((*M*₄*p*₁ + *M*₁*p*₀) + *M*₇*p*₂),
   rounded((*M*₅*p*₁ + *M*₂*p*₀) + *M*₈*p*₂)); *s* = rounded(*M'p* + *Mp*)
   per component. Position: rounded(point + rounded(*s* · 0.5)). Tangent:
   normalised(*s*). Normal: normalised(rounded(rounded(*M'q* + *Mq*) ·
   0.5)). Binormal: normalised(normal × tangent). A profile point at the
   origin gives NaN tangents and binormals (bits ffc00000).
5. Texture coordinates: (rounded(*j* / (*P* − 1)), rounded(*k* / (*m* −
   1))); then for *k* ≥ 1, along each profile line *j*, *v* is replaced by
   rounded(*L*ₖ / *L* · 0.999000012874603), *L*ₖ the running sum of √̃ of
   rounded((*Δz²* + *Δx²*) + *Δy²*) between the line's vertices, *L* its
   total. *v* is negated when one of the games' settings is on.

Vertices go guide by guide, point by point, profile point by profile point.

**Blades** (13003 = 0). Per guide (size *z*, *m* points, offset *o*), for
each blade *b* of the 13004, with step rounded(180 / 13004): the turn *X* of
rounded(*o* + rounded(*b* · step)) degrees. For point *k*: *M* = *X* · the
frame of point *k* (of *k* − 1 for the last point); the side *e*ₖ = row 1
of *M*; *ze* = rounded(*z* · *e*ₖ) per component. [decompiled] [oracle: spt-fronds]

- Positions, two per point: for *k* = 0, left rounded(*ze* + *P*), right
  rounded(*P* − *ze*); otherwise with *zp* = rounded(*z* · *e*ₖ₋₁), left
  rounded(rounded(rounded(*P* + *ze*) + rounded(*zp* + *P*)) · 0.5), right
  rounded(rounded(rounded(*P* − *ze*) + rounded(*P* − *zp*)) · 0.5).
- Normal: normalised(rounded(point 1 − point 0)) for *k* = 0, else
  normalised(rounded(point *k* − point 0)). Tangent: *e*ₖ. Binormal: *c* =
  *e*ₖ × normal (each component rounded once); normalised(*c*) when √̃ of
  rounded((*c_x²* + *c_y²*) + *c_z²*) is at least 0.1, else the normal.
- Texture coordinates: left (1, *v*), right (0, *v*), *v* = rounded(*k* /
  (*m* − 1)); then for *k* = 1 … *m* − 2, *v* = rounded(*L*ₖ / *L* ·
  0.999000012874603) along that edge, with the lengths, sums
  of √̃ of rounded((*Δz²* + *Δy²*) + *Δx²*), measured on the guide's first
  blade, for every blade.

Vertices go guide by guide, blade by blade, point by point, left then right.
A blade's strip is its 2*m* vertices in order; frond LODs only drop guides.

**Frond textures with a quad.** When the frond's texture has a quad in field
10004, the quad then moves the texture coordinates of either kind; the
formula is at 10004 in [spt-format.md](spt-format.md). No shipped file has
one. [decompiled] [file]

**Extrusion strips** for frond LOD *i*: *f* = 1 with one LOD, else rounded(1
− *i* / (13009 − 1)). Rows *R* = trunc(rounded((*m* − *r₀*) · *f* + *r₀*)),
*r₀* = 14007 + 1; row step rounded(*m* / (*R* − 1)). Columns *C* =
trunc(rounded((*P* − *c₀*) · *f* + *c₀*)), *c₀* = 2 · 14008 + 1; column step
rounded(*P* / (*C* − 1)). For row *r* = 0 … *R* − 2: *a* = trunc(step · *r*),
*b* = trunc(step · (*r* + 1)), or *m* − 1 for the last row or past it;
columns 0 … *C* − 1 on even rows and back on odd ones, column trunc(*c* ·
column step), *P* − 1 for the last, at most *P* − 1; each gives *s* + *Pa* +
column and *P*(*b* − *a*) + *s* + *Pa* + column, *s* the guide's first
vertex (as in LOD 0, by position in the list); after every row but the last
the previous index repeats. The LOD joins its guides' strips as branch LODs
do. [decompiled] [oracle: spt-fronds]

### Bounds

After growth and the LODs, the games keep a box and a radius:
[decompiled] [oracle: spt-bounds]

1. The box grows from empty over every branch vertex, then for every leaf of
   every leaf LOD over six points, the centre with one coordinate moved by
   ± *R* (each sum rounded), then over every frond vertex. *R* for a leaf
   map, with its size (*w*, *h*) and pivot (*a*, *b*) = (rounded(4004ₓ · *w*),
   rounded(4004ᵧ · *h*)): the largest of 0 and √̃rounded(*u*² + *v*²) for the
   corner offsets (*u*, *v*) = (−*a*, −*b*), (*w* − *a*, −*b*), (*w* − *a*,
   *h* − *b*), (−*a*, *h* − *b*), in that order, products and sums in
   double.
2. The radius is twice the largest √̃rounded(*x*² + *y*²) over the box's
   four horizontal corners (min or max *x* with min or max *y*), rounded.

The LOD level (see Choosing LODs) is not related to this radius.

### Self-shadow coordinates

Each branch vertex (and frond vertex) gets (*u*, *v*) on the self-shadow
map, after the bounds: with the box's *c*ₖ = rounded(rounded(maxₖ + minₖ) ·
0.5) and *s* = rounded(√̃rounded((*Δy²* + *Δx²*) + *Δz²*) · 0.5) of its
diagonal *Δ*, for an axis *A* (18002 for *u*, 18003 for *v*): *L* =
rounded(*c* − rounded(*s* · *A*)), *H* = rounded(rounded(*s* · *A*) + *c*);
the vertex's foot on the line *LH* is *L* + rounded(*t* · *d*) per
component, *d* = normalised(rounded(*H* − *L*)), *t* = rounded dot of
rounded(*V* − *L*) with *d* (the foot is *L* when *L* = *H*); the coordinate
is rounded(√̃ of rounded((*e_z²* + *e_x²*) + *e_y²*) / (2*s*)), *e* = foot −
*L*.

**The rectangle.** When the file gives field 20005 (spt-format.md), four
corners (*u₀*, *v₀*) to (*u₃*, *v₃*), the coordinates are mapped into it:
rounded(*u₁* + *u* · (*u₀* − *u₁*)) and rounded(*v₂* + *v* · (*v₀* − *v₂*)),
in double in Oblivion and every step rounded in Fallout 3. So corner 0 is
where (1, 1) goes, and corner 3 and the other halves of 1 and 2 aren't used.
A file without 20005 has no such mapping, with or without a 10000 block.
After that *v* is negated when the games' texture flip setting is on, as both
turn it on at start (spt-in-play.md); the oracle has both.
[oracle: spt-self-shadow-rectangle] [oracle: spt-fo3-self-shadow-rectangle]

Only one shipped tree has axes; in the others they are 0 and
the array is meaningless. [decompiled] [oracle: spt-self-shadow]

### Wind on the CPU

The wind matrices are the engine's: 4 × 4 floats each, a point *c* going to
*Mc*, each component rounded once at the end:

| Component | Value |
| -- | -- |
| *x* | ((*M*₄*c_y* + *M*₀*c_x*) + *M*₈*c_z*) + *M*₁₂ |
| *y* | ((*M*₁*c_x* + *M*₅*c_y*) + *M*₉*c_z*) + *M*₁₃ |
| *z* | ((*M*₂*c_x* + *M*₆*c_y*) + *M*₁₀*c_z*) + *M*₁₄ |

When the engine asks for leaf wind on the CPU, each leaf centre
of each LOD becomes, with *w* = rounded(1 − its wind weight) and *M* its
wind matrix: (rounded(*w* · (*Mc_x* − *c_x*) + *c_x*), rounded(*c_y* + *w* ·
(*Mc_y* − *c_y*)), rounded(*c_z* + (*Mc_z* − *c_z*) · *w*)), differences in
double. Branch vertices move the same way with their own weight and matrix
arrays when the branch wind method asks for it [decompiled].
[decompiled] [oracle: spt-leaf-cpu-wind]

### Wind settings

Each tree keeps a phase, a strength, *x* and *y*, and two rates. A new tree
has phase 0 and strength 0.25. When growth starts, the general wind block
1011 sets *x* = 5004ₓ, *y* = 5004ᵧ, strength *s* = 5005, rate_y =
rounded(*s* · 8 · *y*) and rate_x = rounded(*s* · 180 · *x*), products in
double from the left; the phase stays. [decompiled]
[oracle: spt-wind-strength]

Setting the time *t* stores it for all trees and marks geometry with wind
on the CPU for rebuilding. Setting the strength to *s*, from a previous
strength *a* and phase *b* (−1 for either means the tree's own), does the
same marking for that tree and:

- rate_y = rounded(*s* · 8 · *y*), rate_x = rounded(*s* · 180 · *x*);
- *g* = rounded(8 · *a* · *y*), the rate before;
- phase = rounded((*b* + *t* · *g*) − *t* · rate_y), in double, so that
  phase + *t* · rate_y is where it was;
- the strength becomes *s*. A negative *s* changes nothing.

[decompiled] [oracle: spt-wind-strength]

Fallout 3 rounds every step here and where Compute sets the rates from the
1011 values, products left to right: rate_y = rounded(rounded(*s* · 8) ·
*y*), and phase = rounded(rounded(*b* + rounded(*t* · *g*)) − rounded(*t* ·
rate_y)). For obl/treecpginkgo the starting rate_x then differs from
Oblivion's in the last bit.
[oracle: spt-fo3-wind-strength]

The tree's own geometry never reads the phase or the rates; they are there
for the engine. Oblivion sets the strength to 0 (with −1, −1) before growth,
which growth then replaces with 5005, so only the phase keeps the call. It
turns off wind on the CPU for branches, fronds and leaves, and fills the
wind matrices in its own code: they are not part of the tree. [decompiled]

## Inputs of the oracles

What the oracle files don't say themselves. Hashes are the first 16 hex
digits of a SHA-256 over little-endian bytes, without padding unless stated.
A tree is grown with the file's own seed unless stated.

- **[oracle: spt-curves]**, **[oracle: spt-file-curves]**: the generator is
  seeded with 12345. Then the curve is read at *x* = 0, 0.1, 0.25, 0.333, 0.5,
  0.77, 0.999 and 1 (as floats), then its spread is read at the same eight,
  without seeding again.

- **[oracle: spt-growth-trace]**: stops after 3000 events per file.
  obl/shrubms14boxwood is complete with 2446; fo3/pine01 is cut off.

- **[oracle: spt-leaf-lighting]**, **[oracle: spt-fo3-leaf-lighting]**: lights
  0 and 3 are on, the others off. No value of the tree is changed.

  |  | Light 0 | Light 3 |
  | -- | -- | -- |
  | Kind | directional | positional |
  | *p* | (0.3, 0.5, 0.8) | (10, −5, 20) |
  | Diffuse | (0.9, 0.8, 0.7) | (0.5, 0.6, 0.7) |
  | Specular | (0.2, 0.3, 0.4) | (0.1, 0.1, 0.1) |
  | *a₀*, *a₁*, *a₂* | 1, 0, 0 | 1, 0.01, 0.001 |

- **[oracle: spt-leaf-cpu-wind]**, **[oracle: spt-fo3-leaf-cpu-wind]**: the
  engine's matrix count is 5 and the first matrix is 2, so leaves use matrices
  2 to 6. Matrix *i*, elements 0 to 15: (0.99, 0.05*i*, 0, 0, −0.05*i*, 0.99,
  0, 0, 0, 0, 1.01, 0, 0.1*i*, −0.2, 0.3*i*, 1), each computed in double and
  rounded.

- **[oracle: spt-leaf-wind]**, **[oracle: spt-branch-wind]**,
  **[oracle: spt-fo3-wind]**: the same count
  and first matrix.

- **[oracle: spt-branch-texture-flip]**, **[oracle: spt-fo3-branch-texture-flip]**:
  the branch vertices of LOD 0 of the file of [oracle: spt-made-up-file], with the
  setting (`flip`) off and on. `vertex` counts the grown vertices; those that no strip uses
  aren't drawn and aren't listed. `grown_` is what the library hands out, `drawn_` what the
  engine's branch mesh has.

- **[oracle: spt-main-thread-growth]**, **[oracle: spt-fo3-main-thread-growth]**:
  the file's own seed, the x87 at 24 bits (control word 0x007F). The hashes
  are over the branch positions and the leaf centres of the most detailed
  LOD. `same_counts_at_53_bits` is 1 when growth at 53 bits gives as many
  vertices and leaves; the two `moved` columns are the farthest distance
  between the same point at both precisions, empty when the counts differ.
  `largest_extent` is the tree's largest side.

- **[oracle: spt-fronds]**: `variant` lists the 13000 fields that were
  replaced. `guides_sha256` is over the guides of the row's frond LOD, in
  that LOD's order, 20 bytes each: length (float), size (float), texture (a
  byte, then three bytes 0), offset (float), weight (float).
  `extra_sha256` is over the first 4 · `vertices` bytes of the fronds'
  self-shadow coordinates (*u*, *v* pairs of floats), so only half of the
  array. These trees have no shadow axes, so every value in it is the same:
  rounded(√̃0 / (2*s*)), *s* as in *Self-shadow coordinates*.

- **[oracle: spt-fo3-fronds]**: the same variants, without those two columns.

- **[oracle: spt-fo3-in-play-arrays]**, **[oracle: spt-fo3-record-dimming]**,
  **[oracle: spt-fo3-growth-trace]**, **[oracle: spt-fo3-cross-sections]**:
  Fallout 3's answers to the same runs as the tables of the same name without
  `fo3`.

- **[oracle: spt-fo3-missing-blocks]**: the same files as
  [oracle: spt-missing-blocks]. Instead of a trace, `positions_sha256` and
  `wind_weights_sha256` are over the branch vertices' positions and wind
  weights (floats).

- **[oracle: spt-made-up-file]**: a small file of our own, in hexadecimal. No
  game file's data is in it. It has three levels, three leaf maps and every
  block, with the fronds off.

- **[oracle: spt-malformed]**, **[oracle: spt-fo3-malformed]**: one row per
  changed copy of the made-up file.

  - `edits`: what to change, separated by spaces, each *position* :
    *removed* : *inserted*. At *position* (in the unchanged file, from 0)
    take out *removed* bytes and put the hexadecimal bytes in their place. The
    edits are in order of position and don't overlap; apply them from last to
    first.
  - `loading` and `growth`: `ok`; `error`, the game's own error; `out of range`, a failed range check that ends Oblivion; `crash`, a read or write
    where no memory is; `memory`, a request for more memory than there is;
    `endless`; empty when it wasn't reached.
  - `undefined`: the columns whose values changed with what was in memory
    before. They are left empty.
  - The tree is grown with seed 1 given to growth, so the file's own, with
    branch dimming 0, and with wind data handed out with matrix count 5 and
    first matrix 2. The leaf group count is the library's 3.
  - `branch_lod_indices` and `leaves`: the number of strip indices, or of
    leaves, of each LOD.
  - The branch and frond hashes are over the vertices in order, 3 floats for
    positions and normals, 4 bytes for colours, 2 floats for texture
    coordinates, a float for a wind weight and a byte for a matrix;
    `branch_indices_sha256` is over every LOD's joined strip in turn,
    16 bits an index. The leaf hashes are over all LODs in turn, one array at
    a time, with the sizes of the table in *Leaf LOD*. `leaves` is `crash`
    when the game crashes on handing them out.

- **[oracle: spt-starting-values]**, **[oracle: spt-fo3-starting-values]**:
  `part` numbers the floats of a field with several, `kept` is 0 for a field
  the game doesn't keep.

- **[oracle: spt-lod-fades]**, **[oracle: spt-fo3-lod-fades]**: the made-up
  file with 9003, 9004, 16014 (floats as hexadecimal bits, highest byte
  first) and 9011 replaced; `billboard`: the billboard counted as a LOD. A LOD
  of −1 or an empty one isn't drawn. The LOD levels −0.25 and 1.25 can't occur
  in play.

- **[oracle: spt-self-shadow-rectangle]**, and the same for Fallout 3: `edits`
  as in [oracle: spt-malformed]; `flip`: the texture flip setting;
  `coordinates_sha256` over the *u*, *v* pairs of every branch vertex;
  `first_coordinates` the first four pairs, as bits.

- **[oracle: spt-leaf-textures]**, and the same for Fallout 3: the leaves of
  the first leaf LOD, one a row, of the made-up file grown as for
  [oracle: spt-malformed].

  - `edits`: as there. They keep the first `leaf_maps` leaf maps and give 10002
    `quads` quads; number *c* (from 1) of quad *q* (from 1) is *q* + *c* / 16.
    Where `leaves_from` is `7000`, a 7000 block has the leaves, and 9011 is 1.
  - `groups`: the leaf group count, set before growth. `flip`: the texture flip
    setting.
  - `leaf` counts from 0. `7011` and `7007` are the block's, or for grown
    leaves the entry and the group. `undefined`: as in [oracle: spt-malformed].
  - `texcoords` and `corners`: 8 and 16 floats.
  - Every array has 4096 unused bytes behind it here, so that quads past the
    last map do no harm. `without_room` says what the same run does with no such
    bytes: `ok`, or `crash` on handing out the leaves. The crash belongs to the
    order of the arrays in the oracle's memory, and so do the ones in
    [oracle: spt-malformed] for a single leaf map with three quads.

- **[oracle: spt-kept-seeds]**, and the same for Fallout 3: the made-up file
  with its 2005 replaced. `before`: what the same running game grew first.
  `by the clock`: the result changes with the clock.

- **[oracle: spt-rare-draws]**: the made-up file with its 2005 replaced by
  `seed`, grown by Oblivion. The seed is chosen so that draw number `draw` of
  the trunk, or of its second child, comes from entry 128, with `state` as *x*.
  The trunk's draws are counted from the seeding with 2005, so the first is
  the size. The child's are counted from the seeding with 2005 + 6, so the
  first is its position, drawn before the generator is seeded with it again. `growth`:
  `out of range` where the game stops. The other columns are those of
  [oracle: spt-malformed].

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| Generator seeded with 2, 3, 7, 1000, 12345, 999999, 2³¹ − 2: first 40 draws each | bit-exact values | [oracle: spt-random] |
| Seed 0 or a negative seed other than −1 | treated as 1 | [decompiled] |
| Seed 2³¹ − 2, the largest | no overflow in the step | [oracle: spt-random] |
| State whose next step gives *x* = 2147483520 | *r* just below 1, index 127, normal draw | [oracle: spt-random] |
| State whose next step gives *x* = 2147483646 | index 128: −∞, then the state's low half is overwritten; next 7 draws bit-exact | [oracle: spt-random] |
| Trees in which entry 128 is drawn for the size, an angle, a curve, a position, a leaf map or a group | bit-exact, except where an angle is infinite; an error where the game stops | [oracle: spt-rare-draws] |
| Fallout 3: the same seeds and states | the same numbers, except index 128: 106, then the refill is written over the float after the table and the state is kept; next 7 draws bit-exact | [oracle: spt-fo3-random] |
| Seed 2³¹ − 1 | *x* stays 2³¹ − 1, every step gives 1; Oblivion's first draw is a NaN (the state's low half), Fallout 3's is 106 | [decompiled] [oracle: spt-seeds] [oracle: spt-fo3-seeds] |
| Every shipped file grown with seeds 7, 2147483600 (children's seeds wrap) and 2³¹ − 1 | bit-exact branch positions and leaf centres | [oracle: spt-seeds] [oracle: spt-fo3-seeds] |
| Every shipped file grown with 2006 and 2007 times 10, as in play | bit-exact branch positions and leaf centres | [oracle: spt-in-play] |
| Tree seed 0 | a seed between 2 and 1000000 is picked; result not reproducible | [decompiled] |
| Tree seed 1 | the seed there is stays; 1200 when there is none | [oracle: spt-kept-seeds] |
| Straight-line curve (two points, directions along the line) | table *y* = table *x*; bit-exact table | [oracle: spt-curves] |
| Flat curve (*y* constant) | every entry the same *y* | [oracle: spt-curves] |
| Three or four points, mixed directions | bit-exact table and readings | [oracle: spt-curves] |
| Minimum above maximum, negative values, variance > 0 | readings follow the formula; variance draws consume the generator | [oracle: spt-curves] |
| Direction of length 0 | left as it is; control points fall on the points | [oracle: spt-curves] |
| Long tangent lengths (2.0) | segments may loop back in *x*; table search falls back to the previous sample | [oracle: spt-curves] |
| Tabs, line feeds, carriage returns between tokens | same as spaces | [oracle: spt-curves] |
| Point count written as `2.9` | read as 2 | [oracle: spt-curves] |
| Text after the last point (`}` or anything) | ignored | [oracle: spt-curves] |
| Exactly one point | the games' table is all NaN: decide whether to match or reject | [oracle: spt-curves] |
| No points, no `{`, or a first word other than `BezierSpline` | the games fail on an out-of-range check: an implementation reports an error | [oracle: spt-curves] |
| Reading at *x* = 0, *x* = 1, *x* = 0.999 | first entry, entry 499, interpolation in the last interval | [oracle: spt-curves] |
| Reading with variance 0 | still takes one draw | [oracle: spt-curves] |
| Spread at *x* = 0, 0.999, 1 and between entries | nearest entry, not interpolated; one draw | [oracle: spt-curves] |
| Reference byte 7, record list of 3 seeds | entry 1 (7 mod 3) | [oracle: spt-seed-choice] [oracle: spt-fo3-seed-choice] |
| Reference byte 255 | a random entry | [oracle: spt-seed-choice] [oracle: spt-fo3-seed-choice] |
| Reference byte smaller than the list length | entry *b* | [oracle: spt-seed-choice] [oracle: spt-fo3-seed-choice] |
| Record with no seeds | seed 0: picked, not reproducible | [oracle: spt-seed-choice] [oracle: spt-fo3-seed-choice] |
| Every distinct curve in the shipped files (870 of 5378) | bit-exact tables, readings and spreads; directions that aren't round numbers test the length's rounding | [oracle: spt-file-curves] |
| Order of curve readings, spreads and direct uniform draws while growing two small trees | the same sequence of (kind, level, tag, *x*) and draw ranges | [oracle: spt-growth-trace] |
| Growth order of two small trees, leaf placement included, from the seed alone | every reading, spread and direct draw in the same order, with bit-exact *x* and ranges | [oracle: spt-growth-trace] |
| Trunk children of two trees | each child's *x* bit-exact, from the seed + 3 per child rule | [oracle: spt-growth-trace] |
| Level with 6010 = 6011 | every child at *x* = 1, no division | [decompiled] |
| Level 16002 = 1 and = 3 | cross-sections evenly spaced, and spaced as *k*³ | [oracle: spt-growth-trace] |
| Child count with (6012 / size) · length just below a whole number | truncated, not rounded | [decompiled] |
| The same in Fallout 3 (fo3/euonymusbush01's trunk: 7.99999986) | single precision rounds it up first: 8 children, one more branch and its leaves | [oracle: spt-fo3-growth] |
| Every shipped file grown by Fallout 3's code | bit for bit with every step rounded to single precision and the exceptions in *Fallout 3's arithmetic*: vertex and leaf counts, branch positions, normals, tangents, binormals and texture coordinates, leaf centres, bounds | [oracle: spt-fo3-growth] |
| Their branch and leaf LODs in Fallout 3 | strips and every per-leaf array bit-exact | [oracle: spt-fo3-branch-lods] [oracle: spt-fo3-leaf-lods] |
| Their branch and leaf wind arrays in Fallout 3, and fo3/whiteoak01's self-shadow coordinates | bit-exact | [oracle: spt-fo3-wind] [oracle: spt-fo3-self-shadow] |
| Leaf centres moved by the wind on the CPU in Fallout 3 | bit-exact with every step rounded | [oracle: spt-fo3-leaf-cpu-wind] |
| Static leaf lighting with two lights on in Fallout 3 | colours bit-exact with every step rounded | [oracle: spt-fo3-leaf-lighting] |
| The frond test variants in Fallout 3 | every frond LOD's strip and vertex arrays bit-exact | [oracle: spt-fo3-fronds] |
| fo3/euonymusbush01 with 13006 = 4 in Fallout 3 | the profile heights only match with the x87 form | [oracle: spt-fo3-fronds] |
| fo3/sugarmaple01's leaves in Fallout 3 | their *x* only matches with (*position* − *first*) and (*last* − *first*) rounded before dividing | [oracle: spt-fo3-growth] |
| First child of a level other than the trunk | the narrow 0.85 to 0.95 range applies there too | [decompiled] |
| Next level is the last | children are leaves: no seeding, no narrow range for the first | [decompiled] [oracle: spt-growth-trace] |
| Cross-sections of every branch of two trees, from the tree's seed alone | direction, position, radius, frame, distance and wind weight bit-exact; children's start values bit-exact | [oracle: spt-cross-sections] |
| Flag 22000 off | wind weight 0 on every branch above the wind level | [oracle: spt-cross-sections] |
| Wind level 11002 = 1 (most Oblivion and Fallout 3 trees) | branch wind weights 1 on the trunk, the level-*W* rule on its children; leaves interpolate from level-1 parents; matrix inputs count up per level-1 branch | [oracle: spt-leaf-wind] |
| Child base wider than 0.85 of the parent's radius there | base radius clamped | [decompiled] |
| A child placed past the last cross-section's distance (6010 = 1.5 on level 1 of the made-up file) | section 0 is used and the fraction exceeds 1, in both games, also after a sibling that found another section | [oracle: spt-malformed] [oracle: spt-fo3-malformed] |
| Direction exactly along gravity | cross product 0: normalising divides by 0; decide whether to match | [decompiled] |
| Dot product just outside −1…1 from rounding | clamped before arccos | [decompiled] |
| Branch vertex positions, normals, tangents, binormals and texture coordinates of every shipped tree | bit-exact | [oracle: spt-branches] |
| The texture flip setting off and on, for the 190 drawn vertices of a made-up tree, some with *v* = 0 | *v* as grown, negated, 0 to −0; drawn the same | [oracle: spt-branch-texture-flip] [oracle: spt-fo3-branch-texture-flip] |
| Ring of radius 0 | NaN normals (bits ffc00000) where a difference has length 0 | [oracle: spt-branches] |
| Level with 16002 = 0 | section 0 at 0, all others at 1 | [oracle: spt-branches] |
| Level with 16003 = 0 | no flares, no `rand` draws | [decompiled] |
| Flare whose angle is within π of 0 and *θ* near 2π | wrapped before comparing | [decompiled] |
| A tree without 16013 | flare seed 444, the most common value in shipped files (96 of 149) | [oracle: spt-missing-blocks] |
| A tree without 11000 | wind level 1 | [oracle: spt-missing-blocks] |
| Every shipped tree's 1011 values, then strengths 0, 0.3, 1, 2.5 at growing times, with −1 and given previous values | bit-exact settings | [oracle: spt-wind-strength] |
| The same in Fallout 3 | bit-exact with every step rounded; in double 253 of 1043 calls differ | [oracle: spt-fo3-wind-strength] |
| Negative strength | refused; settings unchanged | [decompiled] |
| A tree without 22000 (2 shipped) | the flag the last tree read left; off in a fresh process | [oracle: spt-missing-blocks] |
| Every branch LOD of every shipped tree | joined strips bit-exact, except the cases below | [oracle: spt-branch-lods] |
| 9013 > 0 (2 shipped trees) | keys drawn from where growth left the generator; LODs bit-exact | [oracle: spt-branch-lods] |
| Equal keys among more than 32 branches (4 shipped trees, LOD 0) | the library sort's order; bit-exact | [oracle: spt-branch-lods] |
| LOD share 0 | no branches: 0 strips, 0 indices | [oracle: spt-branch-lods] |
| Leaf centres of every shipped tree | count and centres bit-exact, in order | [oracle: spt-leaves] |
| Collision modes 1 and 2 (both in shipped trees) | the same leaves dropped | [oracle: spt-leaves] |
| 3001 = 0 and 3001 = 1 (both in shipped trees) | blossom test on the branch's *x* or the leaf's | [oracle: spt-leaves] |
| Collision reach from 4005 · 2006, not 4006 | a reach from 4006 drops far too few leaves in most shipped trees | [oracle: spt-leaves] |
| Collision mode 0 | every candidate kept; two draws each | [decompiled] |
| Exactly one map entry in the chosen list | not possible: maps give entries in pairs | [decompiled] |
| No blossom maps | no blossom draw at all | [decompiled] |
| A tree with no leaf maps | no leaves, no draws after the angle | [decompiled] |
| Leaf LODs of every shipped tree (319) | counts, centres, entries, cards, texture coordinates, corners, colours, normals, binormals, tangents bit-exact | [oracle: spt-leaf-lods] |
| A tree with 8004 = 1 (most shipped trees) | no normals, binormals or tangents; colours statically lit | [oracle: spt-leaf-lods] |
| 8007 bit 1 set, no lights on | black leaves | [oracle: spt-leaf-lods] |
| A directional and a positional light on, every LOD of every shipped tree | colours bit-exact | [oracle: spt-leaf-lighting] |
| A 10000 block with leaf quads (Fallout 3 trees) | texture coordinates from the quads, *u* swapped for odd entries | [oracle: spt-leaf-lods] |
| 1, 2 and 3 leaf maps with 0 quads up to one less than maps | each map with a quad uses it, each other (0, 1), (1, 1), (1, 0), (0, 0) | [oracle: spt-leaf-textures] [oracle: spt-fo3-leaf-textures] |
| 1, 2 and 3 leaf maps with one and two quads too many | the coordinates as without the extra quads; no error | [oracle: spt-leaf-textures] [oracle: spt-fo3-leaf-textures] |
| 0 to 3 quads for 3 leaf maps with the flip setting on | *v* negated from a quad, not without one | [oracle: spt-leaf-textures] [oracle: spt-fo3-leaf-textures] |
| 7000 cards with 7007 at and past the leaf group count, for 1, 2 and 3 groups | texture coordinates of 7011's map, corners of entry ⌊card / groups⌋ | [oracle: spt-leaf-textures] [oracle: spt-fo3-leaf-textures] |
| Such a card past the last map | error; the games' corners come from memory | [oracle: spt-leaf-textures] [oracle: spt-fo3-leaf-textures] |
| 9010 = 0 | merge share 0.1 | [oracle: spt-leaf-lods] |
| A leaf already taken as a partner | still pairs as the first of a later pair | [oracle: spt-leaf-lods] |
| A taken leaf right after *i* | *i* gets no partner, even with free leaves further on | [oracle: spt-leaf-lods] |
| Leaf wind weights and matrix indices of every LOD, with 5 matrices from 2 | bit-exact | [oracle: spt-leaf-wind] |
| The boxwood's draws after growth | branch keys, merges, then 3 draws between 0 and 10000 | [oracle: spt-growth-trace] |
| Branch, frond and leaf LOD choice at 65 LOD levels for 17 trees covering every shipped combination of 9002, 9003, 9004, 9011, without and with the billboard counted | LODs and alpha values bit-exact | [oracle: spt-lod-choice] |
| The same in Fallout 3 | bit-exact with every step rounded; in double, 290 of the 2210 cases have a leaf alpha one bit off | [oracle: spt-fo3-lod-choice] |
| 16014 present | the fade window shifts; absent counts as 0 | [oracle: spt-lod-choice] [oracle: spt-missing-blocks] |
| 9002 = 2 (3 shipped trees) | fades, with offset 0.5 | [oracle: spt-lod-choice] |
| 9002 = 3 | always LOD 0 | [decompiled] |
| A 7000 block (none shipped) | no leaves grown; its cards are the LODs; bit-exact arrays, also with static lighting | [oracle: spt-malformed] |
| 9003 = 0, 0.08, −0.1 and 1, with 9004 = 1.5, 0 and −1 and 16014 = 0, 0.5, 1, 2 and −0.5, at 23 LOD levels | LODs and alphas bit-exact | [oracle: spt-lod-fades] [oracle: spt-fo3-lod-fades] |
| LOD level at, below, between and above near and far, near = far, far below near | bit-exact | [oracle: spt-lod-level] [oracle: spt-fo3-lod-level] |
| A file with 20005 | self-shadow coordinates mapped into it, bit-exact | [oracle: spt-self-shadow-rectangle] |
| Some 370 changed copies of the made-up file that both games can grow | every array bit-exact but where the oracle marks it undefined | [oracle: spt-malformed] [oracle: spt-fo3-malformed] |
| Fronds switched on in shipped trees (10 variants: levels 1 and 2, blades and extrusion, randomness 13012 and big guides 13013) | guides per frond LOD and the branch geometry left bit-exact | [oracle: spt-fronds] |
| A frond level that is the leaf level (fo3/sycamore01) | no fronds | [decompiled] |
| Fronds, extruded and bladed (10 variants: 1 to 3 blades, 2 and 4 profile points, frond levels 1 and 2) | vertex arrays and every LOD's strip bit-exact | [oracle: spt-fronds] |
| Several blades on a guide | every blade's *v* measured on the first blade | [oracle: spt-fronds] |
| Bounding box and radius of every shipped tree | bit-exact | [oracle: spt-bounds] |
| Self-shadow coordinates of fo3/whiteoak01 (the only tree with 18000 axes) | bit-exact | [oracle: spt-self-shadow] |
| Branch wind weights and matrices of every shipped tree, with 5 matrices from 2 | bit-exact | [oracle: spt-branch-wind] |
| Leaf centres of every LOD of every shipped tree with chosen wind matrices on the CPU | bit-exact | [oracle: spt-leaf-cpu-wind] |
| Every shipped tree grown with its own seed | vertex and strip counts, bounds; bit-exact arrays by digest | [oracle: spt-branches] [oracle: spt-leaves] |
| Every shipped tree grown at 24 bits, by both games | counts, digests of branch positions and leaf centres, and the farthest a point moves from its place at 53 bits | [oracle: spt-main-thread-growth] [oracle: spt-fo3-main-thread-growth] |

## Open questions

- New Vegas's own code (*New Vegas*).
- The exact order of the x87's steps, which growth at 24 bits needs.
- How often a tree is grown on the main thread in play. Both games have the way to
  do it, but how often it's used depends on what is loaded when, which the code
  can't tell. No such tree turned up in either game: not when jumping to a place, flying
  through the world, loading a savegame or placing a tree from the console. [observed]
- A tree without 22000 gets the flag of the tree read before it, so the
  game's result depends on load order. A library should take it as off, as
  in a fresh process.
- Fallout 3's C library's pow, cos, sin, arccos and arctangent could flip a
  float on some file that isn't shipped; none did on the shipped files or on
  80 growths with other seeds.
- 8002, 8003, 8008 and 8009: neither the tree's own code nor the games
  read them (the games set every lighting method to dynamic and draw with
  their own lighting; spt-in-play.md). How the engines animate wind is in
  spt-in-play.md.
- The leaf group count: the games set it (both: 2 with three leaf maps or
  fewer, else 1; 3 by default); it changes the cards and the number of phase
  draws, no positions. A library that grows trees as the games do uses the
  games' rule; why they chose it isn't known.
- What the generator does after seeding from the clock beyond picking the
  seed: irrelevant for reproducible trees.
