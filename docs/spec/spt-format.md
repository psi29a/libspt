# The `.spt` file format

|  |  |
| -- | -- |
| Specification version | 2 |
| File version covered | `__IdvSpt_02_` |
| Games | Oblivion, Shivering Isles, Fallout 3, Fallout: New Vegas |

## Versions

| Version | Change |
| -- | -- |
| 1 | First version: the whole layout of `__IdvSpt_02_` files |
| 2 | *Values a file doesn't give* and *Files no game ships* are new. Changed: a 7000 block's count gives way to 9011; a repeated 1009, 1014 or 13008 replaces the first; a curve without points is an error; the third numbers of 4004 to 4006 start as 0; 20005 is the self-shadow rectangle; the sizes of 12002 and 12003 are certain |

A change to this document that changes what a reader must do gets a new
version and a row here. Another file version string gets its own section.

## Sources

Tags as in [README.md](README.md). In this document:

- **[decompiled]**: how the game's own reader reads the field.
- **[oracle: spt-blocks]**: the game's readers, run on all 149 `.spt` files the
  four games ship, start and stop where `tests/oracles/spt-blocks.tsv` says.
  Every file is consumed to its last byte, so every field size in a block
  those files use is confirmed.
- **[oracle: spt-tree-properties]**: the values the game reads from the tree
  properties, for the same 149 files.
- **[oracle: spt-malformed]**, **[oracle: spt-fo3-malformed]**: both games
  loading and growing a made-up file, changed in one way per case
  (*Inputs of the oracles* in [spt-growth.md](spt-growth.md)). Where this
  document names only the first, Fallout 3 does the same.
- **[oracle: spt-starting-values]**, **[oracle: spt-fo3-starting-values]**:
  what each number is when the file doesn't give it.
- **[file]**: seen in the files themselves.
- **[hypothesis]**: what a field means, where only earlier research suggests
  it. The layout of such a field is still confirmed; its meaning isn't.

## Encoding

- All numbers are little-endian. [decompiled] [oracle: spt-blocks]
- A **tag** is a 32-bit signed integer. [decompiled]
- An **int** is a 32-bit signed integer, a **float** a 32-bit IEEE float, a
  **byte** one byte. A **flag** is a byte where 0 means false and anything else
  true. A **vector** is three floats. [decompiled]
- A **string** is a 32-bit signed length followed by that many bytes, with no
  terminator. A length of zero or less is an empty string, with no bytes
  following. [decompiled]
- The file is a sequence of tags. A tag is followed by its value, by a nested
  sequence of tags, or by nothing. A nested sequence ends with an end tag; the
  tag tables below give each block's end tag. [decompiled]
- Reading past the end of the data is an error. [decompiled] The games
  themselves aren't that strict (*Files no game ships*).

## Overall structure

1. Tag 1000, then the version string. Anything other than tag 1000 first, or a
   version other than `__IdvSpt_02_`, means the file isn't one this section
   describes. [decompiled]
2. The **header**: a sequence of blocks 1002, 1004 and 1011, in any order,
   ended by tag 1001. Any other tag here is an error. [decompiled]
3. Optionally, if data remains and the next tag is 7000: the **leaf LOD
   block**. [decompiled]
4. The **blocks after the header**, read until the data ends. An unknown tag
   here stops reading without an error; what follows it is ignored.
   [decompiled]

The files the games ship have the blocks after the header in this order: 8000,
9000, 11000, 10000, 12000, 13000, 15000, 16000, 16013, 16014, 18000, 19000,
20000, 21000, 21001 and 22000. Only 10 of the 149 files have 12000, two end
after 20000, and none has a 7000 block. [oracle: spt-blocks]

Inside a block, fields may come in any order and may be missing, unless the
block's section says otherwise. A field given twice keeps the later value.
An unknown tag inside a block is an error. The game reads a block's first tag
as a field, so a block with no fields (its end tag straight after its opening
tag) is an error too. [decompiled] [oracle: spt-malformed]

The same holds for the entries inside blocks: a level, leaf map, frond
texture, leaf card or 9005 block without fields is an error, and so is a
header without blocks. [oracle: spt-malformed]

A block may come twice. The second changes the fields it gives and leaves the
others as the first set them. Lists are replaced as a whole: a second 1014,
1009 or 13008 drops the levels, leaf maps or frond textures of the first.
[oracle: spt-malformed]

## Header

### 1002: tree properties, ends with 1003

