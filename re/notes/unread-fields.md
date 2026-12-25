# Fields growth doesn't read

Addresses are Oblivion's, then Fallout 3's where found. Oracles and their
module: `re/libspt_re/unread_fields.py`. What it means for a reader is in
`docs/spec/spt-format.md`.

## Lighting styles (8002, 8004, 8008)

LoadTree hands the three values to the library's own setters: branch
`0x0078b320` (lighting object +0; branch geometry byte +9 = value == 1), leaf
`0x0078b440` (+0x38; first byte of the leaf geometry = value == 1), frond
`0x0078b560` (+0x78; frond geometry byte +9). Their error strings name them:
the branch, leaf and frond lighting method, each "has no effect after Compute()
has been called". The game's setup calls all three with 0 (`0x00560806`,
`0x0056080f`, `0x00560818`).

- Nothing in the library reads byte +9 of the branch or frond geometry.
- Compute lights the leaves when lighting +0x38 == 1, so 8004 = 2 or −1 is
  dynamic, not static.
- 8003 (+4) and 8009 (+0x7c) have no reader left. The frond engine keeps a
  pointer to the lighting object but reads nothing of these.

## 7008

Leaf +0x18. The angle part of static lighting (`0x007a8090`) packs with it, the
lights' part (`0x007a7f10`) doesn't. Without the field it is 0, with either
junk in memory.

## Composite map (tree +0x4c)

Object: +0/+4 10002, +8/+0xc 10003, +0x10/+0x14 10004 (count, quads), +0x18
name (10005 or 20002), +0x34 20005. The flags are in the tree: +0x6d 10006 or
20003, +0x6c 10007 or 20004.

- 10004: Compute calls `0x0079a810` for each quad, which calls `0x00796630`
  for each frond vertex of that texture. Both apply the flip setting
  (`0x00b4297d`), so it ends up on the result only.
- Texture names: `0x0078a890`, `0x00c64520`: bark, leaves, fronds, composite,
  shadow.
- 10003: GetGeometry (`0x0078c6f0`) with part 8 goes to `0x00788430`, and with
  tree +0x6c set and without part 0x10 to `0x007887a0` (`0x00c62b50`), which
  blends two views, or with part 0x20 takes the nearer one. The flat
  billboard's corners are at tree +0x70, built by `0x007875d0` in Compute.
- The number of views is the word at tree +0x54. Only the constructor (0) and
  the copy made for an instance write it, in both executables.
- The flip setting has one setter in each executable, `0x00787690` and
  `0x00c66d40`, called once, with 1: at `0x0055ebb7` and `0x006c9ee9`, in the
  constructors of the tree managers (`0x0055e850`, `0x006c9d10`), next to the
  billboard as a LOD. The byte is 0 in both files. Fallout 3 negates 10003's
  odd-indexed numbers at `0x00c65cd9`.

### The camera and the billboards' corners

`library_billboards.py` calls these for real; `billboard_model.py` is the
specification's rules in Python. `--sweep 2000` compares the two on 68 trees
and 286688 cameras: none differs in any bit.

| What | Oblivion | Fallout 3 |
| -- | -- | -- |
| Set the camera (position, direction), cdecl | `0x0078d140` | `0x00c66180` |
| Direction, position | `0x00b2b6d8`, `0x00b429ac` | `0x01200a58`, `0x01324ee8` |
| Mark every tree's corners as out of date | `0x0078c4d0` | `0x00c65550` |
| Turn the unit corners | `0x007a6700` | `0x00c70300` |
| Unit corners, turned | `0x00b2ba7c` | `0x012007f8` |
| Unit corners, unturned | in the function | `0x01200828` |
| Scale them for a tree (its +0x14 object, flag +0x30) | `0x007878f0` | in `0x00c64240` |
| The facing and the flat billboard | `0x00788430` | `0x00c64240` |
| The views | `0x007887a0` | `0x00c62b50` |
| The fade | `0x00787220` | `0x00c64770` |
| The flat billboard's alpha | `0x00b2b604` | `0x012007b8` |
| atan2, asin | `0x0098598a`, `0x00985870` | `0x00d86930`, `0x00d87350` |

- The camera function compares all six floats with the stored ones and returns
  when all are equal, so −0 after 0 isn't noticed.
- Both games pass minus the view direction (spt-in-play.md, per frame). That
  is why the views use −direction and the flat billboard +z.
- `spt-library-billboards` wrote the direction's address and never called the
  camera function. Its rows are right, but show the static starting state:
  unturned corners and a flat alpha of 84. The model reproduces them all.
- The fade returns index −1 for "no second LOD"; as a 16-bit number, *n* − 1
  − (−1) = *n*, from which *n* is taken once. Hence view 0.

## 1011

`0x00793c00` takes 5004 and 5005 from the inner tree's +0xf4. 5002 lies between
them (+0x0c) and isn't read.

## The draw between −180 and 180

In the branch generator `0x007925b0` the value (drawn at `0x007926ce`) turns
the branch's start frame (`0x0078f050`, called at `0x00792a6c`), and with 15002
set it is part of the texture offset (`0x0079274d`). For leaves `0x007920a0`
does the same turn. So it is the turn around the parent.

## Statistics over the 149 files

| Field | Values |
| -- | -- |
| 3003 to 3006 | (0, −1, −1, 0) in 138 files, (1, 0.8, 0.3, 1) in 11 |
| 5000, 5003 | 0 in the same 138; (1, 0, 0) and (0.5, 0.5, 0) in the 11 |
| 5002 | 0 in the 85 files with 5005 = 0; *a*, *b* = 0.75, 0.4 in 36, 0.75, 0.5 in 14, 0.5, 0.5 in 14 |
| 4007 | height / width of 4005 in all 496 leaf maps that have it |
| 8003, 8005, 8009 | 7, 8 and 3 different materials; shininess 0, 11.52, 20.48, 119.467 or 128 |
| 10003 | 1 quad in 39 files, else none |
| 18002 to 18004 | not 0 in one file; 18004 = 18002 × 18003 |

The 11 files are ten Oblivion shrubs (`shrubelderberry`, `shrubforsythiasu`,
`shrubms14boxwood`, `shrubseabuckthornsu`, and the generic buckthorns,
elderberries and inkberries) and the Shivering Isles' `maniabush02`.

## Public documentation

The `FORMAT` file of spttools (GPL, 2008) names the fields after the editor's
controls. It has question marks for 2002, 3003 to 3006, 4006, 4007, 5000 to
5006, 18002 to 18004, 20003 and 20004. Only that list was read, not its code.
Copies of the library's own header and source found by the search were left
alone.
