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
- Attenuation texture loop `0x007b9e58` to `0x007b9fdf`, kept in `0x00b43110` /
  F3 `0x00b67f42` to `0x00b68066`, kept in `0x0131a4ac`. The first tier gets the
  inverse.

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
