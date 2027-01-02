# The `.spt` file format

|  |  |
| -- | -- |
| Specification version | 6 |
| File version covered | `__IdvSpt_02_` |
| Games | Oblivion, Shivering Isles, Fallout 3, Fallout: New Vegas |

## Versions

| Version | Change |
| -- | -- |
| 1 | First version: the whole layout of `__IdvSpt_02_` files |
| 2 | *Values a file doesn't give* and *Files no game ships* are new. Changed: a 7000 block's count gives way to 9011; a repeated 1009, 1014 or 13008 replaces the first; a curve without points is an error; the third numbers of 4004 to 4006 start as 0; 20005 is the self-shadow rectangle; the sizes of 12002 and 12003 are certain |
| 3 | Every field has a meaning, or is said to be unused. Changed: only 8004 = 1 is static leaf lighting, any other number is dynamic; 7008 counts in static light and starts as 0; 10004 changes the fronds' texture coordinates; 10005 to 10007 are the same three values as 20002 to 20004 |
| 4 | Changed: more quads in 10002 than leaf maps are ignored, not an error; fewer are used by the maps that have one |
| 5 | *10003*: where the library's own billboards stand, how they fade and which views they show; Fallout 3 turns the texture flip setting on as Oblivion does |
| 6 | *Files no game ships*, for the running Oblivion: with 14008 = −1 growth is endless, and with 13006 = 1 the game stops |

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
- **[oracle: spt-field-effects]**, **[oracle: spt-fo3-field-effects]**: the
  made-up file with one field changed at a time, fronds on, with leaf lighting
  dynamic and static: which of the library's outputs change, also those the
  games never ask for. "No effect" in the tables means that none did.
- **[oracle: spt-library-billboards]**,
  **[oracle: spt-fo3-library-billboards]**: the library's own billboards for
  chosen 10003, 20003 and 20004.
- **[oracle: spt-camera-billboards]**, **[oracle: spt-fo3-camera-billboards]**:
  the same billboards for eight made-up trees, with the camera turned around
  them through the library's own function.
- **[oracle: spt-card-shades]**, **[oracle: spt-fo3-card-shades]**: 7008 in
  static light.
- **[oracle: spt-frond-quads]**, **[oracle: spt-fo3-frond-quads]**: fronds with
  two textures and 0, 1 and 2 quads in 10004.
