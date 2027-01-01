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
- Alpha threshold `0x00b2e148` (0.45). Template `0x007b2aa0` makes two alpha
  properties in one straight run, `0x007b3457` to `0x007b350f`: flags 0x12ed
  (template +0x1c) and 0x12ec (+0x20). `0x00802e00`, which makes a group, takes
  the second when the shader model `0x00b42f48` is below 2.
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
  `0x004835d0` sets it when the worldspace has a parent (+0x7c, field WNAM).
  Grid and fade still use the normal count. `0x004bd430` takes the parent's
  distant data.

## The .cmp files (Oblivion)

Oracles: `re/libspt_re/distant_cells.py`.

- `0x004f28b0` reads `Data\DistantLOD\%s.cmp` into the worldspace, at the end of the
  worldspace's own set-up `0x004f2c10`: cells as keys (*x* \<< 16 | *y*) into a
  map at +0xc8, "has a file" at +0xd8, flags at +0xdc. Its count isn't checked for −1.
  The constructor `0x004f2a10` sets the flags to 7.
- `0x004f0da0` is "is the cell listed", true without a file. `0x004ef2d0` tests a flag.
- The grid update `0x00483d60` asks both, for the worldspace entered. `0x004bd430`, which
  makes the request, first changes to the parent (+0x7c), then asks for the list again
  when the request is for objects only (2), then names the `.lod` file.
- `0x004d16d0` reads a `.lod` file and compares each entry's record type with TREE
  (0x1e): 1 takes trees, 2 takes the rest, 4 takes all.
- Flag 4 is asked for in `0x004ea160`, which shows or removes the distant land
  (setting `bDisplayLODLand`, `0x00b02d70`), and in `0x005bdcd0`.
- Seen in the game with `work/real-games/rig/ms14.py`: MS14World from (4000, −4000, 9000)
  and (4000, −4000, 5000), heading 315°, uGridsToLoad 3, weather `0x00038eee`, and a
  loose `.cmp` of 4 bytes: 4, then 5. The shipped file (0) gave only fog from above;
  directional-light.md, *A room's fog*, says where it ends.
- `0x00b09db0` is `bExternalLODDataFiles`; when 0 the game collects distant objects
  from the plugins itself instead of reading `.lod` files. Not followed.

## Light directions in the .lod files

Recounted over all 10,810 `.lod` files with `work/lodnorm.py`: 105,399 entries,
104,243 of them of TREE records. The first count (`work/lodparse.py`) took only
those, so no file was missing; its claim about the fractions was wrong, because
it looked at percentiles, which hid 406 trees. With the 1,156 other entries, *z*
is more than 0.005 from 0.97 in 203 entries (201 trees), and *x* is neither 0
nor 0.5 in 398 (394 trees). The four static models among the latter are in
OblivionMQKvatch, which has no trees with a direction of their own.

The land's normal is LAND's VNML, interpolated in its 128-unit square. Angle to
the fractions' direction, median and 90 %: CamoranParadise 6.5° and 15.2°,
MS14World 3.7° and 12.3°, MS37World 7.6° and 23.7°, PalePassWorld 7.7° and 25.7°.
Where *n*'s *z* is below 0.935 its length is 0.999 to 1.001.

## Billboard states (Oblivion)

Oracles: `re/libspt_re/billboard_states.py`.

- Loading the cells, `0x00444340`, updates the distant grid first and then
  attaches the cells, which queues their references.
- QueuedTree (vtable `0x00a36d9c`): run `0x004354a0` makes the stand-in
  (`0x00437e60`, slot +0x30) when the reference has flag 0x8000, no 3D (slot
  +0x154) and `0x0057bac0` (loading screen) says no; then queues the load (slot
  +0x2c). `0x0043ae10` places the stand-in and attaches it, on the main thread
  directly, else through AttachDistant3DTask (vtable `0x00a3698c`); it sets
  reference flag 0x80000. Attaching the tree, `0x00441ef0`, first calls
  `0x0043fba0`, which takes the stand-in out.
