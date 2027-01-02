# Ordinary objects

For docs/spec/object-lighting.md. Oblivion 1.2.0.416. Oracle code: `re/libspt_re/object_light.py`.

## With a normal map

- Set-up of the ordinary shader: `0x0080b190`; the shader model 3 variant is `0x007ff350`. The lighting property is filled from
  the mesh in `0x007da220`. `%s_n.dds` is used in `0x0046ff20`. The getter for the normal map is at +0x8c of the property's table
  (`0x007d7800`). The shader objects are made in `0x007b4290`.
- Passes are chosen in `0x00859880`, the same function as for branches, with other numbers (ours in the order object, branch):
  0x76/0x82, 0x92/0x9d, 0xac/0xb8, 0xc6/0xd2, 0x60/0x6a, 0xe8/0xee, 0x104/0x10b, 0x115/0x11b, 0x190/0x194.
- It compares the light's colour at +0xf8 with black (`0x008aa390`) for the sun's highlight. +0xec is the colour it's lit
  with. The colours hang off +0x100 of the shader's light (`0x00405ad0`).
- `0x00848c40` adds the material's emissive colour (+0x40) to constant 0, `0x0083abe0` writes the toggles: vertex colours, fog,
  glossiness (+0x4c). Constants are at `0x00b46498`, 16 bytes each.
- `0x00b43070` is high dynamic range, `0x00b43074` is set **in a room** (`0x00445604`) and cleared outside
  (`0x00445a37`). Emissive factors: `0x00b43208` outdoors, written by the weather (`0x00540850`) and by the setting, and
  `0x00b4320c` in a room.
- The sky update `0x005418f0` puts the room's fog colour (+8 of its lighting) into +0xf8 of the sun's light.

## Without a normal map

- `0x00776880` sets the material and the colour sources, `0x007763a0` the lights from the object's list (at most 8, ambient ones
  summed), `0x00775ff0` turns one into Direct3D's. A lamp would become a point light there.
  `list_rows` runs the last two with a made-up card.
- A light is attached to a node in `0x00708e40` (the node's list is at +0xbc). Callers outside the engine: `0x00406360` (start of the game,
  twice, once right after the sky is made), `0x0049e610` (water), `0x004826f0`, `0x004a12e0` (next to a `FadeNode Rot`), `0x0057ed20` and
  `0x005730b0` (menus, `FaderNodeLight`). I didn't read in full which light each of them attaches, only that none is a placed lamp.
- A placed lamp is made in `0x004b1600` (`%s PtLight`), added as a child of the mesh's `AttachLight` node and given to the
  scene's lamps in `0x007c6ae0`. It isn't attached to a node there.
- `0x007d5790` gives a lamp to an object, only if the object's property is of type 1 to 10, the ones with a shader.
  It also asks for a shader of class `0x00b4257c` at +0xbc of the object (`0x007b8150`). `lamp_rows` runs it.

## Fallout 3

- The sky's update `0x006c5ce0` puts the room's fog colour into the sun's light at +0xe0; its own colour is at +0xd4. The list
  builder `0x00bffd90` compares +0xe0 with black. Oracle code: `fo3_highlights.py` (`sun_rows`) and `object_light.py`.

## In the game

Rooms of 20 plates, 150 units wide with normals bent like a dome, in front of a fixed camera. One with each light alone, and with
fog black, blue (0, 0, 1), red and green. Textures plain white, so that a pixel is the light itself. HDR: `bDoHighDynamicRange`.
To see the highlight fade, `fSpecularLOD1` and `fSpecularLOD2` were 1000 and 1300 and 12 plates stood 700 to 1500 away.
The first rooms had black fog and no highlight from the sun, which is how the fog's part was found.

The lamp's highlights in the fading room are too weak to measure near the end: the plates are at the edge of its radius.
