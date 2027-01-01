# The engine around SpeedTree in play (Oblivion, research notes)

Addresses are Oblivion's unless marked. How each was found is in the text;
scratch scripts are in `re/work/` (not in git).

## One grown tree per TREE record

- `0x0055f800` (placed tree) → `0x0055ed30(out, form, seed)`: cache per form
  from `0x0055ec20` (map `0x0055e000`, vector of **one** model, `*puVar4 = 1`).
  The loop at `0x55eda5` runs while index < 1 (`cmp eax, 1` at `0x55ee34`):
  slot empty → build a new model (`0x00560960`, 0x58 bytes); slot holds a
  model whose seed (model +0x48) equals the wanted seed → share it;
  otherwise → **share the existing model anyway** (`0x55ee1d`). So every
  reference of one TREE form shows the tree grown for the first reference
  that asked, whatever its own seed.
- Fallout 3: `0x006cae90` (critical section `0x01224124`), one slot per form
  (`0x006cafe0`), seed compared at model +0x40 (`piVar7[0x10]`), mismatch →
  the existing model. Same rule.
- Record loader `0x004bad20` (TESObjectTREE, vtable `0x00a44fb4`): CNAM 32
  bytes → form +0x58…+0x77; BNAM 8 bytes → +0x78; SNAM → seed list +0x48
  (zero seeds skipped, `cmp [edi], 0` at `0x4baed3`); ICON → +0x3c (leaf
  texture, string at +0x40); MODL → +0x24.
- Getters (vtable slots): 0x134 +0x58, 0x13c +0x5c, 0x144 +0x60, 0x14c +0x64,
  0x154 +0x68, 0x15c +0x6c (`fild`: an int), 0x164 +0x70, 0x16c +0x74.

## The record's values (`0x00560ac0`, BSTreeModel slot 3, before Compute)

`0x00560600` calls slot 3 (`*param_1 + 0xc`) before `Compute` (`0x0078cca0`),
so these apply to growth. INI settings (`[SpeedTree]`, value then name
pointer): fTreeForceLLA `0x00b12600`, fTreeForceCS `0x00b12608`,
fTreeForceBranchDimming `0x00b12610`, fTreeForceLeafDimming `0x00b12618`,
fTreeForceMinBudAngle `0x00b12620`, fTreeForceMaxBudAngle `0x00b12628`, all
−1; fTreeLODExponent `0x00b125f8` (1.0). 90.0 at `0x00a430cc`.

| Setting | Else from | Valid | Goes to | Effect |
| -- | -- | -- | -- | -- |
| fTreeForceBranchDimming | CNAM[3] (+0x64) | 0…1 | inner +0x8c (`0x007870e0`) | branch colours (below) |
| fTreeForceLeafDimming | CNAM[4] (+0x68) | 0…1 | inner +0x88 (`0x00787100`) = field 3010 | leaf shading |
| fTreeForceCS | CNAM[0] (+0x58) | ≥ 0 | model +0x44 → STLSPData +0xc → c17.y | leaf normal bend |
| fTreeForceMin/MaxBudAngle | CNAM[1], CNAM[2] (+0x5c, +0x60) | 0 ≤ min ≤ max ≤ 90, both read from the record if either INI value is out | inner +0xb4, +0xb8 (`0x00787160`, `0x00787180`) | none: nothing reads them |

Leaf data object = inner +0x84 (`[0x00b429b8]`): +0 3009, +4 3010, +8 branch
dimming (no file field, 0), +0xc 3008, +0x20 3007, +0x24 3000, +0x28 3002,
+0x2c 3001, +0x30/+0x34 the two angles. Found with Unicorn write and read
hooks (`re/work/inner_writes.py`, `inner_reads.py`, `who_reads.py`): during
Compute and every geometry, wind, lighting and LOD call the oracles make,
+0xb4/+0xb8 are never read; +0x8c is read only in the ring builder; +0x88
at `0x791c34` (leaf shading).

fTreeForceLLA and fTreeLODExponent: referenced only by their registration
(`0x009f9211`, `0x009f91b1`) and static init; never read. fTreeWindVariance
(game setting `0x00b39e20`, default 0.05 from `0x00a43328`): same.

