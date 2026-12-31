# Tree shadows (Oblivion)

Spec: `docs/spec/tree-shadows.md`, and the hand-over in `docs/spec/spt-in-play.md`.
Oracles: `re/libspt_re/tree_shadows.py`, checked by
`re/tests/test_tree_shadows.py`. Fallout 3 wasn't looked at.

## Canopy shadow: the pattern

- `Textures\Trees\CanopyShadow.dds` (DXT1, 512 × 512, 10 mipmaps, in
  "Oblivion - Textures - Compressed.bsa"; mean about 124, from 0 to 255) is loaded by
  `0x0055fdf0` into `0x00b43108` and the tree manager +4. Callers:
  `0x004ce610` (the first tree that marks a mask) and `0x0066ecdd`. A white 16 × 16
  texture if it fails. Reloaded in `0x00560110`.
- Its offset `0x00b44ef8` / `0x00b44efc` is set in `0x0053ff90` (sky update, modes 2
  and 3) from the timer pointer `0x00b42d78` = `0x00405290`, called with (0, 1):
  the hour from the calendar `0x00b332e0` +0xc (value at +0x24, 12.0 when there
  is none) times 3600. `0x00986300` is sin, `0x00986000` cos.
- Size `0x00b44f04` from iCanopyShadowScale. fCanopyShadowGrassMult ends in
  `0x00b2d860`, used for grass constants in `0x007e9750`; grass is set up in
  `0x007e8e10`.
- Grass: GRASS2028 to 2035.vso (2032 on with a point light) with GRASS2004 and 2005.pso, chosen in
  `0x007e8e10` under the conditions of the branches. Setting `0x00b12638`, limited in `0x0055fa50`.
- The point light on grass, oracles in `re/libspt_re/grass_lamp.py`: passes chosen in `0x007c3240`
  (0xc without, 0xd with; 0x195 and 0x196 with high dynamic range), lamps counted by `0x007ed600`,
  the first taken by `0x007ed2a0`. bGrassPointLighting (`0x00b09b08`, 0) is copied to
  `0x00b43344` by `0x004ebda0` when grass is updated.
- `0x007e61c0` hands the lamp over: colour from the light's +0xec to the shader's +0x164, position
  through a matrix into the grass's space to `0x00b460a0`, then the radius (+0xf8) divided by the
  scale. It never reads the dimmer (+0xdc) or the scene light's fade (+0xd4), which trees multiply in
  at `0x007edcd0`. The attenuation texture is the trees' (`0x00b43110`).
- GRASS2030, 2031, 2034 and 2035 tilt the blade to the ground's normal, packed in the fractions of
  its position.

## Canopy shadow: the mask

- Per cell: 64 × 64, 8 bits (Direct3D format 50), extra data type 0xf in the cell's
  list (+0x28), found by `0x0041f9f0`, made and cleared by `0x004ce460`.
- No worldspace test. The cell's worldspace is at +0x50 (getter `0x004c9cf0`), and neither
  `0x004ce610` nor `0x004ce460` depends on it; only bit 0 of the cell's +0x24 (indoors)
  stops them. The executable doesn't contain the text NNAM in either byte
  order (all other WRLD fields searched for
  are there), and no WRLD record in Oblivion.esm (84) or Knights.esp (5) has that
  subrecord. Fallout 3 does have the test.
- `0x004ce610`, thiscall on the cell (x, y, z, radius, unused), marks it. Neighbours
  through `0x004ce540`. The place in the cell comes from `0x004c3030` on the
  land (`0x004ce3c0`). Random number `0x0047e0b0` (C `rand`, seeded with the
  time once).
- Its only caller is the end of `0x00441ef0` (base type 0x1e; BNAM at the record's
  +0x78 and +0x7c, both above 200; CNAM[5] at +0x6c through slot 0x15c, `0x004b9f30`;
  reference scale through slot 0xec). The product is cut to an integer and used
  unsigned, so negative numbers fail the 1024 test.
- `Oblivion.esm`, 142 tree records: 129 have both sizes above 200. Of these, 9 hold
  CNAM[5] = 0, 7 hold 0xcdcdcdc0 or 0xcdcdcdcd, one 0x02e9576c, and two 1150 and 1100.
  The rest go from 40 to 820. The 13 others are shrubs, 12 of them with 112.