- `0x0043fba0` tests flag 0x8000 first. Its setter `0x004d6fe0` has two callers,
  `0x0044a92f` and `0x0044dbdb`, both setting it for a base object that has it. A
  scan for the constant 0xffff7fff found no other code that clears it in a
  reference; a write of the whole flags word wouldn't show. With the flag gone,
  `0x00441ef0` keeps the model the reference has, attaches that, and `0x004dc100` queues
  the reference again because of flag 0x80000 (`tree_parts.py`).
- `0x00437e60` gives the card the general lighting (`0x007b8940`) and property
  flags 0x402000. Flag 0x400000 leads `0x00856d60` to pass 0x17b. Passes are
  chosen in `0x0085ae20`; each is made by `0x007e2370`. A missing normal map
  becomes `0x00b430dc`, 16 × 16 of (128, 128, 255), in `0x00848fd0`.
- `Oblivion - Textures - Compressed.bsa` has 118 billboards and the Shivering
  Isles archive 26, none with `_n`.

## The tree billboard's own pass

Oracles: `re/libspt_re/last_lod_light.py`.

- Both games set property flags 0x402000 on the last LOD's quad (`0x00562e20`, F3 `0x006cc790`);
  Oblivion also on the stand-in's. 0x400000 alone changes the pass, and only without point lights.

|  | Oblivion | Fallout 3 |
| -- | -- | -- |
| Passes chosen in | `0x0085ae20` | `0x00bffd90` |
| Table of passes | `0x00b455a0` | `0x0131edf8` |
| Table of pixel shaders, 2000 first | `0x00b45144` | `0x0131e908` |
| Plain object, no lamp | 0x76, SLS2000 | 0xfb, SLS2000 |
| With flag 0x400000, no lamp | 0x17b, **SLS2006** | 0x235, **SLS2008** |
| One lamp, with or without the flag | 0x92, SLS2009 | 0x116, SLS2011 |

- The set-up code loads a pass and then gives it its shaders (Oblivion `0x0082118a` then `0x0082151a`, F3
  `0x00c18fdd` then `0x00c19176`). Read the other way round every pass gets its neighbour's.
- 0.85 stands in the pixel shader's own constants (Oblivion c0.y, F3 c2.y), in every package that has the shader.
  Of each game's shaders only this one has the number, besides F3's ISTV.
- With two or three lamps the passes are others again, the same with and without the flag.

## Which tree blocks load (Fallout 3)

- `0x005c99d0`, on a square of the distant land: level 8 compares the
  distance with fTreeLoadDistance `0x010fd8dc` and makes (`0x005c2b20`) or
  destroys (`0x005c30c0`) the tree block; above 8 it goes to the four
  quarters; below 8 it does nothing. It is the only caller of `0x005c2b20`.
- `0x005c7d50`, the update of the whole tree, calls it when bUseDistantTrees
  `0x010fd84c` is set. `0x005c88d0` finds the block at a position, and
  `0x005c53c0` hides one tree by form ID or remembers it until the block is in.

## Hidden trees, atlas and silhouette (Fallout 3)

Oracles: `re/libspt_re/fo3_distant_states.py`.

- Hide `0x005c7a90`, show `0x005c7ce0`; in a block `0x005c53c0`, `0x005c5700`. A
  reference without a block goes to the list at +0x2c of the worldspace's trees,
  retried in `0x005c7d50`; one without a file to the block's list at +0x34,
  applied by `0x005c5340`. Showing looks at neither list.
- Hide is called from `0x0073f490` (cell attached), `0x009b8d00` and
  `0x00742c90` (reference flag 0x800, disabled), `0x00759ea0`, `0x00760ed0`,
  `0x00761960` and `0x0073f880`; show only from `0x00742c90` (cell detached). All
  ask for flag 0x40 of the base form.
- Form ID looked up: `0x00711f70`, from the first file in the reference's list
  and its two counts of masters (+0x3ec, +0x3f0).
- Pass choice `0x00b80120`: mode 15 gives pass 0x237 (silhouette), mode 7
  nothing, the others 0x236. Mode 15 is set by the water reflections
  `0x007bf6b0` and `0x007beac0` (bAutoWaterSilhouetteReflections `0x01113364`,
  bForceLowDetailReflections `0x0111337c`), which also add the distant trees'
  node `0x01221478`. `0x00595d50` and `0x009aa770` set it too, on scenes that
  weren't identified; `0x009aa770` draws something of the interface.