Then the slot loads textures: `Textures\Trees\Branches\` + the 2000 name with
its extension replaced by `dds`; `Textures\Trees\Leaves\` + the form's ICON;
and a third (composite) through `0x004b9c40`.

## Branch colours (ring builder `0x0078feb0`)

Colour per ring = d · s + (1 − d), d = inner +0x8c, s = ((1 − p) · x + p),
squared when the ring's level (arg 11) is 0; constant 1 when
`[0x00b429b8]` is null. x = the section's x (arg 3), p = arg 4:

- level > 0: the branch's position factor (generator arg 6);
- trunk, first section: 0 (`0x792e41` stores 0, `eax` = level);
- trunk, later sections (`0x793409`…): 1 when x < 6010 of level 0 (the
  fcompp at `0x79341f`, unordered also gives 1), else 6010 · (−1, double at
  `0x00a3d360`) / (1 − 6010).
  Packed with alpha 1 through `0x00796230` → `0x007944c0` into mesh +0x58;
  handed out as branch geometry word 5. Checked on all 149 files with d = 0.5
  and 0.15 (`re/work/branch_dim_all.py`): 298 of 298 equal.

The engine's branch mesh (`0x005616f0`, BSTreeModel) builds NiTriStripsData
(`0x00719cb0`) with no colour array, and no branch shader declares a colour
input. An earlier note concluded from that that branch dimming changes nothing on
screen; that was wrong. The loop `0x00561f58` puts the green byte of geometry
word 5 (`[esp+0xe8]`) / 255 into the third blend number, next to words 12 and 13
(Fallout 3 `0x006cd150`). The STB vertex shaders that go with a textured pass
write it to oD0 (`mad oD0, v5.z, …`; STB1006 reads it as v2.z), and
SLS2000, SLS2015 (F3 SLS2000, SLS2017) multiply the texture by v0 when
Toggles.x > 0. `0x0085bea0` / F3 `0x00c3af80` always set that to 1. Checked apart
from tree-lighting.md, with the same result. It also
replaces NaN normals (the `__isnan` loop) with `0x00b258e8` = (0, 0, 1)
(NiPoint3 in .data).

## Engine wind driver (`0x0055e060`, from `0x0055fa50` each frame)

Not SpeedTreeRT code: it sits with the game's tree manager, reads game
settings and the weather's wind speed (tree manager +0x1c), and builds
matrices with D3DX.

Per frame (`0x0055fa50`): time += frame delta (`0x00b33e9c`), SetTime; SetCamera
(`0x0078d140`) with the camera position (+0x88…) and −(+0x64, +0x70, +0x7c);
the wind speed from the sky (`0x00b333a0` +0x5c → +0xc0, 0 inside); then:

For i in 0…3:

1. phase[i] (`0x00b39f00`) = rounded(phase[i] + dt); if speed ≠ 0:
   phase[i] = rounded(phase[i] · prevSpeed / speed) (prevSpeed `0x00b39f10`,
   set to the speed on the first call and after the loop).
2. w = rounded(speed · 20.0) (double `0x00a46e48`).
3. a = sin(rounded(rounded(F[i][0] · w) · phase[i])), b =
   cos(rounded(rounded(F[i][1] · w) · phase[i])) (CRT sin `0x00986300`, cos
   `0x00986000`), F at `0x00b12538`: (0.15, 0.17), (0.25, 0.15), (0.19,
   0.05), (0.15, 0.22).
4. i = 2: sum = |a| + |b| (float steps).
5. `0x007f1760(i, A · a, A · b)` with A = rounded(speed · 0.61) (double
   `0x00a65198`): D3DXMatrixRotationYawPitchRoll(yaw, pitch, 0), transposed,
   stored at `0x00b467b8` + 64 i ("WindMatrices", c18…c33 for leaves and
   fronds, c38… for branches).

Then `0x007f0210(rockAmount, rustleAmount, rockStep, rustleStep)`:
rockAmount = ((1 − RAS) + RAS · sum · 0.5) · speed → `0x00b46778`;
rustleAmount = (RuAS · sum · 0.5 + (1 − RuAS)) · speed → `0x00b46788`;
rock time `0x00b4672c` += RTS · dt · (RSS · sum · 0.5 + (1 − RSS));
rustle time `0x00b46730` += dt · RuTS · (sum · RuSS · 0.5 + (1 − RuSS)).
Game settings (`0x009f8f80`…`0x009f90b0`, value at the address):
fLeafRockTimeScale `0x00b39e28` (2.0), fLeafRustleTimeScale `0x00b39e30`
(0.5), fLeafRockSpeedSwayInfluence `0x00b39e38` (1), fLeafRustleSpeedSway…
`0x00b39e40` (1), fLeafRockAmountSway… `0x00b39e48` (1), fLeafRustleAmountSway…
`0x00b39e50` (1). Those are the executable's; `Oblivion.esm` overrides all six (directional-light.md). The exact x87 order is in the disassembly at `0x55e1af`.

## Leaf shader (`SpeedTreeLeafShader`, `0x007f0250`…, data `STLSPData`)

Constant registration `0x007f0840`…`0x007f09bc` (+ `0x007f16f0`): c0–3
WorldViewProjTranspose, c5 Ambient, c6/c7 Diff colours, c8 FogParam, c9
FogColor, c10 Tree Dimmer (`0x00b42ea8`, only when `0x00b43070`), c11–c16
"grouped constants" from `0x00b46738` (6 registers: LightVector, LightPos,
BillboardRight `0x00b46758`, BillboardUp `0x00b46768`, RockParams
`0x00b46778`, RustleParams `0x00b46788`), c17 TreeData `0x00b467a0`, c18–c33
WindMatrices `0x00b467b8`, c34–c81 leaf data (48 registers, copied per draw
from STLSPData).

STLSPData (`0x007f1810`, RTTI `.?AVSTLSPData@@`, built in `0x005622b0`): +0xc
model +0x44 (CS), +0x10 wind settings +0x3c (field 21000, reader
`0x78e1bd`), +0x14 +0x40 (21001, `0x78e1a7`), +0x18 form slot 0x164 (CNAM[6],
rock speed), +0x1c slot 0x16c (CNAM[7], rustle speed), 0x300-byte leaf table
(48 vec4) filled per frame by `0x007f18a0` from SpeedTree's
GetLeafBillboardTable (`0x0078c280` → `0x00798300`) in `0x00560220`.

Per draw (`0x007f0bc0`): `0x00b4677c` = STLSPData +0x18 · rock time,
`0x00b4678c` = +0x1c · rustle time, `0x00b46780` = +0x14, `0x00b46790` = +0x10,
`0x00b467a4` = +0xc. So c15 = (rockAmount, rockSpeed · rockTime, 21001, 0),
c16 = (rustleAmount, rustleSpeed · rustleTime, 21000, 0), c17 = (0, CS, 0, 0).

Leaf vertices (`0x005622b0`, per leaf LOD): GetGeometry(leaves, LOD); four
vertices per leaf, all at the leaf centre, same normal; texture coordinates
from the card (reversed when the tree has two leaf maps with different
textures, `bVar7`); blend = (wind weight, 4 · wind matrix byte, (corner +
4 · entry) + shade, size[LOD]); corner k runs 2, 3, 0, 1; shade = colour
byte 1 / 255 (`0x00a3ddd8`), 1.0 replaced by `0x00a65520`; size[LOD] = 1 +
LOD · inner +0x24 (`0x0078a740`, GetLeafLodSizeAdjustments). Indices per
leaf: u+3, u+1, u+2, u, u+1, u+3.

Shaders: `Data\Shaders\shaderpackage0NN.sdp` (count, then 256-byte name,
size, D3D9 bytecode). Disassembled with vkd3d-shader
(`re/work/d3dasm.py`, `re/work/dump_st.py`), interpreted by
`re/work/vsinterp.py`. STLEAF000.vso (package 010–019): rock =
c15.x · c15.z · sin(π (v3.z / 48 + c15.y)); rustle likewise with c16. The
corner c = v3.w · leafdata[round(v3.z)]; offset = (cos r · c.y − sin r ·
c.z) · R′ + (sin r · c.y + cos r · c.z) · U′, R′, U′ = BillboardRight, Up with
their x, y turned by the rustle angle; position = v0 + offset; then
position + (W[v3.y] · position − position) · v3.x. Normal = normalise(
normalise(c) · c17.y + v1); light = clamp(n · c11) · c6 · c10.x + c5,
times frac(v3.z) (the shade). Checked against `re/work/leaf_vs_check.py`
to the shader's sine approximation (5e-7).

Branch vertex shader (STB2000.vso): position + (W[floor(v5.y)] · position −
position) · v5.x; no colour input. Frond shaders take a colour.

Card index, not entry: the engine's per-leaf byte is the GetGeometry leaf
table word 5 (card = groups · entry + group); the corner table is
`[tree+8]` (`0x0078c280` → `0x00798300`: memcpy of [obj+0x10] for
[obj+0x1c] · [obj+8] · 0x80 bytes), written by `0x00798c0d`… during the
leaf GetGeometry, and is the LOD-0 corners (S = 1) for every card whatever
LOD was asked (checked at LODs 0, 1, 2). 48 registers = 12 cards = the
games' group rule (2 groups for ≤ 3 maps, else 1).

The address register: vs_1_1 `mov a0.x` floors; Fallout 3's vs_2_0 does
`frc` + `add` before `mova` (round), i.e. floor as well. So the shade h
(at most 254/255) never moves the corner index.

The replacement is no cap: Oblivion compares colour byte 1 / 255 with 1.0
and takes 0.99 (`0x00a65520`) only when it isn't less; Fallout 3 the same at
`0x006cdc3e` (divss, comiss with `0x00f3ccfc` = 1.0). So 253 and 254 pass. An
earlier spec said "capped at 0.99"; `spt-leaf-drawing` was right.
`leaf_textures.py` sweeps all 256 (`spt-leaf-shades`).

Fallout 3: leaf mesh builder `0x006cd6a0` (same packing; 0.99 at
`0x00f63f50` when the shade ≥ 1). Record values `0x006cbaa0` (same rule;
form slots 0x1ac branch dimming, 0x1b4 leaf dimming, 0x194 CS, 0x19c/0x1a4
angles; INI values `0x01105114`, `0x01105120`, `0x01105108`, `0x0110512c`,
`0x01105138`; 90 at `0x00f668a8`). fTreeForceLLA and fTreeLODExponent have
no code references. Wind driver `0x006cb220`: same as Oblivion but sin and
cos come from 512-entry tables `0x01325c20` / `0x01326420` filled by
`0x00cacc80` (u += 0.012271846644580364 as float, sin/cos in double,
stored as float), index = cvttss2si(((speed · 20) · F) · phase · 81.4873…)
& 0x1ff, SSE single precision; |x| by `andps 0x7fffffff`. Matrices
`0x00bac180` (D3DX, same), leaf values `0x00bad810` (globals `0x013203b0`,
`0x013203c0`, `0x01320360`, `0x01320364`). Game settings at `0x01105084`…
(value at +4 after a vtable, name at +8): same names and defaults.

Pixel shaders (Oblivion): STLEAF2000.pso = texture.rgb · t1.rgb, alpha =
texture alpha; STLEAF2001.pso adds fog lerp with t2. Branch STB100x.pso:
the game's ambient / normal-map diffuse / point-light passes (BaseMap,
NormalMap, attenuation maps). STB2000.vso: wind as for leaves, no colour.

Distant billboard (`0x004ba780`, from LOD-land code `0x00437600`,
`0x00437e60`): built when not (0 < BNAM[0] ≤ 200, double `0x00a37478`) and
not (0 < BNAM[1] ≤ 350, `0x00a44f64`); quad `0x004ba3c0`: h = BNAM[1], or
1400 (`0x00a451d0`) when ≤ 0; vertices (−h/2, 0, 0), (−h/2, up h), (h/2,
up h), (h/2, 0, 0) with "up" z or y by a flag; normals (0, 1, 0); texture
coordinates (1, 1), (1, 0), (0, 0), (0, 1). Texture `0x004b9c40`:
"Textures\\Trees\\Billboards" + the MODL path up to its '.', + ".dds"
(Oblivion's MODL paths start with '', e.g. `\Dbush16.spt`).

Canopy shadow: `Data\Textures\Trees\CanopyShadow.dds` loaded by
`0x0055fdf0` / `0x00560110` for the land, grass and branches
(iCanopyShadowScale `0x00b12630` 512, fCanopyShadowGrassMult `0x00b12638` 1.0,
copied each frame in `0x0055fa50`): `tree-shadows.md`.

Per-frame LOD (`0x00560220`, BSTreeModel slot 1): SetCamera from the node
(+0x88…), ComputeLodLevel (`0x0078bfb0`) then GetLodLevel unless
bForceFullLOD (`0x00b125f0`, copied to the tree manager +0x23 at
`0x0055e8a8`), which sets LOD 1.0 (`0x0078c110`); then GetLodValues
(`0x00787dc0`) for per-LOD alphas (vtable 0xd0, 0xd4 of the node).

CNAM[5] (int, getter `0x004b9f30`, slot 0x15c): the canopy shadow's radius in
Oblivion, called in `0x00441ef0` (`tree-shadows.md`). Many records hold 0xcdcdcdcd there
(uninitialised in the editor). The call through slot 0x15c at `0x005ed845` is on
another class's object. An earlier version of this note missed the first one.

## Collision in practice

`0x00565510` (from the node builder `0x005610c0`) is the only caller of the
collision count `0x00787d90` and runs only when bTreeTops:HAVOK
(`0x00b1274c`) is 1; it is 0 in the exe and in Oblivion_default.ini, and
Fallout 3 (`0x0110517c`, `0x006cf9f0`) the same. One object: sphere
(`0x00532090` radius, wrapped in a transform `0x00563af0`), capsule
(`0x00563bb0`), box (`0x00564bf0`, transform). Several: spheres only, others
skipped with "Multiple bounding volumes around a tree must all be spheres."
(Fallout 3 silently), into bhkMultiSphereShape (`0x00563a30` →
`0x008b76e0`). Scale `local_108` = fTreeSizeConversion · reference scale,
times 0.1428767293691635 (`0x00a39088`; Fallout 3 float `0x00f410f0`).

fLODMultTrees: Fallout 3's exe default 1.2 (`0x011ff6f4`), Fallout_default.ini
0.5; the quality presets don't set it.

### The trunk's capsule

Oblivion / Fallout 3. Measured in the branch generator (`0x00792dbd`,
`0x00792dcf` / `0x00c7baac`, `0x00c7babc`), read by `0x00787140` (height) and
`0x00787120` (thickness) / `0x00c64940`, `0x00c64960`, kept in the tree's
model at +0x50, +0x54 / +0x48, +0x4c. Loader `0x005636e0` / `0x006cd3c0`
looks for the NIF, then makes the capsule with `0x008afdc0` / `0x009f2460`
(material 9, layer 9, friction 0.6) if the height passes 64 (`0x00a56670` /
`0x00f62dac`). Node builder `0x005610c0` / `0x006cc210` makes a new one when
the reference's scale isn't 1; `0x005640e0` falls back to the loader's body
when it gets none, which is how low trees use their NIF.

In-game walks, all in the spec's table: one interior room with a lane per
tree, object 400 units ahead, 4 s of walking (3 s for the first oak, birch
and redwood). The raised sapling is a local copy with the trunk's 6010 times
1.02; the birch with a NIF is a copy of the file under a new name with the
cottonwood's NIF beside it. Fallout 3 in the same kind of room; its column
is static `0x0007e2fb`. The archive check is `0x00c50340` with flags 6 and type 1, before
the load at `0x00b2c110`; in it (`0x00c506b0`) the flags drop to 0, and loose files count,
only when the byte `0x01200665` is set. It is 1 in the executable, and the INI sets it to 0.

Leaning trees were walked into the same way, with the reference's *x* angle at ±30° or its *y* angle at
±60°. Only watched: how the body gets the reference's rotation wasn't read in the code.

The 17 NIFs were read straight from the two `Meshes` archives: block types from the header, vertices
found by their counts (the triangles' largest index is the vertex count less one), the body by its
default limits. The cottonwood's mesh against a player of radius 23.2 and height 128 stops them at 316.9
upright, 226.9 leaning toward them and 350.8 leaning away without the body's translation, and at 325.5, 234.3 and
368.3 with it times 7. Measured: 320.0, 225.5 and 366.3. The player's real shape isn't known, so this doesn't
decide it. A copy of the NIF with a large translation, walked into in the test room, would.

## Branch lighting

SpeedTreeBranchShader (vtable `0x00a9459c`) derives from ShadowLightShader
(RTTI hierarchy: BSShader, NiD3DDefaultShader …): the general per-pixel
lighting. Its own shaders are STB1%03i.vso/.pso (`0x00810491`, `0x00810881`)
and STB2%03i.vso (`0x00810583`); the STB2 vertex shaders pair with the
general lighting pixel shaders. Oblivion's tree code loads only the branch
texture (`0x00560ac0`). The tree node builder (`0x005610c0`) passes the
branch geometry to the general set-up `0x007b8940` → `0x007b7fc0`, which
loads normal maps in `0x007d1920` / `0x007d8160` through the name helper
`0x007b4160` (strip the extension, cut at the last '\_' after the last '',
add the suffix "\_n" at `0x00a3cf00` and the extension; "Data" prefix
unless the path starts '', has ':' second, or starts "data"). "%s_n.dds"
(`0x0046ff20`) is only face/hair preloading.
Fallout 3 loads the base texture and its "\_n" normal map (`0x006cbaa0`,
suffix `0x00f46638`). Fallout 3's classes: SpeedTreeShaderPPLightingProperty,
SpeedTreeBranchShaderProperty.

## Fallout 3 distant trees

TreeTypes.lst reader `0x005c3ec0` (count, 32-byte records into the array
`0x010fd810`, count `0x010fd814`, per-type mesh `0x005c42a0`); atlas
TreeSwampLOD.dds when the worldspace name starts "DLC4", else
TreeDeadLOD.dds. Block file: BGSDistantTreeBlock ctor `0x005c2b20` (path
"Data\\Meshes\\Landscape\\LOD%s\\Trees%s.Level%i.X%i.Y%i.DTL"), load task
BGSDistantTreeBlockLoadTask (vtable `0x00f4b814`), reader `0x005c5480`:
count, then (type, count, 32-byte trees) per group, each to `0x005c3730`
(types by position, `param_2 < count`; +0x18 overwritten with the group,
+0x1c the hidden flag). Hide by form ID: `0x005c53c0`, `0x005c5340` (callers
`0x005c7a90`, `0x005c7d50`). Instance constants `0x00b80220`: (x, y, z,
scale or 0 when hidden) and (cos rot, sin rot) (cos `0x00d8a1b0`, sin
`0x00d8a370`). Shaders DISTTREE.vso / .pso / DISTTREESil.pso
(BSDistantTreeShader). Mesh: two crossed quads, half width = width · 0.5
(`0x00f3ed74`), corners and texture coordinates as in the spec, indices
(0, 1, 2), (1, 3, 2), per-vertex instance index = vertex / 8.

## Threads (Oblivion)

Device: `0x00498340` creates the window (CreateWindowExA) then calls
`0x0076bd40` → `0x0076a1c0`; called from start-up `0x004052f0`. Threads
(CreateThread at `0x00410e55`, `0x00430e5a`, `0x0047cffb`, `0x008bafb7`):
`0x00430de0` runs the thread object's slot 1; BSTaskManagerThread (vtable
`0x00a36460`) slot 1 `0x00433bc0` pops IO tasks and calls IOManager
(vtable `0x00a365ac`) slot 16 `0x00434350` = task slot 1 (Run).
QueuedTreeModel (vtable `0x00a36c14`, made by `0x004376a0` via
`0x0043b780`) slot 1 `0x004346a0` → `0x0055f800`. TESObjectTREE slot 59
(`0x004b2980`) → `0x0055f800`, which first checks the tree manager's cache.
`0x00433bc0` is the only caller of slot 16, so no other thread runs a queued
task. The per-frame tree manager `0x0055fa50` is called from the main loop
`0x0040d800` and menus; LOD and cards `0x00560220` from the tree node's
culling (`0x00563eb0`, `0x00563f20`).
No fldcw or \_controlfp in these threads; iBackgroundLoadTreeMilliseconds
(in the INI) has no string in the exe; bUseMultiThreadedTrees is never read.

## Wind over time, leaf meshes and rotation (oracles `wind_driver.py`, `leaf_drawing.py`)

Wind driver: the phases, the previous speed and the leaf times are in
zero-filled data and only the driver writes them, so they start at 0
(previous speed: the first frame's, by a first-call flag). Fallout 3's
driver is `0x006cb220` (camera, paused), its manager from `0x006cada0`, speed
at +0x14, delta `0x0123db7c`, previous speed `0x01224174` (first-call guard
`0x01224178`), phases `0x0122417c`. The matrix call is replaced and its two
angles recorded. Oblivion's `0x00a65198` holds the float 0.61 widened to
double.

Leaf mesh builders `0x005622b0` and `0x006cd6a0` run whole; the mesh classes
are replaced where they take the arrays: NiTriShapeData `0x0071fb40` /
`0x00c9e000`, the leaf geometry `0x007f1960` / `0x00bb1e10` (its second
argument holds the blend data at +8 and the count at +0xc). The texture
names come from `0x0078a890` / `0x00c64520`. The compare is a plain byte
compare of every pair. Field 8004 is set to 0 in the file first, as the
games' setup does; without it there are no normals and the builder reads a
null pointer.

Card corners: `0x007f18a0` and `0x00bb1be0` copy at most 0xc0 floats and
clear the rest.

Camera vectors: Oblivion's `0x007f1170` copies the camera's world rotation
columns (`0x00b43124` +0x68, +0x74, +0x80 up; +0x6c, +0x78, +0x84 right) to
`0x00b46768` and `0x00b46758`; Fallout 3's copy at `0x00bad1a1` does the same
from `0x0131a3e8` (+0x6c… and +0x70…) to `0x013203a0` and `0x01320390`. Nothing else
writes them. Only the light goes through the inverse world matrix
(`0x007f0100`). The leaf shaders use both before ModelViewProj.

A reference's node: `0x004e4080` writes position (+0x54), rotation (+0x30,
from `0x004d7af0`: angles x, y, z) and scale (+0x60) for every form type; its
tree checks (form type 0x1e) don't touch these.

## Rules per tree (oracles `play_rules.py`, `fo3_play.py`)

LOD level: Oblivion `0x007a2440` (camera `0x00b429ac`; in the inner tree:
level +0x14, far +0x40, near +0x44), Fallout 3 `0x00c6eed0` (camera
`0x01324ee8`, far +0x3c, near +0x40). Seed choice: `0x004ba060` /
`0x004ba2a0`, random number `0x0047df80`; Fallout 3 `0x0076f030` /
`0x0076ef40`, random number `0x009da450`. A reference's byte XSED is read at
`0x00425b83` and, in Fallout 3, `0x005d5c2f`; both also take a field of four
bytes and keep the lowest. Billboard or not: `0x004ba780`, its
mesh `0x004ba3c0`. Distant tree mesh `0x005c42a0`, its instance constants
`0x00b80220` (c9, c10 of DISTTREE.vso, which also has the fog power).

Fallout 3's tree set-up is `0x006ce730`; leaf groups `0x00c66aa0`; size read
and written by `0x00c64930` / `0x00c66ea0`; branch lighting and wind
`0x00c66050` / `0x00c65f40`, `0x00c66540`; leaf wind `0x00c667b0`,
`0x00c66430`, `0x00c66690`; dimming `0x00c65f20` (branch), `0x00c66670`
(leaf). It divides by the number of wind matrices (`0x01324ea4`), so the
oracle sets four through `0x00c668c0`.

## Physics shapes (oracle `physics_shapes.py`)

Builders `0x00565510` and `0x006cf9f0`, stopped where the numbers go to the
physics engine. fTreeSizeConversion (`0x00b39e18`, `0x01105078`) is filled by
start-up code that the emulator doesn't run: the oracle sets 10. Object lists
`0x00789d40` / `0x00c634f0`. Only a capsule's top depends on the x87's
precision.

## Record rules (oracle `record_rules.py`)

`0x00560ac0` and `0x006cbaa0` run whole, with the setters, the header reader
(`0x0078a890`, `0x00c64520`) and the texture requests (`0x00442890`; Fallout 3
`0x006dd9a0` and slot 0x94 of a texture set) replaced. The branch's folder is cut
by the header reader, which the oracle replaces. Normal map names: `0x007b4160`,
`0x00b606a0`. Shared trees: `0x0055ed30` and `0x006cae90` with their own maps,
only the new tree (`0x00560960`, `0x006cb6f0`) made by the oracle.

## Rock and rustle, rechecked

The names follow the shaders' constant tables (RockParams c15, RustleParams
c16). Oblivion: 21001 → inner +0x40 → STLSPData +0x14 → `0x00b46780` (c15.z);
21000 → +0x3c → +0x10 → `0x00b46790` (c16.z), stored at `0x007f0eb5` and
`0x007f0eca`. Fallout 3 the same: reader `0x00c6503c`, leaf data `0x006cda0b` and
`0x006cda1a`, globals `0x013203b8` (rock) and `0x013203c8` (rustle) at
`0x00bad4dd` and `0x00bad4f4`. The editor's names are the other way round.
