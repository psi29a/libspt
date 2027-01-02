# The game's .spt reader (Oblivion.exe)

Research notes behind `docs/spec/spt-format.md`. Addresses are in the Steam
build (`a8f313845c1545e9a60e1e995961eef4c033115da9443f6d756341df3c2b7dc6`, see
`targets.md`). Function names are ours. Decompiled output stays in `re/work/`;
regenerate it with `spt-ghidra decompile <address>`.

## How it was found

`__IdvSpt_02_` is at `0x00a8c824` in `.rdata`. One function references it,
`0x007a4df0`, the start of the reader. Its only caller, `0x0078df90`, reads
the rest of the file. Every function that calls the read-int primitive is
listed below; that is the whole reader.

## Stream primitives

The stream is 16 bytes: read position, unused, start and end of the buffer.
Reading at or past the end calls `0x00984d5e` (an error).

| Address | Ours | What it does |
| -- | -- | -- |
| `0x0078eb40` | read_int | 4 bytes little-endian; also reads tags |
| `0x0078eb10` | read_float | 4 bytes |
| `0x0078eba0` | read_vector | three floats |
| `0x0078eb70` | read_8 | advances 8 bytes, returns the first 4 (7006 only) |
| `0x0078ec20` | read_string | signed 32-bit length; appends that many bytes if > 0 |
| `0x0078ebf0` | peek_int | 4 bytes without advancing |
| `0x00787810` | at_end | position at or past the end |
| `0x007877e0` | read_flag | one byte, != 0 |

Single bytes are otherwise read inline.

## Readers

| Address | Reads | Ends at | Error text (for finding it again) |
| -- | -- | -- | -- |
| `0x0078df90` | everything after the header; unknown tag ends the loop | end of data |  |
| `0x007a4df0` | 1000, version, header loop, optional 7000 | 1001 | "missing begin_file token", "not a valid SpeedTree SPT file", "malformed SpeedTree SPT file" |
| `0x007a4950` | 1002 tree properties | 1003 | "malformed general tree information" |
| `0x007a24f0` | 2005 seed: 0 picks one (`0x009828c0`), 1 keeps the current one |  |  |
| `0x007a4190` | 1014 level count and entries | 1015 | "malformed branch data" |
| `0x007a7900` | one level, 1016 | 1017 | "malformed general branch information" |
| `0x007909d0` | a curve: read_string, then `0x00786d60` |  |  |
| `0x00786d60` | curve cache lookup (`0x00786c60`), parse `0x00786af0`, sample `0x00786350` with 500 |  |  |
| `0x00786af0` | curve text; tokenizer `0x00783e20` (isspace, then sscanf "%s"); atof/atol |  |  |
| `0x007a6020` | 1004 leaf data, leaf maps | 1005 |  |
| `0x007a84a0` | 1011 general wind | 1012 | "malformed general wind information" |
| `0x007a42d0` | 7000 leaf LOD levels | 7001 | "too many leaf lod levels", "malformed leaf lod data" |
| `0x007a8250` | one 7004 card | 7005 | "malformed billboard leaf" |
| `0x00794340` | 8000 lighting | 8001 | "malformed lighting information" |
| `0x00789610` | 9000 LOD | 9001 | "malformed lod info" |
| `0x007a28e0` | 9005 | 9006 | "malformed engine lod data" |
| `0x007898d0` | 10000 composite map | 10001 |  |
| `0x007897b0` | 11000 wind | 11001 | "malformed new wind info" |
| `0x0078dd10` | 12000 collision objects | 12001 | "malformed collision object info" |
| `0x0079f1e0` | 13000 fronds, 13008 textures | 13001 |  |
| `0x007a2a40` | 15000 texture controls, one per level | 15001 | "malformed texture controls" |
| `0x007a2c60` | 16000 flares, one per level, fixed order | 16001 | "malformed flare info" |
| `0x007a2540` | 16013 |  |  |
| `0x00787400` | 18000 shadow, through `0x007a5530` | 18001 |  |
| `0x00788da0` | 19000 user data | 19001 |  |
| `0x0078ab60` | 20000 global composite map; skipped without a 10000 block | 20001 |  |

Constants: 9010's replacement for 0 is `0x00a2faac` (0.1); leaf map defaults
`0x00a524b0` (0.8), `0x00a3d9a4` (0.2), `0x00a3d65c` (0.5), `0x00a8c958`
(0.12), `0x00a31c80` (10); 7012's divisor `0x00a3ddd8` (255.0, a double).

## Oracles

`uv run --project re spt-oracles <dirs>` runs the readers above in Unicorn on
the game's files and writes `tests/oracles/`:

- `spt-tree-properties.tsv`: `0x007a4950` on each file's 1002 block.
- `spt-blocks.tsv`: `0x007a4df0` on the file, then the block readers in the
  order of the outer loop, with the stream position after each. All 149 files
  are consumed to their last byte.

What the harness replaces, so that only the reader runs:

- `0x00401f00` (allocate) and `0x00401f20` (free): the emulator's heap.
- `0x00981fb4` (atexit): nothing; the program never exits.
- The curve cache is a global map at `0x00b4296c`; its static initializer
  `0x00a10c00` is run once.
- C runtime thread data: `0x0098c072` returns one block, filled in once by the
  runtime's own `0x0098bfbe`. Its locks `0x0098c9d3`, `0x0098c8fb` do nothing
  (one thread). Windows: GetModuleHandleA returns 0,
  InterlockedIncrement increments, Enter/LeaveCriticalSection do nothing.

