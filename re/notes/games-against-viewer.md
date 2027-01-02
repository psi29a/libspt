# The games against libspt's viewer

Oblivion and Fallout 3, run on 2026-12-27, 2026-12-29, 2026-12-30 and 2026-12-31, against a copy of an
already built `sptviewer` of the implementation session (built 2026-12-27 12:43).
Only the program and its `--help` were used. Pictures and scripts stay local.

## Method

- Both games ran as copies with prefixes of their own in an invisible session, as in
  [skyrim-trees.md](skyrim-trees.md). Fallout 3 needs what Steam's install script does:
  the registry value `Installed Path`, then the launcher once, which detects the graphics
  card. Until then `Fallout3.exe` closes again without a word. The launcher takes about 20 seconds and then waits for OK. It has to be told not to use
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
- The viewer has one time for both; single leaves are below.

## Turned, leaning, scaled

- Scales 1.5 and 0.7: overlap 0.94 to 0.97, colours within 0.1, in both games.
- Turned about the vertical: the branches agree, the leaves don't, because the viewer always turns its leaf
  cards to the camera. In both games they turn with the tree: at 40° they are narrower, at 80° slivers, from
  95° on nearly all gone (Oblivion's dogwood keeps 19,000 of 115,000 pixels, mostly branches). That is the
  rule of spt-in-play.md.
- Leaning: below, as the viewer can't lean a tree.

## Leaf by leaf, without the viewer's picture

Leaf motion, leaning and near lamps were compared with a small rasteriser of my own, written from the
specification. It takes the grown tree from the viewer's `--mesh`. In that file the leaf's card number for the
angles is 2 × the tenth number after `leaf` plus the eleventh (dogwood), and the texture pairs are in the turned-over
order. Without wind it covers the same pixels as the viewer to 0.993, and in the viewer's wind it
differs by 0.5 to 1.5 of 255. That build of the viewer takes the executables' leaf wind settings, not
`Oblivion.esm`'s.

*Match* is the correlation of the two pictures' fine detail (blurred by 1 pixel, minus blurred by 8 or 10).

**Rock and rustle.** One tree, 500 to 900 units away, wind 128 / 255, six frames over 8 seconds of a film. Per frame the
wind's time, the two leaf times and the two amounts were fitted, each frame by itself.

|  | Oblivion, treedogwoodsu | Fallout 3, whiteoak01 |
| -- | -- | -- |
| Match with the leaves moving | 0.943 to 0.954 | 0.978 to 0.980 |
| Match with the leaves held still | 0.26 to 0.56 | 0.42 to 0.87 |
| Rock amount against the rule | 0.98 to 1.00 | 0.99 to 1.01 |
| Rustle amount against the rule | 0.96 to 1.00 | 0.96 to 1.02 |
| Both times against the rule (a full turn is 2) | within 0.06 | within 0.03 |
| With the other game's settings | up to 0.95 off | up to 0.85 off |

The times' start is free, as they run on from before the wind began.

**Leaning.** Rooms with a tree at angles (30, 0, 0), (0, −30, 0), (0, 30, 0) and (25, 35, 40), ambient light only.

|  | Match, written rule | Match, cards facing the camera |
| -- | -- | -- |
| Oblivion | 0.89, 0.93, 0.93, 0.89 | 0.49 and below |
| Fallout 3 | 0.91, 0.80, 0.93, 0.85 | 0.64 and below |

The upright tree gives 0.93, so this is as good as it gets. The 0.80 is a shift by part of a pixel. The opposite
sense of rotation and the opposite order match nothing.

**Near lamps.** A lamp of 200 at (300, −300, 300) radius 700, (0, −250, 200) radius 500, (−200, −200, 500) radius 400 and
(100, −900, 300) radius 2000, the first also with the tree turned by 40° and leaning by 30°, ambient light 40.

- Leaves: the mean is within 0.5 of 255 in all twelve pictures. The correlation from leaf to leaf is 0.97 to 0.98 in
  Fallout 3 and 0.88 to 0.98 in Oblivion, whose dogwood has flowers of a few pixels.
- Multiplied by the leaf's shade the mean is 1.4 to 6.3 too dark. Measured from the leaf's centre it is up to 3.1 off, and
  with the lamp not brought into the tree's space 1.1 to 3.2 on the turned and the leaning tree.
- Trunk and branches, divided by the picture with ambient light only: the light of 0.17 to 0.66 is predicted within 0.015
  with 1 − *d*² / radius². With 1 − *d* / radius it is up to 0.17 off.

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

### Which lamp the leaves take

2027-01-02, Oblivion without high dynamic range. Rooms without ambient light, `TreeEnglishOakForest01SU.spt` with seed 137303, the lamps at
the height of the crown (850), camera 1500 away. Means over the crown's pixels (of 255):

| Lamps: place, radius, brightness | Red | Green |
| -- | -- | -- |
| red −600, 1500, 90 | 1.82 | 0 |
| green 1100, 1500, 255 | 0 | 4.20 |
| both | 1.82 | 0.24 |
| both, green added first | 1.82 | 0.25 |
| both, colours swapped | 0.23 | 2.56 |
| red −600, 500, 200 and green 1100, 5000, 200 | 0 | 5.77 |

The small rest is the twigs in the crown, which take both. For the fade: a white lamp (−300, radius 900), divided by the same
picture with ambient light 100, with the camera 1500, 2130, 2380 and 2600 away: 0.256, 0.123, 0, 0.

## High dynamic range

- Oblivion then reports shader package 17 instead of 7.
- A first try with a free curve from the viewer's brightness to the game's was no use: factors from 0.65 to 1.6, as the
  bloom spreads the background's light over the trees.
- What works: the same tree and background under eight levels of ambient light (20 to 255). For each pixel this is
  a ruler from the game's colour back to light, with bloom and exposure in it. The sun's or a lamp's light is read
  off it and divided by what the specification predicts without a dimmer.

Oblivion's dogwood in rooms (medians over pixels; two suns that light enough of the tree):

|  | Leaves | Branches |
| -- | -- | -- |
| Sun, no HDR | 0.99, 0.99 | 0.97, 1.05 |
| Sun, HDR | 1.22, 1.21 | 0.98, 1.07 |
| Sun, HDR, `fSunlightDimmer` 2.6 | 1.21, 1.21 | 0.97, 1.07 |
| Sun, HDR, `fTreeDimmer` 2 (first sun) | 1.15 | 0.96 |
| Three lamps, HDR | 0.97, 1.01, 1.00 | 0.94, 1.03, 1.02 |

Fallout 3 with HDR reports package 13. The same ruler with whiteoak01 in rooms: sun on leaves 1.00 and 0.99, a lamp 1.00;
on the trunk 0.98 and 1.17 for the sun (the second with few and dark pixels) and 1.01 for the lamp. `0x00b7d920` multiplies the sun by
`0x0131a3d8` with HDR unless `0x0131a3b6` is set, which looks like Oblivion's room flag. Its fog, in a room whose start is 0 and end 2000: the
trunk comes out toward (95, 95, 133), the leaves toward (79, 85, 107), where the background shows
(104, 104, 144) and a colour dimmed by 0.4 would be (42, 42, 58). The curve of the picture isn't linear, so this only tells the two apart.

Outdoors, a made-up world with the dogwood and weathers that differ only in their two dimmers. The sun's
light against the weather with 1 and 1:

| Sunlight, tree dimmer | Branches | Leaves | Product |
| -- | -- | -- | -- |
| 1.3, 1.2 | 1.27 | 1.43 | 1.56 |
| 2, 1 | 1.93 | 1.79 | 2 |
| 1, 2 | 1.03 | 1.94 | 2 |
| 0.5, 1.5 | 0.49 | 0.69 | 0.75 |
| 0, 0 (so the settings, 1.3 and 1.2) | 1.26 | 1.41 | 1.56 |

The leaves read 3 to 10 % low, but only the product fits all five.

- Code: the weather's values are read in `0x00540850` (record +0x13c sunlight, +0x140 grass, +0x144 tree; settings
  `0x00b06e34`, `0x00b06e4c`) into `0x00b42f4c` (sunlight) and `0x00b42ea8` (tree). `0x007ed6c0` and
  `0x007edcd0` fill the light's constants for every shader and multiply the sun by the first when `0x00b43070` (HDR)
  is set and `0x00b43074` isn't. The latter is set on entering a room (`0x00445604`) and cleared outside (`0x00445a37`).
  The leaf shader's c10 is the second, without a look at the room flag.

