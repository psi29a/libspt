# Tree lighting

Spec: `docs/spec/tree-lighting.md`. Oracles: `re/libspt_re/tree_shaders.py`,
checked by `re/tests/test_tree_shaders.py`; the interpreter is
`re/libspt_re/pixel_shaders.py`. Oblivion first, Fallout 3 (F3) second.

## Packages

- Card tier `0x007b45f0` / F3 `0x00b68660`; package from tier `0x007dab80` /
  F3 `0x00ba3a70`. Tier global `0x00b42f48` / `0x0131a3a4`. Tier 7 (9, 18, 19)
  is never written.
- HDR flag `0x00b43070` / `0x0131a3d0`, half-float filtering `0x00b43071` /
  `0x0131a3d1`, long shaders `0x00b42ea5` / `0x0131a14b`.
- The caller cuts the slot count to 96 if the card has fewer than 32 pixel
  shader 2.x temporaries (not in the oracle).
- Identical Oblivion packages: 3 = 6, 5 = 8, 10 = 14, 11 = 15. F3: 10 = 11,
  12 = 13, 14 = 15, 16 = 17, 18 = 19. New Vegas's 16 files equal F3's (`cmp`).
- `RendererInfo.txt` is written in F3 `0x006b9fc0`.

## Branches

- Branch shader vtable `0x00a9459c`, passes `0x00884d50` (model 2),
  `0x00883260` (model 1), dispatch `0x0080f280`. F3 vtable starts `0x0101888c`,
  passes `0x00c3ce00`, dispatch `0x00be5ea0`.
- Pixel shaders come from the general table: `0x00b45144` + 4 · n / F3
  `0x0131e908`. Pairs are in `tree_shaders.py`. STB2017 goes with SLS2076 and F3
  STB2019 with SLS2152 (other objects' shadows, not evaluated).
- STB2011 would need SLS2024: no Oblivion package has it. Pass 0xdf is only
  picked in `0x008588e0`, and `0x0085ae20` skips that call when there are both a
  light and a canopy shadow.
- With two or more point lights the texture pass is 0x10b (`0x00853970`, tree
  flag set): STB1006.vso and .pso. STB1009 draws fog alone.
- List builder `0x0085ae20` / F3 `0x00bffd90`.
- Shade: vertex fill loop `0x00561f52` to `0x00561fe6` / F3 `0x006cd150` to
  `0x006cd1b1`, the colour's second byte over 255 as the third blend number.
  Toggles set in `0x0085bea0` / F3 `0x00c3af80`: (1, fogged, glossiness or 30,
  F3 alpha reference).
- Glossiness: the default material (`0x00b3faa4` / F3 `0x013259ec`) fills an
  empty property state in `0x007317b0` / F3 around `0x00cbed2a`; its
  constructor (`0x007095a0` / F3 `0x00ca4fa0`) sets 4. The 30 is only for a null
  material.
- Oblivion's tree manager also keeps a material (`0x0055e960`, coloured in
  `0x0055fa50`); no code found attaches it to a tree. F3 makes one at
  `0x006c9d9a`, not traced further. Neither sets a glossiness, so 4 holds
  either way.
- F3 light constants `0x00b7d920`; sun dimmer global `0x0131a3d8`.
- F3 highlight fade `0x00b835a0`: property +0x20 bit 0 (highlights), +0x34
  distance; start `0x0131a400`, end `0x0131a404`. Written from the settings
  `0x01104ce8` (start; the static initialiser `0x00530720` copies the default
  `0x01104d00` = 500 into it) and `0x01104cf4` (range) at `0x006badd6` and by
  the options menu `0x0096ff60`. `0x00b80400` prints it as "specular lod",
  which confirms the meaning.
- `0x00b7d920` asks for it when the property's type (+0x1c) is 7 to 11; the
  branch property's is 9 (`0x00bb1760`). For the sun it goes to `0x0131b0ac`,
  which `0x00b89cf0` copies to `0x0131fb9c`: the fourth number of the vertex
  shader's LightData (c25), handed on in oT1.w. In passes 0x154 to 0x177 it
  multiplies the colour instead, for every light.
- The distance: `0x00b81d90` (property slot 0xa0), bounding sphere at geometry
  +0x20, camera position at scene +0x1f0, times the accumulator's camera
  (+0x8) +0x110, the NiCamera level-of-detail factor (1 in the constructor
  `0x00c8fdb0`). No writer among the `+0x110` stores is a camera's.
- F3's list builder (`0x00bffd90`) compares the distance only with the end, and
  not at all when that is 0. No test for a fade of exactly 1, unlike Oblivion's.
  It is slot 0x110 of the branch property's vtable (`0x01016c38`, installed at
  `0x00bb17b8`). `spt-fo3-highlight-passes` runs it and records the numbers given
  to `0x00b84f70`, which adds a pass: 0x9f and 0xb5 (no and one point light)
  become 0x108 and 0x11f from the end on, and 0x15f and 0x171 go.