## File cross-check

`uv run --project re spt-layout --shapes notes/spt-shapes.json <dirs>`
checks a tag-to-shape table against the game files. `spt-shapes.json` matches
the readers above. All 149 files (Oblivion, Shivering Isles, Fallout 3; New
Vegas ships Fallout 3's) read to their last byte in exactly one way. For 103
of the 165 tags the files use, the files alone would also allow another shape:
the files confirm the layout, the reader establishes it.

OpenMW's reader disagreed with the game on 2006, which it read as a vector;
that swallowed 2007, and the files alone couldn't show it.

## Next

- Growth: curve evaluation (`0x00786350` sampling, and where the table is
  read), the random generator, the branch and leaf generation.
- 7006's 8 bytes: one 64-bit value or two 32-bit ones (no file to test with).

## Fallout 3

`Fallout3.exe` (Steam, no copy protection; `targets.md`) holds the same
version string, `BezierSpline` and the reader's error texts ("malformed
general tree information", "malformed flare info", "malformed billboard leaf",
"premature end of file reached parsing new lod info"): the same SpeedTree
reader. Built with SSE (`movss`/`mulss`, `cvttss2si`): single precision
throughout.

Matched to Oblivion through the game's tree setup (`0x006ce730` ↔
`0x00560600`, call for call) and code similarity: constructor `0x00c60de0`,
LoadTree(file) `0x00c64a30`, LoadTree(buffer) `0x00c64ca0`, Compute
`0x00c61f50`, GetGeometry `0x00c63a10` (same five arguments; branch
`0x00c631e0`, frond `0x00c63750`, leaf `0x00c63c50`, billboard `0x00c62b50`),
SetWindStrength `0x00c66fd0` (helper `0x00c70270`, SSE), child count
`0x00c7c75c` (cvttss2si of float(float(6012 / size) · length)), leaf collision `0x00c7e1c0` (addss/subss bounds, then comiss), called from leaf placement `0x00c7dda5`. Heap: alloc
`0x009d9e20` / free `0x009d9f40` (thiscall, heap `0x011165dc`); operator new
`0x0057aa10`, delete `0x0057aa30`, atexit `0x00d79708`.

Emulator setup (`libspt_re/fo3_oracles.py`): the curve cache's static
initialiser `0x00576a80` (else `0x00c6b760` reads a null tree head); C runtime
thread data 0x364 bytes, init `0x00d93798(data, 0x01329690)`, getter
`0x00d9396a`; implicit TLS (template `0x01087178`…`0x01087424`, index
`0x01328f70`, TEB +0x2c), read by curve code and thread-safe statics; the
statics' SetEvent/ResetEvent stubbed.

Seeds: tree setup called from `0x006ca880` with seed 1 without a reference,
else `0x0075dfa0(reference)`: base form type 0x25 → form vtable `0x00f76ff0`
slot 0x188 (`0x0076f030`) with the extra data 0x31 byte (`0x005d3a70`, 0xff
if absent); list at form +0x60, count +0x66; slot 0x190 (`0x0076ef40`) the
random entry via `0x009da450`, or 0 for an empty list. Same as Oblivion.
Tree form constructor at `0x0076e0aa` stores the type.

Growth to the bit (model `GrowthOrder(single_precision=True)`, oracle
`spt-fo3-growth`, all 149 files): branch generator `0x00c7add0` (ret 0x34,
called once per branch; branch object: sections array +0x14, count +0x18),
section loop inlined (bend, turn and products, no helper calls; the second
spread is divided by x87 `fdiv` into a double at `0x00c7c216`), section 0
uses the standalone axis rotation `0x00c7e2a0` (left-multiplies) and turn
`0x00c7e5c0` (both angles divss). Ring per section `0x00c7a8e0` (flare loop
inside, pow `0x00d813d0`), flare setup `0x00c7d7a0` (rand `0x00d8693a`),
leaf `0x00c7d080` (10 args; tilt constant `0x0101fce8` = double of float
60/57.29578). Curves: reading `0x00c6c1f0`, spread `0x00c6c7f0`, uniform
`0x00c7e990` (x87, unrounded in st0), table `0x00c6bc70(500)` with Bézier
inlined, parse `0x00c6c360`; curve object table at +0x30. Children: count
`cvttss2si` at `0x00c7c774`, section lookup `0x00c7c840` keeps the found
index in a local (set to 0 for every child at `0x00c7c787`), first-child range with
0.85 `0x00f529ec` / 0.95 `0x00f661bc`. Math: acos `0x00d89c90`, cos
`0x00d8a1b0`, sin `0x00d8a370`. Found by counting call targets during
pine01's growth (73 branches, 295 sections) and `ret` sizes.

