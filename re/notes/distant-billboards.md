# Distant billboards: lighting, alpha test, mipmaps

Issues #14 and #15. Oblivion unless said otherwise. Oracles:
`re/libspt_re/billboards.py`, checked by `re/tests/test_billboards.py`.

## Instanced billboards (Oblivion)

- TESObjectTREE slot 71 `0x004baa80` and the queued `0x00437600` build the
  card (`0x004ba780`) and add an instance (`0x007b4010`: position, scale;
  the rotation is passed and ignored).
- DistantLODShader: vtable `0x00a946b4`, constants `0x00810f90`, light set-up
  `0x008112a0` (run by the oracle), shaders loaded in `0x00811640`. Pass
  0x195, drawn by `0x007f9410`. Shaders DISTLOD2003.vso and DISTLOD2001.pso;
  identical in packages 2 to 19 except the pixel shader (2 to 9 don't fade
  gradually).
- EyeDir is shader constant 0x1d, written at `0x007c7b85` from the camera
  rotation's first column; 0x1c is the eye position.
- Alpha threshold `0x00b2e148` (0.45). Template `0x007b2aa0`: alpha property
  blending, test greater, reference 0 (without blending on shader model 1).
- Fade: constructor `0x004838f0`, per-frame fog limit `0x00483d60`. The range
  comes from uGridDistantCount `0x00b06a90`, not from uGridDistantTreeRange
  `0x00b06a98`, which only picks cells in `0x004837c0`.

## The distant grid (Oblivion)

Oracles: `re/libspt_re/billboard_range.py`.

- `0x004838f0` makes the grid: uGridsToLoad + 2 · uGridDistantCount cells on a
  side, 16 bytes per cell (made, trees shown, node, cell x, cell y). It sets the
  fade: start `0x00b2c334`, length `0x00b2c338`, and the values without fog
  `0x00b34410` and `0x00b34414`.
- `0x00483d60` updates it. For a cell inside the loaded square it hides the
  node and removes the cell's billboards (`0x007b3a40`, key from
  `0x004ef1d0`); outside, `0x004837c0` tests the tree range, and
  `0x004bd430` requests trees (1), objects (2) or both (4). Its end limits the
  fade by the fog.
- The flag `0x00b34420` picks the city settings `0x00b06aa0` and `0x00b06aa8`.

## Which tree blocks load (Fallout 3)

- `0x005c99d0`, on a square of the distant land: level 8 compares the
  distance with fTreeLoadDistance `0x010fd8dc` and makes (`0x005c2b20`) or
  destroys (`0x005c30c0`) the tree block; above 8 it goes to the four
  quarters; below 8 it does nothing. It is the only caller of `0x005c2b20`.
- `0x005c7d50`, the update of the whole tree, calls it when bUseDistantTrees
  `0x010fd84c` is set. `0x005c88d0` finds the block at a position, and
  `0x005c53c0` hides one tree by form ID or remembers it until the block is in.

## Skyrim and Fallout 4

Files only; the executables are protected. Skyrim's distant tree shaders are
the ones in the 2011 `shaders001.fxp` whose constants are DiffuseDir, the
three fog values and WorldViewProj, with an instance's position and scale in
texcoord1 and cos, sin in texcoord2. The package tags them right after the
blood splatter shaders, in the order of the executable's list of effects.

## Mipmap bias

- Oblivion: local `0x00b430a8`, LOD `0x00b430a4`. LOD set in `0x007f9410`,
  local in `0x007f8db0`, both reset to 0 after. Local covers pass 0x17b
  (stand-in) and pass 0x76. Pass 0x76 is made only in `0x00856d60`, and only
  when the property isn't a SpeedTreeBranchShaderProperty (type `0x00b468c8`,
  tested in `0x0085ae20`). A scan for direct sampler-state calls of type 8
  found only these two functions; a call through a wrapper wouldn't show.
- Fallout 3: `0x0131a42c` and `0x0131a430`, read back only by the console
  command. Another bias global `0x0131a44c` is fLODNoiseMipBias.

## Alpha tests

- Stand-in billboard: `0x00437e60`; tree manager set-up `0x0055e850`, alpha
  property at +0x14: test on, comparison 4 (greater), reference 84.
- Fallout 3: `0x005c3ec0` makes the property `0x012213fc` (comparison 4,
  reference 128, no blending), put on each block in `0x005c49a0`; applied by
  `0x00bfb770`, a slot of BSDistantTreeShader.
- Grown trees: one alpha property per LOD, made by `0x00561030` (Fallout 3
  `0x006cc180`): test on, comparison 4, reference 84, no blending. Each frame
  the values go through `0x00563d90`, `0x00563de0` (by LOD) and `0x00563e30`
  (Fallout 3 `0x006d04a0`, `0x006d04f0`, `0x006d0450`): 255 sets the shape's
  hidden flag, anything else clears it and becomes the reference. Only the
  third is run by the oracle; the other two are the same but for the lookup.

## The `extra_sha256` column of spt-fronds

Word 11 of the frond geometry is the self-shadow array (appended by
`0x007964f0` from `0x007a51c0`), 8 bytes per vertex; the oracle hashed 4.
Checked on all ten variants: every value is √̃0 / the box's diagonal.