- The block files' references were looked up in `Fallout3.esm`: 27,466 STAT, one
  WEAP, two missing.

## Skyrim and Fallout 4

Files only; the executables are protected. Skyrim's distant tree shaders are
the ones in the 2011 `shaders001.fxp` whose constants are DiffuseDir, the
three fog values and WorldViewProj, with an instance's position and scale in
texcoord1 and cos, sin in texcoord2. The package tags them right after the
blood splatter shaders, in the order of the executable's list of effects.

## Light and view directions

Oracles: `re/libspt_re/distant_directions.py`.

- Fallout 3's distant tree shader takes its constants from `0x00b7ee10`: ambient
  +0xac (c8), direction +0xbc (c6), diffuse +0xcc (c7), registered in
  `0x00b7f3c0`. The direction is the sun light's (+0xf0), normalised and then
  negated. Drawing mode 15, the silhouette, takes a fixed colour as ambient and
  no direction or diffuse.

- DISTTREE.vso multiplies c7 by c6.z with no clamp and writes oD0; DISTTREE.pso
  is ps_2_x, so its v0 is limited to 0…1.

- Oblivion: EyeDir is written in `0x007c78d0`. DISTLOD2003.vso normalises its x
  and y itself, then the cross product with the up vector.

- Fallout 3's switches: `0x010fd834` is the value of the setting `0x010fd830`,
  bUseNewTerrainSystem; `0x010fd84c` that of bUseDistantTrees. `0x010fd82c` has no
  setting around it, starts as 1 and is only read (three places).

## Mipmap bias

- Oblivion: local `0x00b430a8`, LOD `0x00b430a4`. LOD set in `0x007f9410`,
  local in `0x007f8db0`, both reset to 0 after. Local covers pass 0x17b
  (stand-in) and pass 0x76. Pass 0x76 is made only in `0x00856d60`, and only
  when the property isn't a SpeedTreeBranchShaderProperty (type `0x00b468c8`,
  tested in `0x0085ae20`). A scan for direct sampler-state calls of type 8
  found only these two functions; a call through a wrapper wouldn't show. Both
  run in the oracle with a recording device.
- Fallout 3: `0x0131a42c` and `0x0131a430`, read back only by the console
  command. Their settings `0x011158b0` and `0x011158bc` are read only by the
  start-up code `0x009b39a2`. The one bias with a value, set at `0x00b93a6d`, is
  `0x0131a44c`, fLODNoiseMipBias; `0x00bcf775` only resets to 0. The distant
  trees' own texture set-up, `0x00b7edd0`, sets none.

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

## The billboard a grown tree becomes

Oracles: `re/libspt_re/last_lod_billboard.py`.

| What | Oblivion | Fallout 3 |
| -- | -- | -- |
| Make it for a tree | `0x00562e20` | `0x006cc790` |
| Its quad (record; lying or standing) | `0x004ba3c0` | `0x0076e740` |
| The tree's node with its three children | `0x005640e0` | `0x006ced90` |
| Turn a billboard node to a camera | `0x00721b70` | `0x00cad1e0` |
| Its caller, when the node is culled | `0x00722320` | `0x00cad1b0` |
| Per tree: choose and switch the LODs | `0x00560220` | `0x006cea50` |

- The parent is an NiBillboardNode (virtual table `0x00a45134` / `0x00f66340`), the tree node's
  third child. Its flags are 9, and the low three bits, 1, are the mode "about its own y axis,
  to the camera's position". Its local rotation is a quarter turn (−1.5707964, about x) that
  brings the quad's y to the tree's z.
- The turning happens for whichever camera culls, so for each camera of its own.
- With less than 1e-12 between the tree's axis and the camera the node keeps its quarter turn. The
  oracle's camera straight above doesn't get there: the quarter turn's cosine isn't 0 in single
  precision, which leaves a tiny part along the tree's y.
- `0x00560220` hands the library's billboard value to slot 0xd8 of the tree node
  (`0x00563e30`) whenever the library marks it as drawn, before and apart from branches (0xd0) and
  leaves (0xd4). The library marks it in `0x00787dc0`: drawn unless its alpha is 255.
