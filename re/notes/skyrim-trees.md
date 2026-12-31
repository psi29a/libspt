# Skyrim's trees

Data files only. `TESV.exe` and `SkyrimSE.exe` are copy-protected and are not
opened. Reader and oracles: `re/libspt_re/skyrim_trees.py`, checked by
`re/tests/test_skyrim_trees.py` (set `LIBSPT_SKYRIM_DATA` to the 2011 edition's
Data folder for the shipped files).

## Finding the shaders

- 2011: `shaders001.fxp`, shader model 3, eight effects in a row, each with its
  vertex shaders (tag BSVS) and pixel shaders (BSPS). The second is the distant
  tree: two of each, colour and depth. The constants' names are in the
  shaders (DiffuseDir, FogParam, AmbientColor and so on). 54 vertex shaders
  have TreeParams, and all use it in the same instructions.
- Special Edition: `shaders011.fxp`, 16,034 DXBC programs of shader model 5 without
  names, in the same order of effects. Blood splatter has two of each, then come
  the distant tree's four of each: colour, depth, and both again with the
  alpha-test bit (0x10000 in the shader's number). The vertex shader has the same
  placement, instruction for instruction. Disassembled with libvkd3d-shader.
- TreeParams: *x* is the time (the Special Edition takes it from a pair, this
  frame's and the last one's), *z* the amplitude, *y* · *w* the rate.

## What can only be seen in the game

Done in the 2011 edition on 2026-12-27: all six steps. Not done: anything in the
Special Edition. Use a copy of the game's folder and of its Wine
prefix. Nothing of this gets committed.

What it took:

- No desktop is needed: `gnome-shell --headless --virtual-monitor 1920x1080` in a
  D-Bus session and `XDG_RUNTIME_DIR` of its own. Keys go through its
  `org.gnome.Mutter.RemoteDesktop`; the virtual keyboard must be connected before the
  game starts, and stay.
- Type each console command. Every start that used a `bat` file crashed. From the
  menu, `coc riverwood`, then `cow tamriel <x> <y>`, which closes the console. A second
  far `cow` in the same run hung the game.
- `tcl`, `tgm`, `tai`, `tm`, `set timescale to 0`, `fw 81a` (clear weather). `fov 5`
  zooms in on one tree. The loaded cells reach about 10,000 units, so look at a tree from
  12,500.
- Isolated trees: type 9 at (−108487, 28257, 99), turned by 0.2°; type 7 at
  (122106, 47955, 540), turned by 270.6°.

Results: with the first atlas band 8 (136) was the lowest; with `--lowest 120 --step 1` band 9 (129). The distances were taken at *z* 9,000 and 40,000 and are in the specification's test cases.

Step 6 was filmed at 60 frames per second from (36000, 8192, 5600), pitch 28,
flying forward with `tcl`, which follows the pitch. In cell (12, 1) the cards of type 10 went at frame
1415 and those of type 9 at frame 1487. The cards were told apart by projecting
the block's trees: `fov 65` is measured for a 4:3 picture, so it is 80.7° across at
16:9, and the eye is about 100 to 120 units above the player's position. Flying in a second
time, everything in the new cells went in one frame.

Make the atlas, which is made up and holds no game data:

```
uv run --project re python -m libspt_re.skyrim_test_atlas <Data folder> TamrielTreeLOD.dds
```

Put it at `Data\Textures\Terrain\Tamriel\Trees\TamrielTreeLOD.dds`. Every
distant tree is now a card of 16 bands, the lowest with alpha 0, each next one 17
more, coloured red, orange, yellow, green, cyan, blue, purple, white and again;
the right half of the picture is darker. The atlas has no mipmaps, so nothing but
the alpha reference decides what shows. Load any save outdoors in Tamriel, then
`tm` hides the menus and `tfc` frees the camera.

1. **Alpha reference.** Look at a near distant tree. Count the lowest band that
   shows. If band *b* shows and *b* − 1 doesn't, the reference is between 17 · *b* − 16
   and 17 · *b*. Band 8 (red again) lowest means 120 to 136, which fits Fallout
   3's 128. Make a second atlas with `--lowest <17 · b − 16> --step 1` for the exact
   value: the lowest band that shows is the lowest alpha kept. That tells
   "greater than 128" from "at least 128", too.

2. **Shape.** From above, a card should be an X of two lines of equal length, and
   from the side two quads that cross at half their width. One line would mean a
   single quad.

3. **Which way round.** Stand on one side of a quad and note whether the bright
   half is on the left; walk round and look again. Do the same for the other quad,
   and note the direction of view (`player.getangle z`). The tree's rotation is
   in its block.

4. **The foot.** On flat ground the bands start at the ground when the card
   stands on the reference's position. If bands are missing at the bottom, it
   stands lower. Take the first test's hidden bands into account.

5. **Distance.** Set `fTreeLoadDistance=20000` under `[TerrainManager]` in
   SkyrimPrefs.ini. Block `tamriel.4.12.0` covers *x* 49,152 to 65,536 and *y* 0 to
   16,384 and has 95 trees. Use `tcl`, `player.setpos y 8192`, `player.setpos z 8000`
   and `player.setpos x` with these values, looking east, and wait a few seconds at
   each:

   | *x* | Trees of the block | Means |
   | -- | -- | -- |
   | 28,000 | none | as expected in every case |
   | 30,000 | all at once | measured to the block's edge, as in Fallout 3 (from 29,152) |
   | 38,000 | all at once, none at 36,000 | measured to the block's middle (from 37,344) |
   | between | one after another | measured to each tree |

6. **Hand-over.** Walk towards the block and watch whether cards vanish tree by
   tree or cell by cell, and whether they thin out in a pattern of dots first (the
   Special Edition's depth shader can do that).

The atlas tool takes either edition's Data folder.

### Still to do, by someone who owns the Special Edition

Nobody working on this has it, so these wait for a contributor who does. Tell your agent
this is a research session and point it here.

1. **Alpha reference:** step 1 above, with both atlases. Turn antialiasing (`bUseTAA`),
   depth of field and lens effects off, so that the bands stay clean.
2. **Fog:** look at a distant tree in front of distant land in a weather with thick
   fog, then in clear weather. If the tree fades as the land beside it does, fog
   is added after the trees are drawn, as the specification guesses.
3. **Thinning:** step 6 above. Film it, and look at single frames for a pattern of dots
   four pixels wide.
4. **Leaf sway:** the test world of *The grown trees, seen in the game*, filmed the
   same way, against `skyrim-leaf-sway`. Whether the Special Edition loads that
   plugin hasn't been tried.

The answers go into the open questions of `docs/spec/skyrim-distant-trees.md` and
`docs/spec/skyrim-grown-trees.md`.

## The grown trees, seen in the game

Done in the 2011 edition on 2026-12-29, with the same invisible session.

- **The world** is a plugin of its own: one worldspace of flat land, one weather with one
  sky colour and a chosen wind byte, and copies of the TREE records of aspen 6a9e6 and
  pine 1306d. Leave out the copies' MODT: with it the game hangs at the logo. `coc` to its cell.

- **Which copy.** Loose copies of the meshes, with `bInvalidateOlderFiles=1`: the inner
  switch's (or the only) copy without a skin is scaled by 0.5, the outer one's by 0.25. The
  height in the picture times the distance then says which copy it is. The aspen's crown
  came to 1,094 to 1,125 units when skinned and to 244 to 263 otherwise, at 16 places.

- **Sway.** Four trees side by side, 1,748 units away, filmed at 30 frames per second for 12 to
  32 seconds, `fTreesMidLODSwitchDist=9999999`. The rates are the peaks of the pixels' summed power
  spectra. The same tree looks different from each of the four places, so values were
  only compared at the same place. Change per frame, of 255:

  | Values | Places 1 to 4 |
  | -- | -- |
  | *B* 5, nothing else | 2.35, 1.27, 1.27, 2.05 |
  | *B* 5, trunk flexibility 5 | 2.25, 1.30, 1.25, 2.05 |
  | *B* 5 with: usual values 2 to 8; ten times the amplitudes; four times the frequencies; trunk flexibility 20 and amplitude 1 | 2.31, 1.29, 1.27, 2.07 |
  | *B* 1, 2.5, 5, 10 | 0.11, 0.41, 1.36, 6.45 |
  | the last again, wind 200 instead of 100 | 0.11, 0.42, 1.27, 6.35 |

- **Leaves' rate.** Two films of 32 seconds, wind 100 and 200, leaf amplitude 20, the four trees
  with leaf frequency 0.5, 1, 2 and 4. The spectrum has a step of 0.008 waves a second and
  the peaks were noted to 0.01. The second peak is the double rate of the first:

  | Leaf frequency | Peaks at wind 100 | Peaks at wind 200 |
  | -- | -- | -- |
  | 0.5 | 0.90, 1.80 | 0.90, 1.80 |
  | 1 | 1.80, 3.61 | 1.80, 3.60 |
  | 2 | 3.60, 7.20 | 3.60, 7.20 |
  | 4 | 7.20, 14.40 | 7.20, 14.40 |

  The films' clock wasn't checked against the game's.

- **Leaves' amplitude.** A made-up mesh in the aspen's place: the leaves are one square of 128
  units with whole-numbered corners, normals straight up and vertex alpha 1, so it moves up and
  down as a whole, and its width gives the scale. The square's lower edge was measured in each
  frame, to parts of a pixel.

  1. Six trees 3,000 units ahead, 55 seconds at 30 frames per second, amplitude and frequency 50:1, 50:1,
     100:1, 25:1, 50:2, 50:1. With the shader's wave divided out, the strength is odd sines 1, 3,
     5 and 7 of a round of 66.64 to 66.70 seconds, each 0.248 to 0.255 of the amplitude;
     sines 2, 4, 6, 8 and 9 at most 0.002. The formula misses the heights by 0.26 to 0.80 units.
     All six fits chose 18.000 for the rate over 17.996 and 18.004.

  2. Nine trees at different distances, amplitude 100, 45 seconds. One factor for both signs
     misses by up to 10 units; a factor for each sign misses by 0.4 to 0.8. Settings 3,600 and 4,600,
     then 3,000 and 4,400; "rule" is the linear one:

     | Distance | Outwards | Rule | Inwards | Outwards, changed | Rule | Inwards |
     | -- | -- | -- | -- | -- | -- | -- |
     | 3,418 | 0.998 | 1 | 1.020 | 0.708 | 0.701 | 1.010 |
     | 3,585 | 1.005 | 1 | 1.003 | 0.588 | 0.582 | 1.005 |
     | 3,708 | 0.892 | 0.892 | 1.011 | 0.500 | 0.494 | 1.005 |
     | 3,841 | 0.765 | 0.759 | 1.015 | 0.406 | 0.399 | 1.012 |
     | 4,033 | 0.574 | 0.567 | 1.005 | 0.266 | 0.262 | 0.996 |
     | 4,238 | 0.368 | 0.362 | 0.998 | 0.115 | 0.116 | 1.011 |
     | 4,457 | 0.142 | 0.143 | 1.018 | 0.004 | 0 | 0.994 |
     | 4,641 | 0.001 | 0 | 0.996 | 0.003 | 0 | 1.012 |
     | 4,840 | 0.002 | 0 | 0.998 | 0.004 | 0 | 1.012 |

  A film at the usual field of view showed the same half rounds, so the zoom isn't the cause.
  The strength's round and the shader's wave come out with the same *t* in every fit, to
  0.03 seconds of the wave's own repeat of 1.11.

- **Block files.** Tamriel's block (12, 0) of level 4 as a loose file, seen from (36,000, 8,192,
  5,600): as shipped; with the low byte at offset 28 set to 1 for the 59 trees of its largest
  group (type 10); with that group's type set to 100, past the list of 34. Set byte: the
  same picture (85 pixels of the land differ by more than 40 of 255, the clouds' shadows and water
  move). Type 100: that group's trees gone, the others there (4,205 pixels).

- Not measured: whether the frame rate matters, the pine's branches value by value, and
  what sets each tree's own time.