- **[docs: spttools]**: the list of fields in the `FORMAT` file of
  [spttools](https://github.com/anahuj/spttools) (2008), whose author matched
  them to the controls of the SpeedTreeCAD editor.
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
| 2002 | byte | no effect; the library drops it. 0 in every shipped file | [decompiled] [file] [oracle: spt-field-effects] |
| 2003 | float | near LOD distance: up to where the highest detail is kept. In play the games replace 2001 and 2003 with their own settings (spt-growth.md, *What the games set before growth*) | [decompiled] [oracle: spt-tree-properties] [oracle: spt-lod-choice] |
| 2004 | int | no effect; dropped. In no shipped file | [decompiled] [file] [oracle: spt-field-effects] |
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
| 3003 | byte | no effect; see below | [decompiled] [oracle: spt-field-effects] |
| 3004 | float | no effect; see below | [decompiled] [oracle: spt-field-effects] |
| 3005 | float | no effect; see below | [decompiled] [oracle: spt-field-effects] |
| 3006 | byte | no effect; see below | [decompiled] [oracle: spt-field-effects] |
| 3007 | float | collision reach, as a share of the leaf's larger size | [decompiled] [oracle: spt-leaves] |
| 3008 | int | collision test: 0 none, 1 against the same branch's leaves, 2 against all leaves | [decompiled] [oracle: spt-leaves] |
| 3009 | flag | leaf shading by depth on | [decompiled] [oracle: spt-leaf-lods] |
| 3010 | float | leaf shading amount: the darkest shade is 1 − 3010 | [decompiled] [oracle: spt-leaf-lods] |
| 1009 | leaf map list | see below | [decompiled] |

3003 to 3006 are dropped by the library. The shipped files hold only two sets
of them: 0, −1, −1, 0 in 138 files, and 1, 0.8, 0.3, 1 in 11 files, all
shrubs of Oblivion and Shivering Isles. The same 11 have other values in 5000 and 5003. [file] What
the editor used them for isn't known.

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
| 4007 | float |  | the card's height divided by its width: the same as the *y* of 4005 over its *x*. No effect; dropped | [decompiled] [file] [oracle: spt-field-effects] |

Defaults apply to a map that doesn't give the field. 4007 agrees with 4005 to
within 1% in every leaf map that has one; one file has none. [file]
[oracle: spt-starting-values]

### 1011: general wind, ends with 1012

| Tag | Value | Meaning | Sources |
| -- | -- | -- | -- |
| 5000 | vector | no effect; dropped. (1, 0, 0) in the 11 files named under 3003, else 0 | [decompiled] [file] [oracle: spt-field-effects] |
| 5001 | vector | no effect; dropped. Always 0 | [decompiled] [file] [oracle: spt-field-effects] |
| 5002 | vector | kept, but no effect; see below | [decompiled] [file] [oracle: spt-field-effects] |
| 5003 | vector | no effect; dropped. (0.5, 0.5, 0) in the same 11 files, else 0 | [decompiled] [file] [oracle: spt-field-effects] |
| 5004 | vector | wind settings *x* and *y* (spt-growth.md, *Wind settings*) | [decompiled] [oracle: spt-wind-strength] |
| 5005 | float | wind strength the tree starts with | [decompiled] [oracle: spt-wind-strength] |
| 5006 | byte | no effect; dropped. Always 1 | [decompiled] [file] [oracle: spt-field-effects] |

5002 has the form of the two rates that the library works out from 5004 and
5005 (*Wind settings* in spt-growth.md): with *s* = 5005 it is (−180 · *a* ·
*s*, 180 · *a* · *s*, 8 · *b* · *s*) in every shipped file, 0 when *s* is 0.
But *a* and *b* are 0.75 and 0.4, 0.75 and 0.5, or 0.5 and 0.5, not the
file's own 5004. [file] It looks like a value of an older editor that newer
ones no longer update [hypothesis].

## 7000: leaf LOD

Not used by any shipped file. The facts come from the made-up file.

Tag 7000, then an int: the number of LOD levels. Then LOD levels until tag
7001\. More levels than the number is an error. A LOD level is tag 7002, then
cards until tag 7003. A card is tag 7004, then fields until tag 7005:
[decompiled] [oracle: spt-malformed]

| Tag | Value | When absent | Sources |
| -- | -- | -- | -- |
| 7006 | 8 bytes; the game keeps the first 4: the packed colour, handed out as it is with dynamic leaf lighting | white (4 bytes 255) | [decompiled] [oracle: spt-malformed] |
| 7007 | byte: group | 0 | [decompiled] [oracle: spt-malformed] |
| 7008 | byte: shade. Used only in static leaf lighting with bit 2 of 8007, where the leaf's colour is packed with it (*Static lighting* in spt-growth.md); 7006 is handed out without it otherwise | 0, so black in that light | [decompiled] [oracle: spt-card-shades] [oracle: spt-field-effects] |
| 7010 | vector: normal | 0, 0, 0 | [decompiled] [oracle: spt-malformed] |
| 7011 | byte: map entry | 0 | [decompiled] [oracle: spt-malformed] |
| 7012 | byte, read as a value from 0 to 1, the byte divided by 255: wind weight | 0 | [decompiled] [oracle: spt-malformed] |
| 7013 | int: wind matrix input | 0 | [decompiled] [oracle: spt-malformed] |
| 7015 | vector: centre | 0, 0, 0 | [decompiled] [oracle: spt-malformed] |
| 7016 | float; no effect, dropped |  | [decompiled] [oracle: spt-field-effects] |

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
- A group (7007) at or past the number of leaf groups: not an error, but it
  moves the card's corners to a later entry, of the same leaf map, a later one
  or none (*The 7000 block* in [spt-growth.md](spt-growth.md)). [oracle: spt-leaf-textures]
  [oracle: spt-fo3-leaf-textures]
- The block is only read straight after the header. Inside the header it is
  an error. After any other block, or a second time, it is an unknown tag, so
  reading stops there without an error.

## Blocks after the header

Sizes in all tables of this part are confirmed by [oracle: spt-blocks], except
for 12004, which no shipped file uses.
What a field is when it's missing is in *Values a file doesn't give*.

### 8000: lighting, ends with 8001

A material is 13 floats: the diffuse, ambient, specular and emissive colour,
three floats each, then the shininess. [decompiled] [docs: spttools] The
branch material starts as 0.8, 0.2, 0, 0 and 0, OpenGL's own starting values
for those five in that order, and no shininess in the shipped files is above
128, OpenGL's largest. [oracle: spt-starting-values] [file]

Only 8004 to 8007 change anything the library hands out. The two other
lighting styles and materials are kept, but nothing the library hands out
changes with them. In play the games set all three styles to 0
(spt-growth.md, *What the games set before growth*), so static lighting never
shows. [decompiled] [oracle: spt-field-effects]
[oracle: spt-fo3-field-effects]

A lighting style is 0 for dynamic, where the engine lights the tree by its
normals, and 1 for static, where the colours already hold the light. Any other
number is dynamic too. Only the leaves
have static colours in this version of the library; a branch or frond with
style 1 has the same colours and normals as with 0.
[docs: spttools] [oracle: spt-field-effects]

| Tag | Value | Meaning | Sources |
| -- | -- | -- | -- |
| 8002 | int | branch lighting style; no effect. 0 in every shipped file | [decompiled] [file] [docs: spttools] [oracle: spt-field-effects] |
| 8003 | material | branch material; no effect | [decompiled] [docs: spttools] [oracle: spt-field-effects] |
| 8004 | int | leaf lighting style. With 1 the leaves have no normals, and colours by 8005 to 8007 | [decompiled] [docs: spttools] [oracle: spt-leaf-lods] [oracle: spt-field-effects] |
| 8005 | material | leaf material, for static lighting. Used are floats 3 to 5 (ambient), which scale each light's second colour, and 9 to 11 (emissive), added once per light; counted from 0 | [decompiled] [docs: spttools] [oracle: spt-leaf-lighting] |
| 8006 | float | static leaf lighting: the darkest level | [decompiled] [oracle: spt-leaf-lods] |
| 8007 | int | static leaf lighting: bit 1 by the engine's lights, bit 2 by the angle to the brightest | [decompiled] [oracle: spt-leaf-lods] |
| 8008 | int | frond lighting style; no effect. 1 in two shipped files, 0 in the others | [decompiled] [file] [docs: spttools] [oracle: spt-field-effects] |
| 8009 | material | frond material; no effect | [decompiled] [docs: spttools] [oracle: spt-field-effects] |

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
| 10002 | quad list | leaf maps' texture coordinates, in the order of the leaf map list; there may be fewer or more quads than maps, see *What the games hand out* in [spt-growth.md](spt-growth.md) | [decompiled] [oracle: spt-leaf-lods] |
| 10003 | quad list | the library's own billboards; see below. Shipped files have 0 or 1 quad | [decompiled] [docs: spttools] [file] [oracle: spt-library-billboards] |
| 10004 | quad list | frond textures' places, in the order of the frond texture list; see below. Empty in every shipped file | [decompiled] [docs: spttools] [file] [oracle: spt-frond-quads] |
| 10005 | string | same as 20002; in no shipped file | [decompiled] [file] [oracle: spt-field-effects] |
| 10006 | flag | same as 20003; in no shipped file | [decompiled] [file] [oracle: spt-field-effects] |
| 10007 | flag | same as 20004; in no shipped file | [decompiled] [file] [oracle: spt-field-effects] |

A 20000 block comes later and replaces what 10005 to 10007 set.
[oracle: spt-field-effects]

**10004.** A frond's texture coordinates (*u*, *v*) (spt-growth.md) become
(*k₂* + *u* · (*k₀* − *k₂*), *k₅* + *v* · (*k₁* − *k₅*)), with *k₀* to *k₇*
the quad of the frond's texture; Oblivion rounds once at the end, Fallout 3
after every step. A texture without a quad keeps its own. With
the texture flip setting on, the second coordinate is negated at the end, as
it is without a quad. [decompiled] [oracle: spt-frond-quads]
[oracle: spt-fo3-frond-quads]

**10003.** The library can draw a tree far away as billboards of its own.
Neither game asks for them, so a reader for these games needs none of this:
[decompiled] [oracle: spt-library-billboards]
[oracle: spt-fo3-library-billboards]

- The billboard that faces the camera takes the first quad, or no texture
  coordinates when there are none.
- With 20003 on, there is also a flat one, for a view from above. It takes the
  last quad; with no quads the library reads outside the list.
- With 20004 on, the billboard would show the tree from several sides: the
  first quads are the views, and the camera's horizontal direction picks two
  neighbours to blend. The library keeps the number of views apart from the
  file, starts it at 0, and nothing in either game sets it. So 20004 has no
  effect; the oracles' rows with views were made by setting that number. The
  library doesn't compare it with the number of quads either: a view without a
  quad is read outside the list.

The rest of this section says where these billboards stand and how visible
they are. *d* is the direction the library is given with the camera, the
opposite of the way the camera looks (so *d_z* is positive for a camera
above). Both games pass a unit vector. The box and the radius *D* are those of
spt-growth.md, *Bounds*; note that *D* is twice the box's reach. 84 is
the games' alpha-test setting; an alpha of 84 shows a billboard in full and
255 hides it. *G* = rounded(180 / π). Oblivion computes in double and rounds
where "rounded" is written; Fallout 3 rounds every step, except inside the
C library's functions. All of it is [decompiled] [oracle: spt-camera-billboards]
[oracle: spt-fo3-camera-billboards].

*Whether they are drawn.* Take the fade of spt-growth.md (*Choosing LODs*)
over 9011 + 1 LODs at the tree's LOD level, whatever 9002 says (9002 = 2 still
means offset 0.5). When the last LOD, number 9011, is among those chosen, its
alpha is *A*; otherwise no billboard is drawn, the flat one included. Nor is
any drawn when the engine doesn't count its billboard as a LOD [decompiled].