## Where the billboard takes over

2027-01-02. A cell with nine or five copies of one tree in a fan around the camera, 5000 to 7500 away, ambient light only. The tree
is a copy of a shipped `.spt` under a new name, so that its billboard texture can be plain magenta; then count magenta pixels per tree.

- The camera the LOD uses, read from `/proc/<pid>/mem` of the running game: three floats at `0x00b429ac`, F3 `0x01324ee8`. Setting the player to
  *z* 200 gives 318.8 and 318.0, and 3.7 behind in *y*.
- Fallout 3 closes the console by itself after `coc`, Oblivion doesn't. Without reading the camera I had it up to 100 units wrong.
- First I turned *λ* into a distance with the exact root. That is 260 to 350 units too far at 5600 (√̃ of 5571² is 5837) and right only at
  4096 and 8192, where √̃ is exact. Version 12's table in the specification had the same mistake.
- Skyrim: the meshes' copies without a skin at half size, a flat world, `fTreesMidLODSwitchDist` 3,600; filmed while walking with `tcl`.

## Light on the last LOD's billboard

2026-12-31. Rooms with the dogwood 9500 units away in Oblivion (`fLODMultTrees` 1.2) and whiteoak01 7600 away in Fallout 3,
no high dynamic range. Nine rooms with ambient light only are the ruler: the mean of the billboard's pixels grows
evenly with it. Ambient 20 and a sun of 200, read off that ruler (of 255):

