# Where the sun's light comes from (tree-lighting.md)

Oracles: `directional_light.py` (`spt-directional-light-oracles`).

## Rooms

- **Oblivion.** The sky's update `0x00545830` chooses by the sky's mode (0 none, 1 a room, 2 and
  3 outdoors). In a room it reads the cell's lighting (cell +0x3c, the XCLL record as it is in
  the file) through `0x004c9980` (+0x14) and `0x004c99a0` (+0x18), as unsigned numbers. It makes a
  rotation about z (`0x0070fdd0`) and one about y (`0x0070fd80`), multiplies them (`0x007100a0`) and gives
  the result to the light's node. The light's direction is the first column of its world
  rotation (+0x108), normalised in `0x0043f350`.
- **Fallout 3.** `0x006c92d0`, with the getters `0x007446d0` and `0x00744700`. They take the lighting
  template (cell +0xd8) in place of the cell's own lighting (+0x44) by the flags at +0xdc. Direction: `0x00ca73c0`
  (+0xf0), normalised in `0x00b7d920`.
- **Fade.** Colours: Oblivion `0x005418f0` with `0x004c98c0` and `0x004c9920`. No getter for byte 28 was found in
  either game, while Fallout 3 has one for every other field.
- With no cell the game falls back to 45° down. Not in the specification: it doesn't happen in play.

## Outdoors

Oblivion in the same `0x00545830`, Fallout 3 in `0x006c9240`. Settings: Oblivion `0x00b366c0`
(x), `0x00b366c8` (y), `0x00b366d0` (z), `0x00b366d8` (time), filled by `0x009e6160` to `0x009e6220`
through `0x0041bae0`; Fallout 3 `0x01105038`, `0x01105044`, `0x01105050`, `0x0110502c`.

The oracles write the settings into memory themselves. Fallout 3's compiled-in ones would make
its sun rise in the west; `Fallout3.esm` overrides them.

## Fog in rooms

Oblivion `0x00542130`, end `0x004c9a40`, start `0x004c9a20`; Fallout 3 in `0x006c6230`, end `0x007447c0`, start
`0x007447f0`. The factor 0.17 is at `0x00a56ea0` (a double) and `0x00f661b4`.

## Settings the data overrides

A game setting's value in an executable isn't always the one in play: GMST records in `Oblivion.esm` and
`Fallout3.esm` override it. Every setting named in `docs/spec/` was looked up in the shipped plugins on
2026-12-30. Overridden and used by trees: in Oblivion the two LOD distances, the six
settings of the leaves' wind and `fSunAlphaTransTime`; in Fallout 3 the sun's three extremes.
`fTreeWindVariance` is overridden too, but nothing reads it.

## A room's fog

Oblivion's `0x00541dd0` sets the sky's fog: start +0xc8, end +0xcc. In a room (sky mode +0xdc = 1) it reads the
cell's lighting through `0x004c9a20` (+0xc) and `0x004c9a40` (+0x10). The 0.17 is the double at `0x00a56ea0`, the limit
`0x00a3f4f0`. Fallout 3: `0x006c6230`, `0x007447f0`, `0x007447c0`, +0xd4 and +0xd8. Afterwards both move the
fog's end to the view distance when `0x004e9f40` / `0x010fd82c` says there is no distant land. The room oracles run with
it on. In Oblivion the distance comes from `0x00410ee0` on the scene graph (`0x00b333cc`): `fNoLODFarDistanceMin`
`0x00b0311c`, `-Max` `0x00b03124`, `-Pct` `0x00b0312c`; `fNearDistance` is `0x00b03134`. `0x00411160` also takes the
camera's far plane from it. `spt-fog-without-distant-land` runs it outdoors, where the sky reads the climate's four hours only
with the flags 0xf00 set. Fallout 3 gets the distance from a virtual function, not followed.

## The colour over the day

Oblivion mixes the sky's ten colours in `0x005418f0`, Fallout 3 in `0x006c5ce0` with `0x006c2dd0`. A weather keeps four
of each (Oblivion +0x68, Fallout 3 +0xe0; sunlight is the fifth) and the sky the result (+0x3c; sunlight +0x6c, which
goes to the light's +0xec and +0xd4). The setting fDaytimeColorExtension is `0x00b36668` and `0x01104ec4`. The sun's
two nodes on the sky are placed in the functions that turn the light.