| Tag | Value | Meaning | Sources |
| -- | -- | -- | -- |
| 2000 | string | branch texture file name | [decompiled] [file] |
| 2001 | float | far LOD distance: where the lowest detail is reached (spt-growth.md, *Choosing LODs*) | [decompiled] [oracle: spt-tree-properties] [oracle: spt-lod-choice] |
| 2002 | byte | not used by the game | [decompiled] |
| 2003 | float | near LOD distance: up to where the highest detail is kept. In play the games replace 2001 and 2003 with their own settings (spt-growth.md, *What the games set before growth*) | [decompiled] [oracle: spt-tree-properties] [oracle: spt-lod-choice] |
| 2004 | int | not used by the game | [decompiled] |
| 2005 | int | random seed; see below | [decompiled] [oracle: spt-tree-properties] |
| 2006 | float | size: the tree's size is a uniform draw in 2006 ± 2007, and lengths and radii scale with it. In play the games multiply 2006 and 2007 by 10 first | [decompiled] [oracle: spt-tree-properties] [oracle: spt-growth-trace] [oracle: spt-in-play] |
| 2007 | float | size variance | [decompiled] [oracle: spt-tree-properties] [oracle: spt-growth-trace] |
| 1014 | level list | see *Levels* | [decompiled] [oracle: spt-blocks] |

The seed: 0 means the game picks a seed itself, 1 means the seed already in
use is kept, any other value is the seed. [decompiled] No shipped file uses 0
or 1. [oracle: spt-tree-properties] The picked seed comes from the clock, so
it can't be reproduced (spt-growth.md, *The tree's seed*). [decompiled]

### Levels

Tag 1014 is followed by an int, the number of levels, then that many level
entries, then tag 1015. Anything other than 1015 after the last level is an
error. A negative number of levels reads as none.
[oracle: spt-malformed] The first level is the trunk, the last one the leaves. [decompiled] [oracle: spt-blocks] [oracle: spt-growth-trace]

A level entry starts with tag 1016 and ends with 1017:

| Tag | Value | Meaning | Sources |
| -- | -- | -- | -- |
| 6000 | curve | disturbance: its spreads turn the branch at each cross-section | [decompiled] [oracle: spt-cross-sections] |
| 6001 | curve | gravity: how far the branch bends toward straight down | [decompiled] [oracle: spt-cross-sections] |
| 6002 | curve | flexibility: scales the wind weight along the wind level | [decompiled] [oracle: spt-cross-sections] |
| 6003 | curve | flexibility profile: 6002 along the branch | [decompiled] [oracle: spt-cross-sections] |
| 6004 | curve | length, times the size | [decompiled] [oracle: spt-cross-sections] |
| 6005 | curve | radius, times the size | [decompiled] [oracle: spt-cross-sections] |
| 6006 | curve | radius profile: the radius along the branch | [decompiled] [oracle: spt-cross-sections] |
| 6007 | curve | start angle from the parent, in degrees | [decompiled] [oracle: spt-cross-sections] |
| 6017 | curve | gravity profile: the bend along the branch | [decompiled] [oracle: spt-cross-sections] |
| 6008 | int | segments around the branch | [decompiled] [oracle: spt-branches] |
| 6009 | int | segments along the branch: 6009 + 1 cross-sections | [decompiled] [oracle: spt-cross-sections] |
| 6010 | float | first position of children along the branch, 0 to 1 | [decompiled] [oracle: spt-growth-trace] |
| 6011 | float | last position of children along the branch | [decompiled] [oracle: spt-growth-trace] |
| 6012 | float | children per length, divided by the size | [decompiled] [oracle: spt-growth-trace] |
| 6013 | float | texture tiling around the branch | [decompiled] [oracle: spt-branches] |
| 6014 | float | texture tiling along the branch | [decompiled] [oracle: spt-branches] |
| 6015 | flag | 6013 is absolute, not relative to the branch's radius | [decompiled] [oracle: spt-branches] |
| 6016 | flag | 6014 is absolute, not relative to the branch's length | [decompiled] [oracle: spt-branches] |

All sizes in this table are confirmed by [oracle: spt-blocks].

### Curves

A curve is stored as a string holding text. The text is a sequence of tokens
separated by white space (space, tab, carriage return, line feed, vertical tab,
form feed). [decompiled] [file]

1. The word `BezierSpline`. If the first token is anything else, the rest is
   ignored and the curve has no points. [decompiled]
2. Three numbers: minimum, maximum, variance. [decompiled]
3. The token `{`. If it's missing, the curve has no points. [decompiled]
4. An integer, the number of points. [decompiled]
5. For each point, five numbers: x, y, tangent x, tangent y, tangent length.
   [decompiled]

Numbers are read as C's `atof` and `atol` read them in the "C" locale: a token
reads as the longest number it starts with, or 0 if it doesn't start with one;
`atol` stops at the first character that isn't a digit, so `4.5` reads as 4.
Whatever follows the last point, normally `}`, is ignored. [decompiled]
A number too large for a float becomes infinity, one too small 0.
[oracle: spt-malformed]