*The billboard facing the camera* turns about the vertical axis only: with
*θ* = rounded(rounded(rounded(atan2(*d_y*, *d_x*)) · *G*) / *G*),
*c* = rounded(cos *θ*) and *s* = rounded(sin *θ*), its corners are, in order,

| Corner | *x* | *y* | *z* |
| -- | -- | -- | -- |
| 1 | rounded(*D* · (−*s* / 2)) | rounded(*D* · (*c* / 2)) | max *z* of the box |
| 2 | rounded(*D* · (*s* / 2)) | rounded(*D* · (−*c* / 2)) | max *z* of the box |
| 3 | as corner 2 | as corner 2 | 0 |
| 4 | as corner 1 | as corner 1 | 0 |

So it is *D* wide, centred on the trunk's axis, and stands on *z* = 0 even
when the box goes below. Seen from the camera, corner 1 is the top right. A
product that is 0 is +0, never −0. atan2 is the C library's, with its signed
zeros: straight up or down, *d_x* = +0 gives *θ* = ±0, the billboard of
*d* = (1, 0, 0), and *d_x* = −0 gives *θ* = ±π, that of (−1, 0, 0).

*The flat billboard* has the corners (max *x*, max *y*), (min *x*, max *y*),
(min *x*, min *y*) and (max *x*, min *y*) of the box, all at *z* =
rounded((min *z* + max *z*) · 0.5). It is drawn whenever *A* exists, but its
alpha follows only from how steeply the camera looks down: with *e* =
rounded(rounded(asin(*d_z*)) · *G*) and *t* = rounded(1 − (*e* − 30) / 30)
clamped to 0…1, it is rounded(*t* · (255 − 84) + 84). That is 255 up to 30°
above the horizon and from below, and 84 from 60° on. The billboard facing the
camera doesn't fade in return. When |*d_z*| is above 1, even by the last bit
of a badly rounded unit vector, asin and so the alpha aren't numbers.