Beyond positions (oracles `spt-fo3-growth`, `-branch-lods`, `-leaf-lods`,
`-self-shadow`, `-wind`, `-fronds`): the tree object and its branch and leaf
meshes are laid out as Oblivion's (bounds at tree +0x40, meshes +4/+8, wind
bytes and settings offsets the same); the inner tree object isn't (its LOD
counts aren't at +0x70/+0xc0), so the oracles take 9007/9011/13009 from the
file. Compute ends with `srand(time(0))` (`0x00c6eea0`, srand `0x00d8695b`)
on every tree; LOD draws use the library generator, so they don't depend on
the clock (checked with two clocks). The rand-seeded-once object of the
constructor: flag `0x01324f38` (`0x00c7e930`). Extrusion: one cos/sin per
vertex at `0x00c761d0` (x rotation of the guide offset, rebuilt per vertex),
profile `0x00c775a0` (heights with x87 `fmul`/`fsub` on the curve reading in
st0, angles via x87 atan2 `0x00d86930`, then cvtpd2ps, addss, mulss 0.5,
addss π/2, cos/sin `0x00c77931`). The SSE2 cos/sin take and return xmm0, not
the stack. Distances that Oblivion sums z², x², y² (guide length, frond arc
lengths, self-shadow) FO3 sums x², y², z². SetWindStrength's helper
`0x00c70270` reads the wind time at `0x01324ea0`; the 1011 values are applied
by `0x00c70200` (thiscall on the settings, argument inner tree +0xe4, called
from Compute at `0x00c62023`). LOD choice: the billboard-counts flag is the
byte `0x01324e61` (read by the branch `0x00c63371`, frond `0x00c638df` and
leaf `0x00c63c83` choices); the LOD level float is at inner tree +0x14 as in
Oblivion. CPU leaf wind reads the engine's wind matrix pointer at
`0x01324ea8` (`0x00c72553`; null crashes at `0x00c7255c`). Static lighting `0x00c626b0` (Compute's call before
the wind apply, as Oblivion's `0x0078c370`) → `0x00c708c0`: lights table
`0x01200858` (8 × 0x40, in .data), on flags `0x01324ee0`; the light distance
sums x², y², z².

Generator (oracles `spt-fo3-random`, `spt-fo3-seeds`): seed `0x00c7e9b0`
(-1: clock; else at least 1, `cmovg` at `0x00c7ea33`, then the table fill
`0x00c80e10` from the integer), seed from a double `0x00c80d40`, draw
`0x00c80b50` (thiscall, object `0x01200a90`; SSE2 Schrage step as
Oblivion's, `cvtpd2ps`, `mulss` 2^-31, `mulss` 128, `cvttss2si`). The state
double is at `0x01324f58`, before the table `0x01324f60`, so index 128 reads
`0x01325160`: the first float of a static object's cache, written by
`0x00c80600` (constructed by the static initialiser `0x00576bd0`, global
`0x01324f3c`; count at `0x0132516c`) as 106.0. The draw returns it and stores
the refill there; the state isn't patched. A zero state throws (Newran's
"not initialised"). Seeds: children's seed + 3 is a 32-bit add (wraps past
2^31 - 1, then clamps to 1); a seed of 2^31 - 1 keeps x at 2^31 - 1 (the
Schrage step gives 0, plus the modulus). Oblivion's seed `0x0078ea30` clamps
at `0x0078ead2`; its step `0x007a6cd0` and fill `0x007a6d30` do the same
integer step.

New Vegas (`FalloutNV.exe`, Steam): its `.text` is encrypted by SteamStub
(one function prologue in the section); not read.

## Seeds in Oblivion

- `0x0055f800` sets up a placed tree: seed 1 without a reference, else
  `0x004d7820(reference)`: only for base form type 0x1e (TREE), it calls the
  form's vtable slot 0x128 (`0x004ba060`) with the reference's extra data 0x38
  byte (`0x0041e990`, 0xff if absent).
- `0x004ba060`: TREE form `+0x4c` seed array, `+0x52` count. Byte 0xff or no
  seeds: slot 0x130 (`0x004ba2a0`): count 0 gives 0, else entry
  `0x0047df80(0) % count` (the game's random numbers). Otherwise entry
  `byte % count`.
- TESObjectTREE vtable `0x00a44fb4` (from RTTI, `.?AVTESObjectTREE@@`).
- `0x00560600` grows it: constructor, load, setters, Compute(0, seed, 1).
  Setters, in order: leaf rocking groups 2 (3 leaf maps or fewer) else 1, a flag
  at settings+0x14 = 1, SetTreeSize `0x0078b0e0` (→ `0x007a2420`, inner
  +0x4c, +0x50) with size and variance from `0x00787060` times the game
  setting fTreeSizeConversion (`0x00b39e18`, default 10.0, built by
  `0x009f8f50`), `0x0078bbf0(0.0, -1.0, -1.0)`, SetLocalMatrices(0, 4),
  +0x18 = 1, wind methods 0, lighting methods 0, LOD limits `0x007871d0`
  (→ `0x007a24d0`: near inner +0x44, far +0x40) = fLODMultTrees:LOD
  (`0x00b0760c`, exe default 1.2) × fTreeNearDistanceBase (`0x00b39e08`,
  2048\) and × fTreeFarDistanceBase (`0x00b39e10`, 16384), then Compute.
  `Oblivion.esm` overrides those two with 512 and 8192.
  Fallout 3's setup `0x006ce730` reads the same settings (value table at
  `0x01105060`…`0x01105078`, read at `0x006ce8ae`, `0x006ce949`,
  `0x006ce954`). Oracle `spt-in-play`.

## Growth

Entry: Compute `0x0078cca0` (thiscall: transform or 0, seed rule, composite
flag). It applies the seed rule (`0x007a24f0`), then `0x007a45f0` grows:
seed, size draw (uniform size ± variance), reseed, then the branch generator
`0x007925b0` from the trunk; `0x007a3c80` and `0x007a3940` follow.