| Height of the light | Oblivion | Fallout 3 | 200 · 0.85 · sine |
| -- | -- | -- | -- |
| −30°, 0° | 0 | 0 | 0 |
| 10° | 29 | 29 | 30 |
| 20° | 58 | 57 | 58 |
| 30° | 84 | 84 | 85 |
| 45° | 120 | 119 | 120 |
| 60° | 147 | 146 | 147 |
| 75° | 164 | 164 | 164 |
| 90° | 169 | 170 | 170 |

From four sides at 30° the mean differs by 0.5 of 255 at most. In Oblivion suns of 50, 100 and 200 from above give 43, 84 and
169\. The normal map isn't the cause: the one the game makes for textures without `_n.dds` is flat
(128, 128, 255; `0x007b8990`, kept in `0x00b430dc`). It is the shader (notes/distant-billboards.md, *The tree billboard's own pass*).

2027-01-01, Oblivion again, the same dogwood and ruler, ambient 20. "Without the sun" is a room with the lamp only.

| Lamp: place, radius, colour | Sun | Light over the ambient | Without the sun |
| -- | -- | -- | -- |
| none | 200 from above | 170 |  |
| 1, 2 or 3 near, 4000, black | 200 from above | 170 |  |
| 1500 below, 4000, white (200) | 200 from above | 170 | 0 |
| none | 200 at 30° | 85 |  |
| 900 up, 3000, white | 200 at 30° | 85 | 0 |
| 2500 up, 8000, white | 200 at 30° | **115** | 15 |

115 − 15 is 100, the whole 200 · sin 30°. The lamp itself is weaker than its radius says, so it is faded by distance.
From 4000 units away the lamps of 3000 and 8000 both light the grown tree.

## A room's *fade* and tree dimmer

- Rooms that differ only in XCLL's float at byte 28 (0, 0.25, 1, 4), a grown tree near by: Fallout 3's pictures
  are the same to the pixel, Oblivion's means within 0.02.
- Oblivion with high dynamic range, one room, `fw` with made-up weathers while standing in it. Mean green of the tree:
  30.8 with a tree dimmer of 1, 33.7 without `fw`, 38.4 with 1.5, 47.0 with 2. A weather with 2 for sunlight and 1
  for trees gives the same picture as 1 and 1.
- Coming in with `coc` after such a weather outdoors gives 33.8 each time: the sky then picks a weather anew
  (`0x005422f0`, which runs indoors too and calls `0x00540850`).
- Oblivion's idle camera spoils series of pictures after a minute: `setgs fVanityModeAutoDelay 100000`.

## Not compared

Fallout 3 outdoors with high dynamic range, Oblivion's distant billboards.