*The views*, for *n* > 0 of them:

1. How far the tree itself has faded: *q* = rounded((*A* − 84) / (255 − 84)).
2. The camera's azimuth in degrees, seen the way it looks: *α* =
   rounded(rounded(atan2(−*d_y*, −*d_x*)) · *G*), plus 360, rounded, when
   below 0. Negating a zero changes its sign, which matters to atan2.
3. *w* = rounded(0.5 / *n*), and *x* = rounded(*w* + rounded(*α* / 360) ·
   (rounded(1 − *w*) − *w*)).
4. The fade of spt-growth.md over *n* LODs, with *x* as the LOD level, *w* in
   the place of 9003, and the tree's own offset and 9004. LOD *i* means view
   *n* − 1 − *i*, counting the quads from 0. When the fade chooses only one,
   the second view is view 0 with alpha 255, so it is there but not seen.
5. Each of the two billboards has the corners above, its view's quad, and
   alpha rounded(*q* · (255 − *a*) + *a*), with *a* its alpha in the fade.

With one view, that is view 0 from every side. With more, views are
360° / (*n* − 1) apart, not 360° / *n*: at the azimuth
360° · *v* / (*n* − 1) view *v* is the middle of its range, and the first and
last views both look along +*x*. Between two such azimuths both are drawn.