**A curve without points is an error**, when it is read: an empty text,
another first word, a text that ends before the number of points, no `{`, or
a number of points of 0 or less. Oblivion stops and Fallout 3 crashes, in
every curve field. [oracle: spt-malformed] [oracle: spt-fo3-malformed]

A text that ends before all the points it promises: the numbers that aren't
there read as 0 when the text still ends with its `}`; without the `}` some
of them come from memory. A library reports an error for the second kind.
[oracle: spt-malformed]

How a curve is evaluated belongs to the growth specification.

### 1004: leaf data, ends with 1005

| Tag | Value | Meaning | Sources |
| -- | -- | -- | -- |
| 3000 | float | blossom start: leaves at *x* above it may be blossoms | [decompiled] [oracle: spt-leaves] |
| 3001 | int | 0: the blossom test uses the branch's own *x*, else the leaf's; also how many levels up the leaf's orientation looks | [decompiled] [oracle: spt-leaves] |
| 3002 | float | blossom share: a leaf past 3000 is a blossom when a draw between 0 and 1 is at most this | [decompiled] [oracle: spt-leaves] |
| 3003 | byte | not used by the game | [decompiled] |
| 3004 | float | not used by the game | [decompiled] |
| 3005 | float | not used by the game | [decompiled] |
| 3006 | byte | not used by the game | [decompiled] |
| 3007 | float | collision reach, as a share of the leaf's larger size | [decompiled] [oracle: spt-leaves] |
| 3008 | int | collision test: 0 none, 1 against the same branch's leaves, 2 against all leaves | [decompiled] [oracle: spt-leaves] |
| 3009 | flag | leaf shading by depth on | [decompiled] [oracle: spt-leaf-lods] |
| 3010 | float | leaf shading amount: the darkest shade is 1 − 3010 | [decompiled] [oracle: spt-leaf-lods] |
| 1009 | leaf map list | see below | [decompiled] |

**Leaf map list.** After tag 1009: a 4-byte value the game skips without
checking (the files have tag 1006 there), then an int, the number of maps.
Then for each map: a 4-byte value the game skips (tag 1007 in the files), then
the map's fields until tag 1008. After the last map, one more skipped 4-byte
value (tag 1010 in the files). [decompiled] [file] A negative number of maps
is an error. [oracle: spt-malformed]

| Tag | Value | Default | Meaning | Sources |
| -- | -- | -- | -- | -- |
| 4000 | flag | false | blossom | [decompiled] [oracle: spt-leaves] |
| 4001 | vector | 0.8, 0.8, 0.8 | colour, before shading (spt-growth.md, *Leaf placement*) | [decompiled] [oracle: spt-leaf-lods] |
| 4002 | float | 0.2 | colour variance (a draw between −4002 and 4002 added to 4001) and the weight of the outward direction in the leaf's normal | [decompiled] [oracle: spt-leaf-lods] |
| 4003 | string |  | texture file name | [decompiled] [file] |
| 4004 | vector | 0.5, 1, 0 | the card's origin, as shares of its width and height | [decompiled] [oracle: spt-leaf-lods] |
| 4005 | vector | 0.12, 0.12, 0 | size, as a share of the tree size 2006 | [decompiled] [oracle: spt-leaves] |
| 4006 | vector | 10, 10, 0 | the size in units, used only when 2006 is 0 or less; otherwise the scaled 4005 replaces it before growth | [decompiled] [oracle: spt-malformed] |
| 4007 | float |  | not used by the game | [decompiled] |

Defaults apply to a map that doesn't give the field.
[oracle: spt-starting-values]

### 1011: general wind, ends with 1012

| Tag | Value | Meaning | Sources |
| -- | -- | -- | -- |
| 5000 | vector | not used by the game | [decompiled] |
| 5001 | vector | not used by the game | [decompiled] |
| 5002 | vector | kept by the reader; no use found | [decompiled] |
| 5003 | vector | not used by the game | [decompiled] |
| 5004 | vector | wind settings *x* and *y* (spt-growth.md, *Wind settings*) | [decompiled] [oracle: spt-wind-strength] |
| 5005 | float | wind strength the tree starts with | [decompiled] [oracle: spt-wind-strength] |
| 5006 | byte | not used by the game | [decompiled] |

## 7000: leaf LOD

Not used by any shipped file. The facts come from the made-up file.

Tag 7000, then an int: the number of LOD levels. Then LOD levels until tag
7001\. More levels than the number is an error. A LOD level is tag 7002, then
cards until tag 7003. A card is tag 7004, then fields until tag 7005:
[decompiled] [oracle: spt-malformed]