- F3 alpha reference: Toggles (`0x0131b180`, c27).w. `0x00b87430` sets it from
  the alpha property (threshold / 255 with the test on, 1/256 with blending,
  else 0), then the branch shader's `0x00be6630` calls its own `0x00c3af80`
  and uploads again. That one copies `0x01201dc0`, the alpha of the engine's
  constant black (`0x01201db4`): 1. No code writes it. The test is `texkill` on
  (alpha − reference) when AmbientColor.w < 1.
- AmbientColor.w (`0x0131af7c`) is property +0x28 (`0x00b89430`), set by
  `0x00b81d90` to +0x2c times the fade node's current fade.
- Oracle code: `re/libspt_re/fo3_highlights.py`.
- Attenuation texture loop `0x007b9e58` to `0x007b9fdf`, kept in `0x00b43110` /
  F3 `0x00b67f42` to `0x00b68066`, kept in `0x0131a4ac`. The first tier gets the
  inverse.

### Alpha test, highlights and NaNs

Oracle code for all of this: `re/libspt_re/tree_parts.py`.

- Parts are made in `0x005610c0` / F3 `0x006cc210`. Both make an alpha property for
  a branch (`0x00561030` / `0x006cc180`, test on) and clear its test bit (0x200)
  at once; the leaves' keeps it. `spt-lod-alpha-test` ran only the maker, so it
  shows the leaves' case. Setters by LOD: branches `0x00563d90` / `0x006d04a0`, leaves
  `0x00563de0` / `0x006d04f0`, the tree's own billboard `0x00563e30` / `0x006d0450`.
- Highlights are bit 0 of the lighting property's flags (+0x1c / F3 +0x20), set in
  `0x007d8160` / F3 `0x00b83390` when the normal map's pixel format is number 1, 5
  or 6 (also with flag 0x80, environment mapping: tree-shadows.md and fo3-tree-shadows.md). From
  Direct3D's format: `0x0076c3b0` / F3 `0x00d57830`.
- NaN normals: `0x005616f0` / F3 `0x006cca30`, `_isnan` on each number, replaced with the
  constant at `0x00b258e8` / F3 `0x01200ac0`. Tangents and binormals are copied in
  the loops `0x00561d20` and `0x006ccff6` without a test. They can't be NaN where
  the normal is: they come from the section's frame, not from other vertices.

## Which lamps

Oracle code: `re/libspt_re/lamps.py`.

- A lamp in the scene is its own object around the light: Oblivion light at +0x100, fade +0xd4, parts on screen +0x118
  (0xff = skip it), objects it lights +0xe8; F3 +0xf8, +0xd0, +0x110, +0xe0. The light's radius is +0xf8 / F3 +0xe0.
- Fade and view test each frame: `0x007d6390`, called for the scene's lamps in `0x007c78d0` / F3 `0x00bc6490`. Distances
  `0x00b4307c` and `0x00b43080`, copied from the settings (values at `0x00b06eac`, `0x00b06eb4`) in `0x00498340` / F3
  `0x0131a3f0` and `0x0131a3f4`, written at `0x006bad9b` from `0x01104c70` and `0x01104c7c`. Next to them the same for shadows.
- Reach: `0x007d2ea0` / F3 `0x00bc70d0`. Oblivion walks the scene with it from `0x007d59e0`, so every parent is tested too.
- An object's list is in its shader property, +0x6c / F3 +0x60. Oblivion finds a new lamp's place in
  `0x007ecc60` (from `0x007ee330`) and sorts again in `0x007ecec0`. F3 scores in `0x00bc77e0` and sorts in `0x00b7d200`, or
  with the C library's qsort when it makes the list afresh (`0x00b6c5c0`).
- Walking the list, skipping lamps: `0x007ed2a0` (first) and `0x007ed4b0` (next); counting `0x007ed5d0`, `0x007ed600`.
- There's a second order, of the scene's lamps by their light at the camera (`0x007c71b0`, score `0x007d2ff0` / F3
  `0x00bc7330`). It uses brightness. It isn't the one objects use.
- Oblivion leaves an object without lamps when flag 0x1000 of its property is set, unless it's of type 4. Not traced for trees.

## Leaves

- `0x007f0bc0` / F3 `0x00bac9a0`. STLEAF000 to 003.vso: +1 fog, +2 point light;
  pixel shader 2000 or 2001 (fog). F3 loads them in `0x00bad860`; the TMS
  versions depend on `0x0131a3d2`, set in `0x006b9fc0`.
- F3's fog test: camera to the tree's centre plus the bound radius, against
  the fog property's start.

## Fronds

- Oblivion makes shader objects in `0x007b4290` (4 branch, 5 frond, 6 leaf).
  Only the start-up loop passes 5.
- F3's frond property constructors (`0x00c48a00` to `0x00c48f00`) have no callers.
- Vertex shaders write oT1 (light) and oT2 (fog); STFROND2000/2001.pso read v0,
  v1 and t1. The generator checks that no frond vertex shader writes oD.
  Package 1's STFROND000.pso reads v0 too, but STLEAF000.pso reads t1.
