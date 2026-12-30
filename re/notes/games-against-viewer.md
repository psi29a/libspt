# The games against libspt's viewer

Oblivion and Fallout 3, run on 2026-12-27, 2026-12-29 and 2026-12-30, against a copy of an
already built `sptviewer` of the implementation session (built 2026-12-27 12:43).
Only the program and its `--help` were used. Pictures and scripts stay local.

## Method

- Both games ran as copies with prefixes of their own in an invisible session, as in
  [skyrim-trees.md](skyrim-trees.md). Fallout 3 needs what Steam's install script does:
  the registry value `Installed Path`, then the launcher once, which detects the graphics
  card. Until then `Fallout3.exe` closes again without a word. It has to be told not to use
  image space effects and the blur shader; they change every colour.
- A made-up plugin holds copies of tree records whose seed list has one seed, so the
  seed is known, and references without rotation. Its rooms have a plain background
  (128, 128, 160), no fog and a chosen ambient and directional light.
- The player stands at a known place, looking north. `SStartingCell` or `coc` puts
  the player at the room's last reference. The viewer gets the same with `--yaw 0`. The eye is
  118 to 119.5 above the player's position (it breathes) and about 4 behind it, in both
  games. The field of view of 75° is across a 4:3 picture, 59.84° up.
- Wind: a made-up worldspace with one tree, one weather of wind speed 128 / 255, the
  same sky colour all over and no sun.

## Trees compared

| Game | File, seed | Overlap of the outlines |
| -- | -- | -- |
| Oblivion | shrubboxwood, 171677 | 0.96 |
|  | treedogwoodsu, 108967 | 0.93 |
|  | treesilverbirchforestsu, 234342 | 0.97 |
|  | treewhitepineforest, 648537 | 0.96 |
| Fallout 3 | euonymusbush01, 301409 | 0.95 |
|  | whiteoak01, 363767 (its record's second) | 0.96 |
|  | pine01, 301409 | 0.97 |
|  | wastelandshrub01, 171677 | 0.94 |

Overlap is the pixels both cover, divided by those either covers. What differs is
single pixels at the edges of leaves: no branch or group of leaves is missing, added or
elsewhere. A picture of Oblivion's own compared with a second one of the same tree gives 0.88 to
0.98, because of the breathing.

## Light

- Ambient light of 128 alone: the mean colour of each tree agrees to 0.2 of 255. So
  the leaves' shades, the leaf and branch dimming and the textures are right together.
- With a directional light of 200 the picture agrees when the viewer's sun is 0.65, not
  200 / 255 = 0.784, for the leaves, and 0.60 for the trunks. Those are 0.784 / 1.2 and
  0.784 / 1.3, the two HDR dimmers. The games ran without HDR and reported shader packages 7
  (Oblivion) and 4 (Fallout 3), which have none; the viewer draws as packages 10 to 19 do,
  as tree-lighting.md advises. After that, areas of 16 × 16 pixels differ by 0.2 to 0.7 of
  255 on average.
- The light's direction, by the rule of tree-lighting.md (*In a room*) with nothing fitted: (0, 45),
  (300, 200), (110, 220) and (30, 30) with two trees in each game. The mean colours agree to 0.3 of 255 in
  Fallout 3 and 0.9 in Oblivion, squares of 16 × 16 to 0.2 to 1.7.
- `RendererInfo.txt` of Fallout 3 names the driver `nvd3dum.dll` and package 4, on an AMD
  card under Proton: the rule for package by driver name holds.

## Wind

- Indoors nothing sways.
- Fallout 3, whiteoak01: each of 15 frames over 28 seconds, compared with the viewer at
  450 times 0.1 seconds apart. With one offset of 5.2 seconds for the whole film the
  mean difference is 26, against 92 for a wrong offset. (Coverage in squares of 12 pixels,
  summed.)
- Oblivion, treedogwoodsu: one offset fits here too, 16 against 38 for a tree standing still and
  46 for a wrong offset. Two offsets 8.3 seconds apart fit almost equally well. The best clock
  rate was 1.005 to 1.01 times the film's, which may be the filming. A wind speed of
  0.45 or 0.55 in the viewer gives 43 and 54.
- Single leaves weren't compared. Their times run on from before the wind began, and
  the viewer has one time for both.

## Turned, leaning, scaled

- Scales 1.5 and 0.7: overlap 0.94 to 0.97, colours within 0.1, in both games.
- Turned about the vertical: the branches agree, the leaves don't, because the viewer always turns its leaf
  cards to the camera. In both games they turn with the tree: at 40° they are narrower, at 80° slivers, from
  95° on nearly all gone (Oblivion's dogwood keeps 19,000 of 115,000 pixels, mostly branches). That is the
  rule of spt-in-play.md.
- Leaning by 30° wasn't compared: the viewer can't.

## Distance

Levels of detail from 1 to 0.05 were tried in the viewer against pictures at up to 7000 units.

| Game | Distance | The rule's level | Best fit |
| -- | -- | -- | -- |
| Oblivion, `fLODMultTrees` 1.8 | 5014 | 0.704 | 0.70 |
|  | 7011 | 0.559 | 0.55 to 0.56 |
| Fallout 3, `fLODMultTrees` 0.5 | 3518 | 0.652 | 0.65 |
|  | 5014 | 0.443 | 0.44 |
|  | 7011 | 0.165 | none: the game draws its billboard |

- The first try with 2048 and 16384 for Oblivion was far off. That is how `Oblivion.esm`'s own
  values came to light (directional-light.md).
- A tree of scale 0.5 at 3518 has the level of 3518, not of 7036.
- The billboard is 755 units high for WhiteOak01 and Pine01, both of BNAM 768. Oblivion makes it in `0x00562e20`,
  puts it in the tree's node in `0x00564990` and switches it in `0x00563e30`.

## Fog

- The amount by the clip-space rule: within 0.005 at every height of the picture in Oblivion. With the distance
  from the camera the error grows to 0.11 at the top, with the depth alone to 0.17.
- Fallout 3: the same amount, but the colour comes out as (51, 51, 64) for a room of (128, 128, 160). Code:
  `0x006bd0f0` multiplies the sky's fog colour by `0x0131a3d8` / 3.75 (`0x00f65e68`) unless
  `0x0131a3d0` (high dynamic range) is set. `0x0131a3d8` is fSunlightDimmer (`0x01104b14`, or
  `0x01104b98`) until an image space sets it (`0x00b95af0`).

## Point lights

One lamp far away (radius 15,000), so that its direction is the same all over the tree, against the viewer's
sun with the same direction times 1 − *d*² / radius². Overlap 0.93 to 0.97; mean colours within 0.2 to 1.5 of 255
when the lamp's light isn't multiplied by the leaf's shade, 1.9 to 7.7 off when it is. That is step 2 of *Leaves*.

## High dynamic range

- Oblivion then reports shader package 17 instead of 7.
- Whether the dimmers of 1.2 and 1.3 are really there couldn't be measured: with a free curve from the viewer's
  brightness to the game's, the best factor for the sun came out anywhere from 0.65 to 1.6. The bloom
  spreads the background's light over the trees. The dimmers rest on the shaders and the code alone.

## Not compared

High dynamic range in Fallout 3, the rocking of single leaves, lamps close by, Oblivion's distant billboards.
