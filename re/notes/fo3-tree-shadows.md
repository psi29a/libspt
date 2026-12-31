# Fallout 3: shadows and trees

Spec: `docs/spec/fo3-tree-shadows.md`. Oracles:
`re/libspt_re/fo3_tree_shadows.py`, checked by
`re/tests/test_fo3_tree_shadows.py`. Fallout 3 only.

## The canopy shadow

- Attaching a reference to a cell: `0x006dd030`. The part from `0x006dd2b5` to
  `0x006dd342` handles trees: form type 0x25, both BNAM sizes over 200, CNAM's
  sixth value times the scale. A switch at `0x01105058` guards it.

- The stamp: `0x0074a170`; into a neighbouring cell `0x0074a750`, which
  `0x00707c50` finds. A cell's 64 × 64 L8 texture is made in `0x007418e0`.
  The loops compare unsigned, so a start below 0 ends them at once: that is
  why trees near the west and south edges leave no mark.

- Random numbers: `0x009da450`, a Mersenne Twister in shape, on the game's
  shared object from `0x00583a40`.

- WRLD's NNAM is at worldspace +0xd8. `0x008bfac0` handles a change of
  worldspace or interior: loads the canopy texture (`0x006cab20`, fixed path, else a
  white one) or drops it (`0x006ca380`) together with the mask map (`0x00608580`).

- The mask map: `0x00608780`; quad property `0x00b7c500`; target preset 0x16
  (`0x00b79810`) is 256 × 256. Without masks bit 0x20 of `0x0131a38c` is
  cleared. The frame routine `0x009b23a0` calls it only when `0x010ff878` is
  set, by a moved grid or purged cells.

- Settings: bDoCanopyShadowPass `0x011048ec`, iCanopyShadowScale's float copy
  `0x0131fcac`, fCanopyShadowGrassMult's `0x011ff770`. Console command `psh`
  is `0x007a5180`.

- The sway is at `0x006c5a51`, with tables `0x01325c20` and `0x01326420`. The
  time comes from callback `0x009b2320` and `0x009a7200`: the game hour times
  3600, not a running clock.

- The matrix the shaders get is built from `0x00b87636` to `0x00b87738` (also
  `0x00b8a090`, `0x00b933e0`): rotation and translation, with the scale
  only in w. That is the quirk with scaled trees.

- Conditions: in the lit pass chooser. Indoors `0x0131a3b6`, canopy texture
  `0x0131a55c`, card tier `0x0131a3a4` (at least 2), property flag bit 13, and
  the accumulator's byte +0x120, which must be neither 1 nor 3.
  `0x0131b470` gives bit 13 to each new property; only `0x008b3750` sets it,
  while the player's 3D is loaded.

- Tier and package: `0x00b68660` and `0x00ba3a70`. Tier 2 is package 2; every
  other package from 3 up has tier 3 or more.

- Seen in the game on 2026-12-27, set up as in [games-against-viewer.md](games-against-viewer.md):
  `cow oasis -3 28`, hour 12, time scale 0, the player at (-9300, 116000, 17900) looking 30°
  down to the north and to the south. With `iCanopyShadowScale` 512 against 0 in the ini
  file, 64 % and 78 % of the pixels are darker by more than 4 of 255, and 1 % brighter. A trunk
  from close by changed in 8 % of its pixels, which is too little to say anything about branches.

- `re/libspt_re/fo3_shadow_conditions.py` runs the conditions. The loaded square moves in `0x006decf0`. The strength is
  limited at `0x006cb5fc`. Bit 13 is given in `0x00b81100`.

- Filtering: the sampler set-up `0x00bfc9a0` ends with mode 6 of the table at `0x013281f0` (`0x00d5c880`) for every sampler with
  1 as last argument, which all branch passes have. `0x00d4b898` fills mode 6 from the card's caps bits 26 and 10
  (+0x2cc): 3, anisotropic, where the bit is set, else 2.

- The masks' quads: property `0x00b7c500` has 0x21 at +0x58, the number of its shader in `0x00b60400`, which makes it in
  `0x00be96b0`. `0x00beadd0` sets up all its samplers. `0x00b7c820` picks the pass (0x42 for a textured quad). No code of that shader
  calls `0x00d5c880` again to change the filter, as some others do.

## Actors' shadows

- `0x006dd342`: the reference's virtual slot 0x100 (is an actor) decides
  whether `0x00607510` and `0x00b6a760` make a shadow light. The player's is made
  elsewhere.
- Pass 0x234 is added in `0x00bffd90`, for each light in the property's list
  with +0xec set, at tier 3 or more with bit 0x10 of `0x0131a38c`. The
  property's flag 0x1000 also stops it, and so do the accumulator's
  +0x34 = 2 or some second-word flags for a property that doesn't blend.
- `0x00bcf360` and `0x00bd0fc0` drop shadow passes when accumulator +0x164 or
  +0x165 is set.
- Set-up `0x00c3fc53` to `0x00c3fcec`, applied by `0x00bfb660`. Shaders STB2019
  and SLS2152s3; the shadow map is on stage 6.
- Leaves: the list builder `0x00bb21a0` adds passes 0x3e and 0x3f only.

## Placed lights

`0x0076b160` puts form flag 0x200 on a placed LIGHT and hands it to
`0x00b6d600`; `0x00bc78a0` sets +0xec on the scene light. `0x00b6bbf0` gathers
the light's objects and `0x00bc6380` draws those whose shader has type 1 to 5 or
0x11 at +0x68. The branch shader's is 5 (`0x00be5b50`). The last two are run in the oracle; who calls
the setter wasn't followed.

## Property flags

- Names: `0x00b83be0`. Bit 7 is "environment mapping", bit 17 "eye
  environment mapping" (`0x00b83390` returns early for it), bit 13 "non-projective
  shadows", bit 12 "model-space normals", bit 0 specular, bit 1 skinned.
- Bit 7 is set by loading a model file (`0x00b84080` reads both flag words) and by
  the material conversion `0x00baa310`, from `0x00ba9a40` and `0x00ba9700`. A scan of
  the whole code section found no other place.
- A tree's branch property: `0x006cca30`, `0x00bb1820`, constructors
  `0x00bb10e0`, `0x00b81100`, `0x00b842d0`; later set-up `0x006cc210`. None
  sets it.

## The LOD's thread

- `0x006d12c0` and `0x006d11c0` (tree node vtable `0x00f66910`) reach
  `0x006d0540`, `0x006cea50` and `0x00c62800`, which chooses with `0x00c6eed0`. This is
  the node's update, not its culling as in Oblivion.
- The update comes from `0x0074fee0`, through `0x00609aa0` or `0x006e3a80`.
- `0x009b0740`, the frame routine, calls `0x006e3a80` itself only when the thread
  count `0x01105224` is 1. Else "AI Linear Task Thread" does (`0x007ff6f0`
  with 2, `0x007ff210` with 3 or more), made by `0x007ff9c0`.
- WinMain `0x009b31a0` sets the count to the number of processors and turns 1
  into 2 (`0x009b3295` to `0x009b32c1`, again `0x009b34e8`).
- `0x008bfac0`, a change of cell, also updates directly.
- `re/libspt_re/fo3_lod_thread.py` runs this. `0x00606d90` tests the tree's sphere against the six planes of the
  camera kept in `0x012240f0`.

## Growing on the main thread

Queued: `0x00642c40`. Straight away: `0x00739290`, from `0x00758a00` for a
TREE form without a loaded model. Both reach `0x006ca880`. How often the
second happens depends on what a game loads.