| Tag | Value | When absent | Sources |
| -- | -- | -- | -- |
| 7006 | 8 bytes; the game keeps the first 4: the packed colour, handed out as it is | white (4 bytes 255) | [decompiled] [oracle: spt-malformed] |
| 7007 | byte: group | 0 | [decompiled] [oracle: spt-malformed] |
| 7008 | byte: shade; no effect on anything the tree hands out | not known | [decompiled] [oracle: spt-malformed] |
| 7010 | vector: normal | 0, 0, 0 | [decompiled] [oracle: spt-malformed] |
| 7011 | byte: map entry | 0 | [decompiled] [oracle: spt-malformed] |
| 7012 | byte, read as a value from 0 to 1, the byte divided by 255: wind weight | 0 | [decompiled] [oracle: spt-malformed] |
| 7013 | int: wind matrix input | 0 | [decompiled] [oracle: spt-malformed] |
| 7015 | vector: centre | 0, 0, 0 | [decompiled] [oracle: spt-malformed] |
| 7016 | float, not used by the game |  | [decompiled] |

Each card becomes one leaf of its LOD, with the values above. A 7000 block
turns off leaf growth: see *The 7000 block* in
[spt-growth.md](spt-growth.md). [decompiled] [oracle: spt-malformed]

**How many leaf LODs.** The block's number is the number of leaf LODs until a
9011 further on replaces it. Every shipped file gives 9011, so in practice
it decides: [oracle: spt-malformed] [oracle: spt-fo3-malformed]

- 9011 smaller than the block's LODs: only the first 9011 LODs are there.
- 9011 larger: Oblivion has empty LODs after the block's, Fallout 3 crashes.
  A library hands out empty LODs.
- Fewer LODs than the block's number promises, and no 9011: the rest are
  empty, in both games.

**Edges:** [oracle: spt-malformed] [oracle: spt-fo3-malformed]

- A negative number of LODs: both games ask for gigabytes of memory. A
  library reports an error.
- Number 0 without LODs: no leaves without 9011; with one, Oblivion's result
  depends on what is in memory and Fallout 3 crashes.
- A LOD without cards is an empty LOD.
- A map entry past the leaf maps: Oblivion stops; Fallout 3 crashes, or hands
  out what lies in memory. A library reports an error.
- The block is only read straight after the header. Inside the header it is
  an error. After any other block, or a second time, it is an unknown tag, so
  reading stops there without an error.

## Blocks after the header

Sizes in all tables of this part are confirmed by [oracle: spt-blocks], except
for 12004, which no shipped file uses.
What a field is when it's missing is in *Values a file doesn't give*.

### 8000: lighting, ends with 8001

A material is 13 floats: three colours of three floats each, a fourth colour
of three floats, and one more float. [decompiled] Which colour is which is a
\[hypothesis\]: diffuse, ambient, specular, emissive, shininess. The branch
material starts as 0.8, 0.2, 0, 0 and 0, OpenGL's own starting values for
those five in that order, which speaks for it. [oracle: spt-starting-values]

Growing a tree and building its geometry read only 8004 to 8007; with
the branch lighting switched on in a shipped tree (8002 = 1), branch
colours stay white. The others are for the engine. [decompiled]

| Tag | Value | Meaning | Sources |
| -- | -- | -- | -- |
| 8002 | int, used as a float | branch lighting style [hypothesis]; growth and geometry never read it | [decompiled] |
| 8003 | material | branch material [hypothesis]; growth and geometry never read it | [decompiled] |
| 8004 | int, used as a float | leaf lighting: 0 dynamic (normals handed out), otherwise static | [decompiled] [oracle: spt-leaf-lods] |
| 8005 | material | leaf material for static lighting: 3 to 5 scale the lights' specular colour, 9 to 11 are added per light | [decompiled] [oracle: spt-leaf-lighting] |
| 8006 | float | static leaf lighting: the darkest level | [decompiled] [oracle: spt-leaf-lods] |
| 8007 | int, used as a float | static leaf lighting: bit 1 by the engine's lights, bit 2 by the angle to the brightest | [decompiled] [oracle: spt-leaf-lods] |
| 8008 | int, used as a float | growth and geometry never read it | [decompiled] |
| 8009 | material | frond material [hypothesis]; growth and geometry never read it | [decompiled] |

### 9000: LOD, ends with 9001

| Tag | Value | Sources |
| -- | -- | -- |
| 9002 | int: LOD choice: 1 fade between two, 2 the same with fade offset 0.5, 3 always LOD 0, other one at a time | [decompiled] [oracle: spt-lod-choice] |
| 9003 | float: width of a leaf LOD fade, in LOD level | [decompiled] [oracle: spt-lod-choice] |
| 9004 | float: exponent of a leaf LOD fade | [decompiled] [oracle: spt-lod-choice] |
| 9009 | float: leaf cards grow by this share per leaf LOD | [decompiled] [oracle: spt-leaf-lods] |
| 9005 | sub-block, ends with 9006 | [decompiled] |

Running out of data inside this block is an error. [decompiled]

Inside 9005:

| Tag | Value | Sources |
| -- | -- | -- |
| 9007 | int: number of branch LODs | [decompiled] [oracle: spt-branch-lods] |
| 9008 | float: share of branch weight the last branch LOD keeps | [decompiled] [oracle: spt-branch-lods] |
| 9010 | float; 0 means 0.1: a pair of leaves merges when a draw between 0 and 1 is above it | [decompiled] [oracle: spt-leaf-lods] |
| 9011 | int: number of leaf LODs, also over a 7000 block's own number | [decompiled] [oracle: spt-leaf-lods] [oracle: spt-malformed] |
| 9012 | float: share of branch weight the first branch LOD keeps | [decompiled] [oracle: spt-branch-lods] |
| 9013 | float: randomness in which branches a LOD keeps | [decompiled] [oracle: spt-branch-lods] |
| 9014 | float: branches heavier than (1 − 9014) of the heaviest come first | [decompiled] [oracle: spt-branch-lods] |

See *Branch LOD* in [spt-growth.md](spt-growth.md).

### 10000: composite map, ends with 10001

The quads say where each texture lies on a combined texture. A quad list is an
int, the number of quads, then 8 floats per quad: four corners of two
coordinates. A count of zero or less has no quads. [decompiled]

| Tag | Value | Meaning | Sources |
| -- | -- | -- | -- |
| 10002 | quad list | leaf maps' texture coordinates, in the order of the leaf map list | [decompiled] [oracle: spt-leaf-lods] |
| 10003 | quad list | read only for the library's own billboard geometry, which neither game asks for; billboards [hypothesis]. Shipped files have 0 or 1 quad | [decompiled] [file] |
| 10004 | quad list | fronds [hypothesis]; empty in every shipped file | [decompiled] [file] |
| 10005 | string |  | [decompiled] |
| 10006 | flag |  | [decompiled] |
| 10007 | flag |  | [decompiled] |

The game negates every second number of 10003's quads (the second coordinate
of each corner) when its texture flip setting is on; Oblivion turns it on at
start (spt-in-play.md). [decompiled] Running out
of data inside this block is an error. [decompiled]

### 11000: wind, ends with 11001

| Tag | Value | Sources |
| -- | -- | -- |
| 11002 | int: wind level, the branch level that gets the full wind weight and its own wind matrix | [decompiled] [oracle: spt-leaf-wind] |

Any other tag is an error; so is running out of data. [decompiled]

### 12000: collision objects, ends with 12001

A sequence of objects. Each starts with its type's tag and has a position
(vector) and then its sizes: [decompiled]

| Tag | Object | After the position | Sources |
| -- | -- | -- | -- |
| 12002 | sphere | 1 float: radius | [decompiled] [oracle: spt-physics-shapes] |
| 12003 | capsule | 2 floats: radius, length upwards from the position | [decompiled] [oracle: spt-physics-shapes] |
| 12004 | box | 3 floats: the full sizes along *x*, *y* and *z* | [decompiled] [oracle: spt-physics-shapes] |

What the games build from them is in [spt-in-play.md](spt-in-play.md). Only
10 of the 149 shipped files have this block. [file] Running out of data
inside this block is an error. [decompiled]

### 13000: fronds, ends with 13001

| Tag | Value | Sources |
| -- | -- | -- |
| 13002 | int: frond level; branches on it and above are fronds | [decompiled] [oracle: spt-fronds] |
| 13003 | int: frond type, 0 blades, 1 extrusion | [decompiled] [oracle: spt-fronds] |
| 13004 | int: number of blades | [decompiled] [oracle: spt-fronds] |
| 13005 | curve: extrusion profile | [decompiled] [oracle: spt-fronds] |
| 13006 | int: points of half the extrusion profile | [decompiled] [oracle: spt-fronds] |
| 13007 | flag: fronds on | [decompiled] [oracle: spt-fronds] |
| 13008 | frond texture list, see below | [decompiled] |
| 13009 | int: number of frond LODs | [decompiled] [oracle: spt-fronds] |
| 13010 | float: share of frond weight the first frond LOD keeps | [decompiled] [oracle: spt-fronds] |
| 13011 | float: share of frond weight the last frond LOD keeps | [decompiled] [oracle: spt-fronds] |
| 13012 | float: randomness in which fronds a LOD keeps | [decompiled] [oracle: spt-fronds] |
| 13013 | float: fronds heavier than (1 − 13013) of the heaviest come first | [decompiled] [oracle: spt-fronds] |
| 14007 | int: fewest extrusion rows, less one | [decompiled] [oracle: spt-fronds] |
| 14008 | int: fewest extrusion columns: 2 · 14008 + 1 | [decompiled] [oracle: spt-fronds] |

**Frond texture list.** After 13008: an int, the number of textures. For
each: a 4-byte value the game skips (tag 14000 in the files), then fields
until tag 14001. [decompiled] [file]

