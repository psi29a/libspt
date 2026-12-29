# The games against libspt's viewer

Oblivion and Fallout 3, run on 2026-12-27 and 2026-12-29, against a copy of an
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
- The light's direction was fitted, not taken from the room's record: both games turn the
  record's two angles into a direction by a rule that wasn't worked out.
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

## Not compared

High dynamic range, point lights, fog, fading between levels of detail, turned or
scaled references, Oblivion's billboards.