The caller can ask otherwise. For the nearest view only, there is one
billboard: the view with the smaller *a*, the second of the two on a tie (the
lower number), with alpha rounded((255 − 84) · *q* + 84). For one billboard
without views, it takes the first quad and alpha *A*, as with *n* = 0.

*Before the first camera*, the corners are those of *d* = (1, 0, 0) and the
flat billboard's alpha is 84. That is the state in the rows of
[oracle: spt-library-billboards], where only the views were given a direction.
A camera whose position and direction both equal the last one's changes
nothing; −0 equals 0 there. [decompiled] [oracle: spt-library-billboards]
[oracle: spt-fo3-library-billboards]

Both games negate every second number of 10003's quads (the second coordinate
of each corner) while they read the file, when the library's texture flip
setting is on. [decompiled] [oracle: spt-library-billboards]
[oracle: spt-fo3-library-billboards] The library starts with it off; both
games turn it on once, when they set up their trees, before the first is
loaded, and never off again (spt-in-play.md). [decompiled] Running out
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
| 21000 | float: scale of the engines' leaf rustle angle (spt-in-play.md, *Drawing leaves*); growth never reads it. The editor names 21000 and 21001 the other way round, rock and rustle | [decompiled] [game] [docs: spttools] |
| 21001 | float: scale of the engines' leaf rock angle (spt-in-play.md); growth never reads it | [decompiled] [game] |
| 22000 | flag; the game keeps it as a setting for all trees. Off: branches other than the trunk get wind weight 0 (spt-growth.md, *Branch geometry*) | [decompiled] [oracle: spt-cross-sections] |

### 18000: shadow, ends with 18001

| Tag | Value | Sources |
| -- | -- | -- |
| 18002 | vector: self-shadow map *u* axis | [decompiled] [oracle: spt-self-shadow] |
| 18003 | vector: self-shadow map *v* axis | [decompiled] [oracle: spt-self-shadow] |
| 18004 | vector: no effect. In the one shipped file with a shadow it is 18002 × 18003, so the direction the map looks along; 0 in all others | [decompiled] [file] [oracle: spt-field-effects] |
| 18005 | string: self-shadow texture file name | [file] [docs: spttools] [oracle: spt-field-effects] |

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
| 20002 | string: composite texture file name; not empty in 24 files | [decompiled] [file] [docs: spttools] [oracle: spt-field-effects] |
| 20003 | flag: the library's billboards have a flat one (*10003*); no effect on the self-shadow coordinates | [decompiled] [oracle: spt-self-shadow-rectangle] [oracle: spt-library-billboards] |
| 20004 | flag: the billboard has views from several sides (*10003*); no effect | [decompiled] [oracle: spt-self-shadow-rectangle] [oracle: spt-library-billboards] |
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
last column says otherwise. [oracle: spt-malformed] [oracle: spt-fo3-malformed] For the quads in 10002 also
[oracle: spt-leaf-textures] [oracle: spt-fo3-leaf-textures]

| Case | Oblivion | Fallout 3 | Library |
| -- | -- | -- | -- |
| No 1002 or no 1014, but 15000 or 16000 with entries | error | error |  |
| 0, −1 or 1 levels, and no 15000 and 16000 entries for more | stops when grown | crashes when grown |  |
| 15000 or 16000 in a tree without levels, without entries | loads | loads | no error in reading |
| No 1004, no 1009 or 0 leaf maps | grows, without leaves | the same | the same |
| Fewer quads in 10002 than leaf maps, or none | grows; the maps without a quad get the whole texture | the same | the same |
| More quads in 10002 than leaf maps | grows; the extra quads are written past the end of an array, which can crash the game when the leaves are asked for | the same | ignores the extra quads |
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
| 13006 = 1, extrusions | stops when grown | grows |  |
| 14008 = −1, extrusions | endless | endless |  |

The frond rows only hold with fronds on (13007); with fronds off the values
aren't used. The rows for 13006 = 1 and 14008 = −1 are Oblivion's on a
processor with SSE2, where the game truncates a number that doesn't fit an
integer in another way. [oracle: spt-malformed-sse2] Without SSE2 both grow,
and that is what [oracle: spt-malformed] has. All its other rows are the
same. [observed]

**A file that ends early.** Oblivion stops, whatever is missing. Fallout 3
gives its error, except that it doesn't check bytes and strings: it reads on
into whatever is in memory behind the file. Both games accept a file whose
last int or float is cut short, and take the missing bytes from memory. A
library reports an error for all of them.
[oracle: spt-malformed] [oracle: spt-fo3-malformed]

