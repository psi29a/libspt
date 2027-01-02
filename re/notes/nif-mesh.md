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