Random generator (Newran-style, all globals): table `0x00b42a90` (128 floats),
state `0x00b42c90` (double, right after the table). Seed `0x0078ea30` (-1:
clock), table fill `0x007a6d30`, step `0x007a6cd0`, draw `0x007a6fd0`, uniform
`0x0078ea00`. Bit-exact model: `spt-random` oracle; index 128 case included.

Sine and cosine: `0x00986300` and `0x00986000`. SSE2 when `0x00baabdc` is set
(CPUID at start-up); from 2^63 on both versions come to the x87's fprem1 with
pi * 2^62 (`0x0098639a`, `0x0098609a`) and then fsin or fcos. Unicorn's fprem1
works on doubles and its fsin reduces with an exact pi, so `GameReaders` takes
both remainders itself. Checked against the running game (one leaf of a tree
with 14,979, all six numbers) and against fprem1 and fsin on an AMD processor
(20,000 random angles). An infinite angle goes another way, by the C runtime's
error handling, and comes back as the negative NaN.

Float to int: `0x009828c0`, with SSE2 when `0x00baabe0` is set (`0x0099cb3c`).
SSE2 gives -2^31 for what doesn't fit, the x87 version the low half of a
64-bit number. The emulator has both flags at 0 unless
`processor_has_sse2` is set. The leaf map pick (`0x00791b68`) has its own
64-bit truncation and an unsigned division; the group (`0x00791c98`) uses the
function and a signed one.

Curves: object +0 min, +4 max, +8 variance, +0x10 points, +0x20 directions,
+0x30 lengths, control points through `0x00784000`, table at +0x3c (500 ×
0x18 bytes). Parse `0x00786af0`, add point `0x007860d0` (normalizes with
`0x0078e6a0`), Bézier `0x007844a0` with de Casteljau `0x00783e70`, table
`0x00786350(500)`, evaluate `0x00784210`. Table x at j/500 but read at
i/499 (constant `0x00a8b9f8` = 1/499). Bit-exact model: `spt-curves`.

Level object (from `0x007a7900`): +0 6008, +4 6009, +8…+0x18 6010–6014,
+0x1c 6015, +0x1d 6016, +0x50…+0x6c curves 6000–6007, +0x70 6017.
15000 (`0x007a2a40`): +0x1e 15002, +0x20 15003. 16000 (`0x007a2c60`): +0x24
16002, +0x28 16003, +0x2c…+0x4c 16004–16012. Levels list `0x00b429e0`.

### Branch generator `0x007925b0`

thiscall, ecx = branch object; 13 stack arguments. After the prologue (3
pushes for SEH, `sub esp, 0xe0`, 5 pushes) argument *n* is at
`[esp + 0x100 + 4n]`:

| Arg | Offset | Value |
| -- | -- | -- |
| 1 | 0x104 | seed; overwritten with seed + 3 for each child |
| 2 | 0x108 | tree size (from the size draw) |
| 3 | 0x10c | level index |
| 4 | 0x110 | parent frame (pointer) |
| 5 | 0x114 | *x* on the parent |
| 6 | 0x118 | position factor: parent's + (1 − parent's) · *x*, squared for level ≤ 1 |
| 7–10 | 0x11c–0x128 | frame and matrix pointers, not read yet |
| 11 | 0x12c | float, not read yet (0.70…0.84 in the boxwood) |
| 12 | 0x130 | the tree seed |
| 13 | 0x134 | parent radius at *x*; the base radius is clamped to 0.85 of it |

Locals: `[esp+0x68]` length = rounded(6004(*x*) · size), `[esp+0x6c]`
radius = 6005(*x*) · size, `[esp+0x60]` = 6006(0) · radius. Cross-sections:
loop `0x792f20`, *x* = pow(k / (6009), 16002) through `0x00985b70` (CRT
pow). Child count `0x793559`: ftol(6012 / size · length). Child loop
`0x7935c3`: seed + 3, SEED, first child range with doubles `0x00a563d8`
and `0x00a77838` (float 0.85 and 0.95 stored as doubles), uniform, position
lookup `0x0078f720(out, pos · length)`, SEED again, uniform(0, 100) at
`0x7936e6`, recursive call `0x79390f`. Leaves when level + 1 ≥ count − 1
and byte `0x00b2b704` is set: `0x007920a0` (reads 6004, uniform(−180, 180),
then `0x007919d0`).

Leaf creation `0x007919d0`: leaf map pick uniform(0, 1e6 at `0x00a8c690`)
from list `0x00b429d0` when it has ≥ 2 entries, or uniform(0, 1e5 at
`0x00a3f3d8`) from `0x00b429f0`; placement test `0x0078f600` and collision
`0x0078fd30` (mode at `[0x00b429b8]+0xc`); allocation draws uniform(0, 1e4
at `0x00a5a04c`); last, uniform(−v, v) with v = leaf type +0x10.

### Leaves

Leaf data object `[0x00b429b8]` (reader `0x007a6020`): +0 3009, +4 3010,
+0xc 3008, +0x14 maps (0x54 bytes each), +0x20 3007, +0x24 3000, +0x28 3002,
+0x2c 3001, +0x38 group count (set by the game). Map record: +0 4000, +4
4001, +0x10 4002, +0x14 4003 (std::string), +0x30 4004, +0x3c 4005, +0x48
4006, overwritten at `0x7a4848` (growth start `0x7a45f0`) by 4005 · tree
+0x4c (2006).