| Tag | Value | Default | Meaning | Sources |
| -- | -- | -- | -- | -- |
| 14002 | string |  | texture file name | [decompiled] |
| 14003 | float | 0.5 | size, as a share of half the guide's length | [decompiled] [oracle: spt-fronds] |
| 14004 | float | 1 | a second size factor | [decompiled] [oracle: spt-fronds] |
| 14005 | float | 0 | lowest offset | [decompiled] [oracle: spt-fronds] |
| 14006 | float | 0 | highest offset | [decompiled] [oracle: spt-fronds] |

### 15000: texture controls, ends with 15001

Exactly one entry per level, in level order, then 15001. An entry is tag 15002
with a flag, then tag 15003 with a float. Any other tag, or a different number
of entries, is an error. [decompiled] 15002 turns on a random texture offset
along each branch of the level, and 15003 is the texture's twist around it
(*Vertices* in [spt-growth.md](spt-growth.md)). [decompiled]
[oracle: spt-branches]

### 16000: flares, ends with 16001

Exactly one entry per level, in level order, then 16001. An entry is these
tags in this order, each with its value; anything else is an error:
[decompiled]

| Tag | Value |
| -- | -- |
| 16002 | float |
| 16003 | int |
| 16004 to 16012 | float each |

16002 is the exponent that spaces a branch's cross-sections along it; see
*Growth: a branch* in [spt-growth.md](spt-growth.md). 16003 to 16012 shape
flares: 16003 their number, 16004 how evenly they are spread around, 16005
and 16006 their width in degrees and its variation, 16007 and 16012 how fast
they fade across and along the branch, 16008 and 16009 their amplitude and
its variation, 16010 and 16011 their length and its variation (*Flares* in
spt-growth.md). [decompiled] [oracle: spt-growth-trace] [oracle: spt-branches]

### Single values after the header

| Tag | Value | Sources |
| -- | -- | -- |
| 16013 | int: the seed of the flares' random numbers (spt-growth.md, *Flares*) | [decompiled] [oracle: spt-branches] |
| 16014 | float: offset of a leaf LOD fade; 0 when absent | [decompiled] [oracle: spt-lod-choice] |
| 21000 | float: scale of the engines' leaf rustle angle (spt-in-play.md, *Drawing leaves*); growth never reads it | [decompiled] [game] |
| 21001 | float: scale of the engines' leaf rock angle (spt-in-play.md); growth never reads it | [decompiled] [game] |
| 22000 | flag; the game keeps it as a setting for all trees. Off: branches other than the trunk get wind weight 0 (spt-growth.md, *Branch geometry*) | [decompiled] [oracle: spt-cross-sections] |

### 18000: shadow, ends with 18001

| Tag | Value | Sources |
| -- | -- | -- |
| 18002 | vector: self-shadow map *u* axis | [decompiled] [oracle: spt-self-shadow] |
| 18003 | vector: self-shadow map *v* axis | [decompiled] [oracle: spt-self-shadow] |
| 18004 | vector: not used for the coordinates [hypothesis: the light direction] | [decompiled] |
| 18005 | string: self-shadow texture file name | [file] |

### 19000: user data, ends with 19001

| Tag | Value | Sources |
| -- | -- | -- |
| 19002 | string: user data. Oblivion looks in it for `~CF` followed by a digit, which replaces its game setting `iCollFreq` for the tree's physics; every shipped file has an empty string | [decompiled] [file] |

The game reads no value for any other tag in this block. A reader that wants
to read every file the game reads does the same; no shipped file has another
tag here. Unlike the other blocks, an empty 19000 block isn't an error: the
end tag is skipped as an unknown field and the block then ends at the next
19001\. [decompiled] [oracle: spt-blocks]

### 20000: global composite map, ends with 20001

The game reads this block only after a 10000 block. Without one, it reads
nothing here, and the tags that follow end reading as unknown tags.
[decompiled]

| Tag | Value | Sources |
| -- | -- | -- |
| 20002 | string | [decompiled] |
| 20003 | flag; no effect on the self-shadow coordinates | [decompiled] [oracle: spt-self-shadow-rectangle] |
| 20004 | flag; likewise | [decompiled] [oracle: spt-self-shadow-rectangle] |
| 20005 | 8 floats, four corners of two coordinates: the rectangle the self-shadow coordinates are mapped into (*Self-shadow coordinates* in [spt-growth.md](spt-growth.md)). Without it they aren't mapped | [decompiled] [oracle: spt-self-shadow-rectangle] |

Running out of data inside this block is an error. [decompiled]

## Values a file doesn't give

Both games start a tree with these values, and a field that is missing keeps
its own. Loading and growing use them like values from the file.
[oracle: spt-starting-values] [oracle: spt-fo3-starting-values]

