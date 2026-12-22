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
- Grown trees attach a property per LOD (`0x005610c0`); not read.