## Inputs of the oracles

The tables this document adds to those of spt-growth.md all start from the
made-up file (`spt-made-up-file`, grown as spt-growth.md says under *Inputs of
the oracles*):

- `field-effects`: `edits` holds the changes to the file, written as in
  `spt-malformed`, `changed` the outputs that differ from the last `base` row
  above. The two lights of `spt-leaf-lighting` are on.
- `card-shades`: the file with the two-LOD 7000 block that `spt-malformed`
  has, 9011 = 2, 8004 = 1, 8006 = 1 and 8007 = 2. 7008 is that of the first
  card, whose colour, 4 bytes, is `first_card_colour`. `junk` is what the
  memory held before.
- `frond-quads`: 13007 = 1, the frond texture given twice (count 2), and the
  first 0, 1 or 2 of these quads in 10004: (0.75, 0.875, 0.25, 0.8125, 0.3125,
  0.125, 0.6875, 0.0625) and the same with 1 added to each number. `texcoords`
  holds the first frond LOD's coordinates, pairs of floats.
- `library-billboards`: number *c* (from 1) of quad *q* (from 1) in 10003 is
  *q* + *c* / 16. The tree is at its farthest, with the billboard counted as
  a LOD. Floats are written as their bits, quads as numbers.
- `camera-billboards`: every input of the rules is a column, so the file isn't
  needed: the box, *D* (`diameter`), 9011, 9002, 9003, 9004 and 16014, the LOD
  level, *d*, and the number of views. There are 16 quads, 20003 and 20004 are
  on, and the billboard counts as a LOD. `ask_for` is `blend` for the two views,
  `nearest` for the nearest only, `one` for the billboard without views. Views
  are numbered from 0; an empty cell means not drawn. The flat billboard's quad
  is always the last. Floats are written as their bits; ffc00000 is not a
  number. Each row has a new camera position.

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
| 8004 = 0, 1, 2 and −1 | static with 1 only | [oracle: spt-field-effects] [oracle: spt-fo3-field-effects] |
| Each field said to have no effect, with another value | the same tree, bit for bit | [oracle: spt-field-effects] [oracle: spt-fo3-field-effects] |
| A 7000 card without 7008, and with 0, 90, 200 and 255, in static light | the colour packed with shade 0 when absent | [oracle: spt-card-shades] [oracle: spt-fo3-card-shades] |
| Two frond textures with 0, 1 and 2 quads in 10004, flip on and off | the frond's texture coordinates | [oracle: spt-frond-quads] [oracle: spt-fo3-frond-quads] |
| 9010 = 0 | read as 0.1 | [decompiled] |
| 10003 quads with the flip setting on and off | every second number negated when on | [decompiled] |
| The library's billboards for 536 cameras in each game | corners, views and alphas, bit for bit | [oracle: spt-camera-billboards] [oracle: spt-fo3-camera-billboards] |
| *d* = (±0, ±0, ±1), and the zero vector | the sign of the zero in *d_x* turns the billboard round | [oracle: spt-camera-billboards] [oracle: spt-fo3-camera-billboards] |
| *d* along each axis with 1, 4 and 5 views, and the nearest of 4 | one view, a blend, or a tie | [oracle: spt-camera-billboards] [oracle: spt-fo3-camera-billboards] |
| *d_z* one bit above 1 or below −1 | the flat alpha is not a number; the rest is as usual | [oracle: spt-camera-billboards] [oracle: spt-fo3-camera-billboards] |
| Quad count 0 or negative | no quads | [decompiled] |
| More quads in 10002 than leaf maps | no error; the extra ones change nothing | [oracle: spt-leaf-textures] [oracle: spt-fo3-leaf-textures] |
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

- What the editor used 2002, 2004, 3003 to 3006, 5000, 5001, 5003, 5006 and
  7016 for. The library reads and drops them, so the games can't tell, and
  public documentation doesn't name them.
- The 8-byte value of 7006: whether it is one 64-bit number or two 32-bit
  ones. It doesn't change what a reader keeps: the low half of a
  little-endian 64-bit number and the first of two 32-bit numbers are the
  same 4 bytes. [decompiled]
- Which corner of the library's own billboards takes which pair of a 10003
  quad. The library hands out both lists in order, so corner 1 with the first
  pair is the natural reading [hypothesis]; neither game draws them.