| Where | Starts as |
| -- | -- |
| 1002 | 2001 1100, 2003 100, 2005 1200, 2006 50, 2007 0 |
| A level | 6008 6, 6009 3, 6010 0.3, 6011 1, 6012 0.3, 6013 1, 6014 1, 6015 on, 6016 off |
| 1004 | 3000 0.75, 3001 1, 3002 0.8, 3007 0.5, 3008 2, 3009 on, 3010 1 |
| A leaf map | the table in *1004* |
| 1011 | 5002 (−22.5, 22.5, 1), 5004 (0.5, 0.5, 0), 5005 0.25 |
| 8000 | 8002, 8004, 8007 and 8008 0, 8006 0.5; 8003 as in *8000*; 8005 and 8009: 1 three times, 0.5 three times, then 0 |
| 9000 | 9002 1, 9003 0.07, 9004 0.7, 9009 0.5 |
| 9005 | 9007 6, 9008 0.5, 9010 0.3, 9011 4, 9012 1, 9013 0, 9014 0.05 |
| 10000 | no quads; 10006 and 10007 off |
| 11000 | 11002 1 |
| 13000 | 13002 1, 13003 1, 13004 2, 13006 4, 13007 off, 13009 4, 13010 1, 13011 0, 13012 0, 13013 0.05, 14007 2, 14008 1; 13005 below |
| A frond texture | the table in *13000* |
| 15000, each entry | 15002 off, 15003 0 |
| 16000, each entry | 16002 1, 16003 0 (no flares), 16004 1, 16005 30, 16006 10, 16007 1, 16008 0.5, 16009 0.25, 16010 0.3, 16011 0.1, 16012 1 |
| 16013, 16014 | 444, 0 |
| 18000 | 18002, 18003 and 18004 (0, 0, 0) |
| 21000, 21001 | 1, 1 |

Not in the table: the fields the game doesn't keep, 22000 (*Single values
after the header*) and the strings, which start empty.

**Curves** of a level have no starting curve. What growth does without them:
[oracle: spt-malformed] [oracle: spt-fo3-malformed]

- 6001, 6002, 6004, 6005, 6006 and 6007: every reading gives 0 and takes no
  draw from the generator.
- 6000, 6003 and 6017: both games crash when they grow a branch of that
  level. A library reports an error. The leaf level doesn't read them.

**The profile 13005** starts as the curve 0, 1, 0 (minimum, maximum,
variance) with three points: [oracle: spt-malformed]

| *x* | *y* | Tangent | Length |
| -- | -- | -- | -- |
| 0 | 0.00138887 | 0.337009, 0.941501 | 0.132767 |
| 0.493215 | 0.998903 | 1, 0.00102074 | 0.23702 |
| 1 | −6.24607 · 10⁻⁸ | 0.307222, −0.951638 | 0.126974 |

## Files no game ships

What the games do with files that a mod might bring. *Error* means the game's
own error, *stops* that Oblivion ends on a failed range check, *endless* that
growth never returns. For all of these a library reports an error, unless the
last column says otherwise. [oracle: spt-malformed] [oracle: spt-fo3-malformed]

| Case | Oblivion | Fallout 3 | Library |
| -- | -- | -- | -- |
| No 1002 or no 1014, but 15000 or 16000 with entries | error | error |  |
| 0, −1 or 1 levels, and no 15000 and 16000 entries for more | stops when grown | crashes when grown |  |
| 15000 or 16000 in a tree without levels, without entries | loads | loads | no error in reading |
| No 1004, no 1009 or 0 leaf maps | grows, without leaves | the same | the same |
| A single leaf map, and no quad for it, or as many | grows | the same | the same |
| A single leaf map with three quads in 10002 | grows, but crashes when the leaves are asked for | the same |  |
| A curve with a single point | see *Curves* in spt-growth.md | the same |  |
| 6008 = −1 | endless | endless |  |
| 6008 = 0 | rings of one vertex; the normals come from memory | the same | rings of one vertex, no strips |
| 6008 = 1 | rings of two vertices, no strips | the same | the same |
| 6009 ≤ 0 on a branch level | the branch isn't there, and neither are its children | the same | the same |
| 6009 = 0 on the leaf level | the shortest distance between leaves is infinite or the minimum: see *Children* in spt-growth.md | the same | the same |
| 6012 ≤ 0 | no children | the same | the same |
| 2005 = −1 | error when grown | a seed from the clock |  |
| 2006 ≤ 0 | grows; leaves use 4006 | the same | the same |
| 9007 = 0 | stops when grown | crashes when grown |  |
| 9007 = −1 | endless | endless |  |
| 9011 = 0 | grows, without leaf LODs | the same | the same |
| 9011 = −1 | runs out of memory | the same |  |
| 13002 ≤ 0 | the trunk is a frond too | the same | the same |
| 13003 other than 0 and 1 | error when grown | the same |  |
| 13004 = 0 | no fronds | the same | the same |
| 13004, 13006 or 13009 = −1 | endless | endless |  |
| 13006 = 0 | no frond vertices | the same | the same |
| 13009 = 0 | stops when grown | crashes when grown |  |
| 13008 with a count of 0 or less, fronds on | stops when grown | grows | grows |
| 14007 ≤ 0 | runs out of memory | the same |  |
| 14008 = −1 | grows | endless |  |