Map lists built by `0x00791870` (trunk only): 2i, 2i + 1 into blossoms
`0x00b429ec` (begin `0x00b429f0`) when 4000, else leaves `0x00b429cc`
(begin `0x00b429d0`).

Placement `0x007920a0` (thiscall branch; args: branch, size, leaf level,
point, x, frame, direction, tree leaf list, a float, an int): reading 6004,
max(/6009, 0.01 at `0x00a3d8e8`), angle draw, rotation about the axis
`0x0078f050`, about y by 60 (`0x00a5793c`) `0x0078eec0`, centre, two
normalised vectors (centre − point; centre − section 0 of the ancestor 3001
up), then `0x007919d0`.

`0x007919d0`: blossom test `0x0078f600` (3001 = 0 reads branch +4, its own
*x*), picks with truncating `fistp`, collision `0x0078fd30` (reach 3007 ·
max(+0x48, +0x4c), strict compares in double), group draw then `_ftol` and
modulo +0x38, shading `0x0078fa00` (recursive over parents), leaf object
`0x007a7d10` (centre at +4), pushed to the tree list (arg 8) and, mode 1,
to `0x00b429fc` (cleared at `0x0079397a` when a leaf-bearing branch ends),
entry byte at +0x40, colour draw last, `0x007a7f10`.

Model: `GrowthOrder.leaf`/`place_leaf`; `test_every_shipped_tree_leaf_centres`
matches `spt-leaves` for all 149 trees; `test_growth_order` now runs with no
replay.

Leaf object (0x4c, `0x007a7d10`): +4 centre, +0x10 group, +0x14 packed
colour (`0x007a7f10` packs: shade, clamp, truncate with −255 at
`0x00a8c6d8`), +0x18 shade byte, +0x1c normal, +0x28 tangent (= normal),
+0x34 binormal (normal × normal normalised: NaN), +0x40 entry, +0x44 wind
weight, +0x48 wind matrix input (generator arg 12: on the wind level the counter `0x00b429c0`, which starts at the seed, then inherited). Blend
`0x0078f250`, normalise `0x0078ed70`, depth `0x0078fa00`.

Leaf LOD `0x007a3940` (from `0x007a45f0` unless inner +0xd8, set by the 7000
reader `0x007a42d0`): reach, then per LOD `0x007a8f00` (+0x10 reach, +0x14
9010, +0x18 leaf data, +0x1c scale), `0x007a9740` → pairs `0x007a9240`
(bitset, stops at the first taken candidate), merges `0x007a8fc0` (its static
`0x00b42ca0` only guards a clock seeding through `0x0078eaf0`; draws go to
the global generator). `0x0078ea30(−1)` sets `0x00b42994` once seeded; the
oracles set it before growth (`SEEDED_FROM_CLOCK`).

Arrays `0x00798cc0` per LOD record (0x44): +0xc count, +0x10 entries, +0x14
cards, +0x18 centres, +0x1c texcoord pointers (+0x14 table of the leaf
geometry object, from `0x007a5740` defaults or composite quads), +0x20 corner
pointers (`0x007989b0`), +0x24 colours, +0x28 normals, +0x2c binormals,
+0x30 tangents (the last three only when byte +0 of the leaf geometry object
is 0, i.e. 8004 = 0), +0x34/+0x38/+0x40 wind (byte +1 on). Leaf geometry
object at tree +8; its +4 wind settings (+0x10 method, +0x28 first matrix,
+0x2c count). Getter `0x00788120`.

**Leaf textures.** `0x007a5740(maps)`, Fallout 3 `0x00c6d280`: allocates 64
bytes per leaf map, 32 for each of its two entries, and fills all of them with
the default (0, 1), (1, 1), (1, 0), (0, 0). Compute then calls `0x00798550`
(Fallout 3 `0x00c72070`) once per quad of 10002, with the quad's number and
without looking at the number of maps; it overwrites both entries of that map,
the second one mirrored, *v* times −1 with the flip setting on. Hence: fewer
quads leave the default for the other maps only, and more write behind the
allocation. The next allocation is the list of the LODs' corner arrays, and
leaf GetGeometry writes the corners through it: with the emulator's packed heap
those pointers are quad numbers by then, so it crashes. The games' own heap may
have anything there.

`0x00798cc0` (Fallout 3 `0x00c71ab0`) points each leaf at its texture coordinates by the
entry alone (leaf +0x40) and at its corners by groups · entry + group (leaf
+0x10), so a group that is too large moves only the corners. `spt-malformed`
showed both rightly and the specification's text was wrong twice. Oracle
`spt-leaf-textures` (`leaf_textures.py`).

Quads per file: 138 of the 149 have as many as leaf maps (one has none of
either), 11 have maps and no quads.

Static lighting `0x0078c370` → `0x00793e10` (lighting object: 8002 at +0,
8003 +4, 8004 +0x38, 8005 +0x3c, 8006 +0x70, 8007 +0x74, 8008 +0x78, 8009
+0x7c; reader `0x00794340`), lights table `0x00b2b7d0` (8 × 0x40), on flags
`0x00b42a18`, angle part `0x007a8090`. *P* from the tree box at tree +0x40.

`0x007a5740` (leaf data): group phases, uniform(0, 10000) × groups (+0x38),
after the leaf LODs.

