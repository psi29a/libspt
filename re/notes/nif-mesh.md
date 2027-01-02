# NIF meshes for Oblivion

2027-01-02, for docs/spec/nif-mesh.md. Nothing was decompiled for this: the layout is from nif.xml, the rest from reading shipped
files and from looking at made-up ones in the game.

- **Shipped files** (`Oblivion - Meshes.bsa`, 8,032): version 20.0.0.4 in 7,282 (user version 11 in 5,785, 10 in 1,497), 20.0.0.5 in
  100 (distant land), the rest older. 640 hold nothing but the blocks our reader knows; 540 of these start with a `NiNode`.
- **The tangent block**: compared with the directions of *u* and *v* from positions and texture coordinates, over 400 parts. First
  half · *v* direction rounds to 1 in 96 %, second half · *u* direction to 1 in 97 %.
- **The crash**: a material with an empty name and a texture with a normal map. The game quits while loading the cell, also with
  one of its own textures and without the tangent block. Same mesh with the name `Material`: fine. Without a normal map the empty name does no harm.
- **The room**: a cell per mesh, ambient 110, for some a lamp up left in front. Walls of 200 by 200 with four coloured quarters show
  which way texture coordinates run; a normal map with quarters leaning to −*u*, +*u*, −*v*, +*v* shows which vectors it goes with: the first and the third
  were bright.
- **Typing in the console is slow** (about 40 ms per character). Let the cell's start marker place the player instead.

## Saved trees next to the game's (2027-01-02)

The library's viewer (trunk `b4262fb`, built as a black box) saved ShrubBoxwoodFA, TreeJapaneseMaple, TreeEnglishOakForestFA, TreeWhitePineForestFA,
TreeSilverBirchForestFA and TreeCPGinkgo, each with the record's first seed. Rooms with one tree each, the camera 118 units above the
start marker and 4 behind it, both read from the running game (`0x00b429ac`).

- **First result was wrong for the ginkgo.** The test copy's INI had `fLODMultTrees` 1.8, so the game's far distance was 14745.6 and not 9830.4. Seen because
  9830.4 wasn't anywhere in the game's memory. With 1.2 it was exact. Check that setting before any comparison of LODs.
- **The breathing camera** moves by parts of a pixel, and then up to 4 % of a tree's outline differs. Take several pictures over a few seconds and compare the best pair.
- Escape in a running game opens the menu, and then no `coc` works. Going back to a room seen before can put the camera elsewhere. Start the game afresh for every batch.
- The flat normal map had an alpha of 255 at first. The leaves then got up to 2.3 times the sun's light.
- Lamp: radius 1500, white, in front and up left. Mean of the leaves' pixels: tree 26.7 and 6.2, flat map 18.9 and 4.3, no map 7.2 and 0.6.
- Frame rates are read from DXVK's display without a limit. Those of the game's trees scatter a lot, at a millisecond or two per frame.