The frond rows only hold with fronds on (13007); with fronds off the values
aren't used.

**A file that ends early.** Oblivion stops, whatever is missing. Fallout 3
gives its error, except that it doesn't check bytes and strings: it reads on
into whatever is in memory behind the file. Both games accept a file whose
last int or float is cut short, and take the missing bytes from memory. A
library reports an error for all of them.
[oracle: spt-malformed] [oracle: spt-fo3-malformed]

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| Every shipped file | each block starts and ends where the oracle says; the whole file is consumed | [oracle: spt-blocks] |
| Tree properties of every shipped file | the values in the oracle, bit for bit | [oracle: spt-tree-properties] |
| First tag not 1000 | error: not an `.spt` file | [decompiled] |
| Version other than `__IdvSpt_02_` | error | [decompiled] |
| Unknown tag in the header | error | [decompiled] |
| Unknown tag after the header | reading stops without an error; the tree is what was read so far | [decompiled] |
| Unknown tag inside a block | error | [decompiled] |
| A block, level, leaf map, leaf card or frond texture with no fields (end tag right after the opening tag) | error, except 19000 | [oracle: spt-malformed] |
| Empty 19000 block | not an error; reading continues to the next 19001 | [decompiled] |
| Data ends inside a block | error | [decompiled] |
| Data ends right after the header | a valid tree with no blocks after the header | [decompiled] |
| String length 0 or negative | empty string, no bytes consumed | [decompiled] |
| String length past the end of the data | error | [decompiled] |
| Seed 0, 1, other | pick, keep, use (see spt-growth.md) | [decompiled] |
| Level count 0 or negative | no levels; 1015 must follow | [oracle: spt-malformed] |
| Tag after the last level not 1015 | error | [decompiled] |
| 15000 or 16000 with fewer or more entries than levels | error | [decompiled] |
| 16000 entry tags out of order | error | [decompiled] |
| Fields 1006, 1007, 1010 holding another number | skipped all the same | [decompiled] |
| Leaf map without 4001 to 4006 | the defaults | [oracle: spt-malformed] |
| Frond texture without 14003 to 14006 | the defaults | [oracle: spt-malformed] |
| 9010 = 0 | read as 0.1 | [decompiled] |
| 10003 quads with the flip setting on and off | every second number negated when on | [decompiled] |
| Quad count 0 or negative | no quads | [decompiled] |
| 20000 without a 10000 block before it | not read; reading stops at it | [decompiled] |
| 12000 with sphere, capsule and box | 1, 2 and 3 sizes after the position | [oracle: spt-physics-shapes] |
| A 7000 block with one and two LODs, with and without 9011 | one leaf per card, bit-exact arrays | [oracle: spt-malformed] [oracle: spt-fo3-malformed] |
| A 7000 block with more LODs than its number, a card without fields, or inside the header | error | [oracle: spt-malformed] |
| A 7000 block with number 2 and one LOD | the second LOD is empty | [oracle: spt-malformed] |
| Each number left out of the made-up file, one at a time | the starting value; bit-exact growth | [oracle: spt-malformed] [oracle: spt-starting-values] |
| Each field and block given twice | the later value; a list replaced | [oracle: spt-malformed] |
| Curves cut short, without points, with words or huge numbers | as *Curves* says | [oracle: spt-malformed] |
| 22000 in one file | the setting applies to all trees read afterwards | [decompiled] [oracle: spt-missing-blocks] |
| No 16013 block | seed 444 | [oracle: spt-missing-blocks] |
| No 11000 block | wind level 1 | [oracle: spt-missing-blocks] |
| No 16014 block | fade offset 0 | [oracle: spt-missing-blocks] |
| 2006 followed by 2007 | two separate floats, not one vector | [oracle: spt-tree-properties] |

## Open questions

- What the fields mean where the tables say nothing or [hypothesis]. The
  ones growth and geometry use are settled by the growth specification, and
  spt-in-play.md settles what the engines use. 10003 and 10004 only feed
  geometry the games never ask for; the collision objects (12000) and the
  materials 8003 and 8009 are read and then used by neither growth nor the
  games' drawing that was read.
- The 8-byte value of 7006: whether it is one 64-bit number or two 32-bit
  ones. It doesn't change what a reader keeps: the low half of a
  little-endian 64-bit number and the first of two 32-bit numbers are the
  same 4 bytes. [decompiled]