- `0x004826f0`, thiscall on the loaded square (+0xc width, +0x10 cells, +0x14 and
  +0x18 the centre cell's corner), draws all masks into the target `0x00b4310c`.
  Target type 0xe: 256 × 256 (`0x007c0d10`). Area: corner `0x00b44ee8` / `0x00b44eec`,
  size `0x00b44ef4`. It clears bit 0x20 of `0x00b42f40` when no cell has a mask. The
  oracle runs it with no renderer (`0x00b350d8` = 0), which leaves after the area.
- It has a case for a mask of state 2 (a 64 × 64 noise texture, `0x004a41e0`), but
  only state 1 is ever set (`0x004ce4dc`, copied at `0x004286b7`).
- Redraw flag `0x00b06a28`: set at the end of `0x00444340`, at `0x00444cc8`, in
  `0x004425d0` and `0x0055f550`. The frame function `0x0040d4d0` tests it, outdoors
  only. Also redrawn from the console (`0x005103d2`) and the options menu
  (`0x005df248`) when bDoCanopyShadowPass (`0x00b06cbc`) changes. Nothing on the
  way from `0x00441ef0` sets it.
- Thread: `0x00441ef0` is called from `0x0043b000`, the last step (`0x004354a0`) of a tree's loading task.
  The main loop runs those steps in `0x00433590` (from `0x0040d8d8`, each picture, for
  iPostProcessMilliseconds) or while it waits for loading (`0x00434020`). Off the main thread
  `0x0043ae10` only queues a task.
- In the game (2026-12-30): the console command `SetLightingPasses psh` (`0x005101e0`) switches the pass and draws
  the mask again when it goes on. Tamriel, from cell (−8, 2) to (−8, 3), camera at 8300 looking 40° down,
  noon, clear, ten seconds' wait, then six pictures each: as the game left it, without the pass, and with it switched
  on again. With against without: round patches on the land, trunks darker inside them, leaves
  the same. Drawn again against as it was: patches only in the far cells just loaded.

## Canopy shadow: drawing

- Chosen in `0x0085ae20`: not `0x00b43074`, pattern loaded, bit 0x20, tier
  `0x00b42f48` above 1, property flag 0x2000 clear, size not 0, scene index (flags
  > > 28. not 1. Handed to `0x00856d60` and its siblings.
- Vertex constants: ShadowProj c28 from `0x007c8680` (world transform into
  `0x00b45560`, the scale alone in the last row, so it isn't in the rotation);
  ShadowProjData c32 = `0x00b44ee8`, ShadowProjTransform c33 = `0x00b44ef8`.
- STB2001, 2003 and 2015 use the position before wind, STB2005, 2007 and 2009 the one
  after. All SLS, PAR, SKIN and SM3 vertex shaders with ShadowProj and without Bones
  give the same coordinates (evaluated on one input each, packages 2 to 19).
- Samplers: `0x00801110` (sampler, addressing, filter). The branch passes are made in
  `0x00884d50`, 18 passes from `0x00b477b8`, in the order of STB2000 to STB2017.
  Filter mode 2 is linear for all three states (table `0x00b42100`, filled in
  `0x00762110`).

## Other objects' shadows

- Added at the end of `0x0085ae20` when `0x00405a80` says so (tier 3 and up, bit 0x10
  of `0x00b42f40`), one for each light of the object's list with +0xf4 set: 0x177
  ordinary, 0x178 skinned, 0x17a branches (STB2017 and SLS2076). Tiers 3 to 6 are
  packages 3 and up (`0x007dab80`).
- Its blending is at the tail of `0x00884d50`: source factor 9, destination 1; depth test,
  no depth write.
- Shadow lights are made for each caster in `0x007c6c30`, or for light objects in
  `0x007c7030`. Caster kinds `0x004e0cf0`: trees (0x1e) are kind 6. Only
  architecture (bDoStaticAndArchShadows, 0) and actors (bDoActorShadows, 1) can be
  turned on. The map is 256 texels (iShadowMapResolution), camera `0x007d46c0`.

## Property flag 0x80

- It means environment mapping. The only code found that sets it is `0x007da76c` in
  `0x007da220` (slot 0x58 of the general and both tree properties): set when the
  texturing property's apply mode (bits 1 to 3 of +0x18) is 3, "highlight".
- A tree's branches get a texturing property fresh from its constructor `0x007043b0`
  (in `0x00560ac0`, kept at the tree model's +0x34), whose mode is 2, "modulate".
  No code found changes it, so a tree never has the flag. The oracle
  runs the constructor, then the code that turns the mode into the flag.
- It leads to `0x0085a010`, which fades by the property's +0xa4.

## From billboard to grown tree

- `0x00444340` attaches the loaded square: `0x00483d60` (distant grid) if
  `0x004e9f40`, then `0x004441a0` for each cell (land), then `0x004d5bd0` for each
  cell in state 5, which hands each reference to `0x00438060`. In the oracle the first
  two are recorded, not run; `0x004d5bd0` runs. Taking billboards away inside `0x00483d60`
  is in `spt-billboard-cells`.
- `0x0043fed0` and `0x0043fd70` only keep the list of cells in memory.
- Savegames: `0x0046b600` (from TESObjectREFR's LoadGame `0x004e00f0`) reads the form
  flags when change bit 0 is set, and for references takes only the bits
  0x112860 from the file. 0x8000 (visible when distant) and 0x80000 (stand-in)
  aren't among them. A scan for the constants 0x8000 and 0xffff7fff found no
  other writer than the setter `0x004d6fe0`, whose two callers are in
  `distant-billboards.md`.

## The conditions, run

`re/libspt_re/shadow_conditions.py` runs what the sections above only read:

- Settings and card: `0x00406b00` to `0x00406b48` (start) and `0x0055fc72` (strength on grass). bDrawShadows
  `0x00b06cb4` is only read in the options menu; bShadowsOnGrass `0x00b06f14` in `0x004073d0`, which hides the
  grass while it gives characters' shadow lights to what they reach.
- Casters: the bits of `0x00b2c678` against the kind, in `0x007d2070`.
- Filtering: each sampler set-up ends with mode 2 of the table (`0x00771640`), whatever its last argument.
- The drawn mask: the camera is at (0, 0, 1) and looks at the origin with north up (`0x0070c340`).
- Lamps: `0x007ed2a0` skips a light whose object is hidden, one with +0xf4 = 1 (a shadow light) and one with
  +0x118 = 0xff. The count `0x007ed600` includes hidden ones.