Choice: getter mode tree +0x18 (9002); `0x00787220` (fade: tree +0x1c 9003,
+0x20 9004, +0x28 16014 read at `0x0078e149`), `0x00787cd0` (one LOD), LOD
level `0x007a2440` (inner +0x14, from camera `0x00b429ac` and inner
+0x40/+0x44 far/near). Byte `0x00b4297c` adds one LOD (the billboard).

Oracles: `spt-leaf-lods`, `spt-lod-choice` (with `0x0078e22e`: 9002 = 2 becomes 1 with offset 0.5; branch `0x00787c10`, frond `0x00787c70`), `spt-leaf-lighting` (two lights on), `spt-leaf-wind` (wind
switched on, 5 matrices from 2). Model: `leaf_lods`, `leaf_arrays`,
`light_leaf`, `leaf_lod_choice`, `leaf_wind_phases`.

### Cross-sections

Record (0x48 bytes, array at branch +0x18, count +0x1c): +0 direction, +0xc
position, +0x18 radius, +0x1c frame (3×3, rows), +0x40 distance, +0x44 wind
weight. Section 0 is built at `0x7929b0`…`0x792ef1`, the loop at
`0x792f20`…`0x79350f`. Helpers: product `0x0078edd0` (this · arg), rotation
about an axis `0x0078f050` (left-multiplies this) and `0x0078f160` (into
this), turn `0x0078ef60`, rotation about y `0x0078eec0` (leaves), angle
between vectors `0x0078fcc0` (acos of clamped dot), cos `0x00986000`, sin
`0x00986300`, acos `0x00986130`, sqrt `0x00982c30`. Globals: up axis
`0x00b2b718` = (1, 0, 0), gravity axis `0x00b2b724` = (0, 0, −1), 2π
`0x00b2b714`, π/4 `0x00b2b710`, `0x00b2b708` = the wind level (inner +0xf0, 11002; growth start copies it; 0 in the traced trees, 1 in most others),
`0x00b429c8` = flag 22000, set by the reader at `0x0078e19f` (in .bss, so 0 at start; its only writer, so a file without 22000 keeps the last tree's value). Inner-tree defaults: wind level +0xf0 = 1 (`0x007a37d7`; the similar write at `0x00780535` is another class); flare seed +0x54 = 444 (`0x007a864a`, in the 16000 settings sub-object at +0x24). Oracle `spt-missing-blocks`. Constants:
`0x00a8ba48` 57.295780181884766, `0x00a65a18` 90, `0x00a8c698` float 1/90.
Child start: lookup `0x0078f720` (first section with distance > λ, else 0),
interpolation `0x793713`…, call `0x79390f`. Vertices: `0x0078feb0` per
section (not read yet), `0x0079c490` on the other path.

### Flares and vertex rings

Flares: `0x00791e80` (per branch at its start, level +0x28 = 16003 count),
stored as 6-float entries in the branch's vector at +0x30 (begin +0x34) via
`0x007916d0`: angle, width (rad), 16007, length, 16012, amplitude. Draws use
the CRT `rand` `0x009859dd` (MSVC LCG, per-thread state +0x14), seeded by
`srand` `0x009859d0` at `0x007a47c4` with tree +0x54 = field 16013, and
reseeded from `time` at `0x007a4925` when growth ends. Effect `0x0078f2c0`
(angle, x); constants `0x00a3d5a8` 32767.0, `0x00a3d5b8` float π as double.

Ring: `0x0078feb0` (this = branch, section, xₖ, position factor, segments,
mesh, …). The flare sum's loop back edge at `0x790138` lands on the `fstp`
at `0x79013b` that stores the running sum (easy to misread as dropped).
Appenders on the mesh: position `0x00796260`, normal-ish `0x00796590`,
cross `0x007965e0`, texcoord `0x00796320`, wind `0x00796230`. The final
`GET_GEOMETRY` positions are exactly the appended ones, in order. Second
cos/sin uses angle + `0x00b2b70c` (π/2): the binormal.

Normals: `0x0078f7a0` (this = branch, mesh, segments), called once per
branch at `0x793550` before its children; appends through `0x007962f0`
(mesh +0x88). Neighbours around and along, normalised, crossed, not
renormalised. Strips: one per branch from the loop at `0x7928ec` through
`0x00796100`, but 39 appends for 31 branches in the boxwood (2 × 80, 37 × 30)
and `GET_GEOMETRY` returns one joined strip of 304 indices starting at vertex
148: LOD (9000 block, `0x0079a000`, `0x007a3940`) decides.

### Branch LOD

9000 reader `0x00789610`, 9005 sub-block `0x007a28e0` into the inner tree
object (wrapper +0): 9007 +0x70, 9008 +0xdc, 9010 +0xe4, 9011 +0xc0, 9012
+0xe0, 9013 +0xe8, 9014 +0xec. Branch weight at branch +0x28 by `0x0078f690`
(end of each generator call; bit-trick sqrt), key at +0x2c. Selection
`0x007a3c80`: list `0x007917e0` (pre-order), clock seeding `0x0078eaf0`
unless byte `0x00b42994`, keys uniform(0, 9013), sorts `0x00791410` →
`0x00790c10` (introsort; compare +0x2c in `0x00790930`/`0x007905d0`), big
ones inserted at the front `0x007a3620`, per-LOD counts, strips rebuilt by
`0x0078f420` (same indices as the generator's), joined during `0x007a3940`.
Strips per LOD at mesh +0x4c (lengths +0x3c), counter +0x26; getter
`0x00789fe0` → `0x007886c0`/`0x00788720`/`0x007945b0`. Oracle
`spt-branch-lods` (inner +0x70 LODs per tree).

Section 0 is made before the loop at x = 0 (fldz), never through pow: with
16002 = 0, pow(0, 0) = 1 would be wrong. 12 shipped trees have 16002 = 0 on
the trunk.

Oracle `spt-cross-sections`: generator arguments at entry and records at
`0x007939d2`. Model `GrowthOrder.sections` matches every branch of both
traced trees from the seed alone (`test_cross_sections`).

Model: `GrowthOrder` in `libspt_re/spt_models.py` reproduces
`spt-growth-trace` for both traced trees with the leaf-placement draws
replayed from the trace (`test_growth_order`).

## Fronds

Frond engine at tree +0x5c (`0x00b429c4` during growth), its geometry at
tree +0x60. Reader `0x0079f1e0`: 13002 +0x38, 13003 +0x28, 13004 +0x2c,
13006 +0x34, 13007 +0x3c, 13008 textures at +0x44 (0x2c each: name, 14003
+0x1c, 14004 +0x20, 14005 +0x24, 14006 +0x28), 13009 +0x50, 13010 +0x54,
13011 +0x58, 13012 +0x5c, 13013 +0x60, 14007 +0x64, 14008 +0x68.

Generator: frond flag from `0x00799ea0` (+0x3c) and `0x00780f70` (+0x38);
frond branches skip flares, rings, normals; `0x007a0ee0` starts a guide,
`0x0079c490` adds a point (0x38: position, frame, wind weight, wind input),
`0x0079a000(radius)` ends it (length, texture and offset draws, weight);
frond children are freed (`0x00790d00`), other children kept (`0x00791630`).
Guides at engine +0xc (0x30: +4 points, +0x10 length, +0x14 size, +0x18
texture, +0x1c offset, +0x20 weight, +0x24 key).

Compute `0x007a1cd0` (from Compute `0x0078cca0` after growth): LOD lists
`0x007a1660` → engine +0x1c (16 bytes per LOD), geometry per guide of LOD 0
(blades `0x0079c540`, extrusion `0x0079fd10` with profile `0x0079da10` and
offset turn `0x00793a00`), strips per LOD (`0x0079a390`, `0x0079a450`).
Getter `0x0078a390`: words from out +0x3c: LOD, strip count, lengths,
strips, vertex count, colours, normals, binormals, tangents, positions,
texture coordinates, then three more arrays.

Oracle `spt-fronds` (variants in `FROND_VARIANTS`); model `add_guide`,
`frond_lods`, `frond_extrusion` (profile `0x0079da10`, x-rotation `0x00793a00`), `extrusion_strip` (`0x0079a450`). `frond_blades` (`0x0079c540`; arc lengths read from the guide's first blade, start at guide +0x28), `blade_strips` (`0x0079a390`), `frond_geometry`.

## Bounds

Compute `0x0078cca0` after the arrays: box init `0x007a6bb0`, branch
geometry `0x007947a0`, leaves `0x007997f0` (per-map reach, then six points
per leaf of every LOD via `0x007a6b10`), frond geometry `0x007947a0`; box at
tree +0x40 (min, max, then the radius at +0x18). Oracle `spt-bounds`, model
`tree_bounds`.

Self-shadow: `0x00787480` (from Compute when tree +0x50) → `0x007a51c0` per geometry, foot on line `0x007a50b0`, box diagonal `0x00786e50`; appends via `0x007964f0` (v negated by `0x00787680`). Array at geometry +0xec, 8 bytes per vertex. Oracle `spt-self-shadow`, model `self_shadow_coordinates`.

Branch wind arrays: branch geometry at tree +4, wind byte +8, settings +4 (shared); getter words 12 (weights, +0xfc) and 13 (matrices, +0x10c). Oracle `spt-branch-wind`, model `branch_wind_arrays`.

Wind settings at tree +0x10 (shared by branch and leaf geometry via their +4): +8 branch wind method, +0x10 leaf wind method (1 CPU), +0x18/+0x1c 5004 x/y, +0x20 5005·8·5004y, +0x24 5005·180·5004x (from `0x00793c00` with inner +0xf4, the 1011 object: 5004 at +0, 5002 at +0xc, 5005 at +0x18), +0x28 first matrix, +0x2c matrix count. Matrices pointer `0x00b42a14`. CPU wind: leaves `0x007987d0` (at table build in `0x007989b0`), branches `0x00794ae0` (from the method setters `0x0078b950`, `0x0078baa0`); product `0x00786ed0`. Oracle `spt-leaf-cpu-wind`, model `leaf_centre_in_wind`.

### Wind settings and the wind API

Settings object at tree +0x10, constructor `0x00793b40` (+0 phase 0, +4
strength 0.25 `0x00a41304`, +8/+0xc/+0x10 methods 2, +0x14 flag 1, +0x18/+0x1c
1, +0x2c 4). Compute applies the 1011 values at `0x0078cd70` → `0x00793c00`.
SetWindStrength `0x0078bbf0` (strength, previous strength, previous phase;
−1 `0x00a30634` = own value) → `0x00793b90`; constants 8 `0x00a49310`, 180
`0x00a3f418` (doubles); time `0x00b42a0c`, written only by SetTime
`0x0078d3f0`, which marks CPU-wind geometry of every tree (list `0x00b42988`)
via `0x0078c4d0`. Game: SetTime from `0x0055fa78` (time += frame delta
`0x00b33e9c`, kept at `0x00b39f18`); SetWindStrength(0, −1, −1) from
`0x005607d2` before Compute. Nothing reads +0, +0x20, +0x24 in the game; the
matrix array `0x00b42a10` (count) / `0x00b42a14` (pointer) is sized by
SetNumWindMatrices `0x0078bd90` and never written by tree code. Oracle
`spt-wind-strength`, models `general_wind_settings`, `set_wind_strength`.

## The FPU in the running games

- Direct3D: Oblivion's `NiDX9Renderer::Initialize` (`0x0076a1c0`) calls
  CreateDevice (slot 0x40 of the IDirect3D9 at `0x00b42154`). Its third
  argument is a flag word: 0x40 adds D3DCREATE_FPU_PRESERVE, 0x20 adds
  D3DCREATE_MULTITHREADED. The window code `0x00498340` passes
  `0x00b06c30`, 0x28 (or'ed with 4 when windowed), through `0x0076bd40`: so
  multithreaded, precision not preserved. Fallout 3 the same: `0x006b9fc0`
  passes `0x011047b8`, 0x29 (or'ed with 4), through `0x00d45b40` to
  `0x00d4af40`. (An earlier note here said neither flag is ever set.)
- Every instruction that loads a control word, by disassembling each
  function from its start: Oblivion has 112 functions that switch the
  rounding for a truncation and put the word back; the rest, and all 27 in
  Fallout 3, are the C runtime. `_controlfp_s` (Oblivion `0x0099e24f`,
  Fallout 3 `0x00d932b9`) is called with 53 bits at start-up only
  (`0x0099076f`; `0x00d7a9de`), and in Fallout 3 by number formatting
  (`0x00d9a985`), which restores it.
- Growth callers: Oblivion `0x0055f800` from `QueuedTreeModel` slot 1
  (`0x004346a0`, vtable `0x00a36c14`) and `TESObjectTREE` /
  `TESBoundTreeObject` slot 59 (`0x004b2980`); Fallout 3 `0x006ca880` from
  `QueuedTreeModel` slot 1 (`0x00642c40`) and `TESObjectTREE` slot 83
  (`0x00739290`). `bUseMultiThreadedTrees:BackgroundLoad` (Oblivion, value
  `0x00b0523c`, default 1) is registered but no code reads it.
- At 24 bits (`Emu.fpu_control = 0x007F`) growth changes in the last bits in
  both games (`re/work/obl_pc24_diff.py`: shrubazaleafa up to 4.3e-6,
  treescotchpineforest up to 1.2e-4); every shipped tree in
  `libspt_re/thread_precision.py`: 28 of 149 get other counts in Oblivion.
- Fallout 3 threads: CreateThread in `0x00405e70`, `0x009db2e0` (generic,
  entry `0x009db370`), `0x00a9a9f0` (Havok), `0x00b312b0` (task managers,
  entry `0x00b313b0`), `0x00b5f510`, `0x00b5f5c0`. Queued tasks' slot 1 is
  run from the task manager thread only (`0x00b31070` calls manager slot
  0x48; `0x00b2dc90` calls a plain function pointer, not a task). Per-frame
  LOD `0x006cea50` is reached from BSTreeNode's culling slots (`0x006d11c0`,
  `0x006d12c0`); whether culling ever runs on a rendering task thread wasn't
  settled. That function, the wind driver `0x006cb220`, the leaf wind
  matrices `0x00bad810` and the leaf mesh `0x006cd6a0` have no x87
  arithmetic, direct calls followed 3 to 5 deep, apart from the runtime's.
- Oblivion's C library maths (`cos` `0x00986000`, `pow` `0x00985b70`, …)
  take SSE2 routines (`0x009955a0`, `0x00993f20`) when `0x00baabdc` is set
  (by the runtime initialiser `0x0098c763` from a CPU check `0x0099cad7`:
  set on any SSE2 machine), MXCSR masks all exceptions and the x87 control
  word's low 7 bits are 0x7f (true at 53 and 24 bits). The emulator leaves
  it 0, so the oracles ran the x87 routines; with it set (and MXCSR 0x1f80)
  every file was checked against `spt-branches` and `spt-leaves`.

## Lead: the tree record's values in play (not finished)

After growth Oblivion's `0x00560b20`… (a function after the setup above)
reads INI settings `fTreeForceBranchDimming`, `fTreeForceLeafDimming`,
`fTreeForceCS`, `fTreeForceMinBudAngle`, `fTreeForceMaxBudAngle`,
`fTreeForceLLA` (`[SpeedTree]`, values at `0x00b12600`…`0x00b12628`, all
-1 by default) and `fTreeLODExponent` (`0x00b125f8`, 1.0). A value outside
0…1 falls back to the tree form's own (vtable slots 0x14c, 0x154, 0x134:
the TREE record's data, presumably its CNAM); a value in 0…1 then goes to
`0x007870e0` (inner +0x8c) or `0x00787100` (inner +0x88). Which file fields
those inner slots hold, and what reads them, isn't known: +0x88 is 0.05 in
obl/shrubazaleafa and 0.6 in obl/treescotchpineforest after loading, +0x8c
0 in both.
