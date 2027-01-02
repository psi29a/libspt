# How Oblivion lights ordinary objects

|  |  |
| -- | -- |
| Specification version | 2 |
| Games | Oblivion, Shivering Isles |

What Oblivion computes for a mesh that isn't a tree, an actor or the ground: a static object such as a
wall, a rock or a crate, with and without a normal map.

**This page is for an engine that wants Oblivion's look, not for libspt.** libspt grows trees and
needs nothing from it. It builds on [tree-lighting.md](tree-lighting.md), because an object with a normal map
is lit with the formulas of a tree's branches.

## Versions

| Version | Change |
| -- | -- |
| 1 | First version |
| 2 | Why lamps don't reach an object without a normal map |

## Sources

Tags as in [README.md](README.md). In this document:

- **[observed]**: pictures of made-up rooms in the running game, each with 20 curved plates that differ in one
  value. Measured at 49 or more points per plate and compared with the formulas. Without high
  dynamic range unless it says so. The game ran on Linux, where DXVK does the work of Direct3D 9.
- **[oracle: object-light-passes]**: the passes Oblivion's code chooses for an ordinary object and for a tree's branch,
  with 0 to 4 lamps, with and without highlights, for three values of the highlight fade and four suns.
  `sun_colour` and `sun_highlight_colour` are the sun's two colours (*The sun's highlight in a room*).
- **[oracle: object-light-material]**: what the code gives the shader from a material and
  a mesh. The two emissive factors are settings, and were set to 2 and 3 to tell them apart.
- **[oracle: object-light-lamps]**: whether an object is given a lamp, with and without a shader and its property, for 13
  numbers of the property's type. The game's shader properties that take lamps are numbers 1 to 10.
- **[oracle: object-light-fixed-lights]**: which lights the graphics card is told to use for a list of lights, and the ambient
  colour it gets, out of 255. Each light is 0.25 bright.
- **[oracle: object-light-room-highlight]**: the sun's two colours from the colours in a room's record.

## Which objects get a shader

An object is lit by a shader if it has a **normal map** and normals, tangents and binormals. Without a normal map
the graphics card's fixed-function lighting draws it, not a shader. [decompiled] [observed]

- The normal map is the file named like the texture with `_n` before the extension. [decompiled]
- A mesh without tangents and binormals gets them from the game, and looked the same as one with
  them. [observed]

The two ways differ a lot:

|  | With a normal map | Without |
| -- | -- | -- |
| Computed | per pixel | per vertex |
| Ambient light and sun | yes | yes |
| Lamps | yes | **no** |
| Highlights | if the normal map has an alpha channel | no |
| Material's ambient and diffuse colour | **ignored** | used |
| Material's emissive colour | added to the ambient light | added |
| Material's specular colour | ignored | ignored |
| Material's glossiness | used | ignored |
| Vertex colours | always multiply the texture | as the vertex colour property says |

All [observed].

## With a normal map

Everything in tree-lighting.md, *Branches* (*Formulas* and *Passes*), holds, with these inputs:

| Input | For an object |
| -- | -- |
| bump | its normal map |
| shade | the vertex colour, all three channels; 1 if the mesh has none |
| ambient | the ambient light + the material's **emissive** colour |
| gloss | the material's **glossiness**, unchanged; 30 if the object has no material |
| fade | the material's alpha |

[decompiled] [oracle: object-light-material]

The pixel shaders are the same ones, and the work is split into passes by the same rules.
[decompiled] [oracle: object-light-passes] In the game the formulas were right to 0.01 of full brightness for most
plates, with a sun, one lamp, two and four. [observed] The largest differences were at single points
where a highlight begins or ends.

- **Falloff of a lamp**: 1 − (distance / radius)², as on branches. [observed]

- **Highlight**: alpha · (*N* · *H*)^glossiness, with the jump at *d* = 0.2, each light's limited to 1 before
  it is added, as on branches. [observed]

- **Fade of highlights with distance**: from 1 at `fSpecularLOD1` (500) to 0 at `fSpecularLOD2` (800), measured to
  the object's bounding sphere, as on branches. Measured with 1000 and 1300: [observed]

  | Distance less radius | Share of the highlight | Rule |
  | -- | -- | -- |
  | 901 | 0.98 | 1 |
  | 1034 | 0.87 | 0.89 |
  | 1135 | 0.54 | 0.55 |
  | 1238 | 0.20 | 0.21 |
  | 1394 | 0 | 0 |

- **Vertex colours** multiply the texture, and so the light but not the highlight, whenever the mesh has them. The
  vertex colour property changes nothing. [decompiled] [oracle: object-light-material] [observed]

- **The material's ambient, diffuse and specular colours do nothing.** Half the ambient or diffuse colour, and a
  white specular colour, all looked the same as without. [oracle: object-light-material] [observed]

### Glossiness 0 and 1

Nothing treats small values specially. [oracle: object-light-material]

- At **0** the power is 1 everywhere, so the highlight is alpha · the light's colour over the whole side that faces
  the light, on top of the diffuse light. It has no shape of its own.
- At **1** it is alpha · *N* · *H*, nearly as broad.
- Plates with 0, 0.5, 1, 2, 4, 10, 30 and 100 agree with the formula. [observed]

So such an object does get very bright in Oblivion, and with an alpha of 1 and a strong light it
turns white. If more of them turn white in an engine than in the game, these are the places to look at:

1. In a room with black fog the sun has no highlight (below).
2. Past `fSpecularLOD2` there is none at all.
3. A normal map whose format has no alpha channel gives none, and must not be read as alpha 1, except in the
   case of the next section.
4. Where *d* ≤ 0.2 the highlight is multiplied by max(*d* + 0.5, 0), and is gone at *d* = −0.5.

### Normal maps without an alpha channel

The formats that count are those of a branch (tree-lighting.md, *Passes*): DXT3, DXT5 and uncompressed formats with
alpha, but not DXT1. Uncompressed RGB and DXT1 gave no highlight, an alpha of 0 neither.
[oracle: spt-highlight-formats] [observed]

**There is one exception**: the texturing property's *apply mode*. [observed]

| Apply mode | Normal map without alpha channel | With alpha channel |
| -- | -- | -- |
| 2, modulate | no highlight | alpha |
| 3, hilight | **a full highlight, as with alpha 1** | alpha, so 0 gives none |
| 4, hilight2 | no highlight | alpha |

Modes 3 and 4 are for environment maps and parallax. What they do besides the highlight wasn't looked at.

### The sun's highlight in a room

A light has two colours: one for its diffuse light and one of its own for highlights. The sun's highlight is drawn only
if the **second isn't black**. [oracle: object-light-passes] How bright it is comes from the first. [observed]

- Outdoors both are the colour of the sunlight. [decompiled]
- **In a room the second is the colour of the room's fog** (XCLL). [oracle: object-light-room-highlight]

So in a room with black fog the sun gives no highlights, and with any other fog colour it gives full ones in the
sun's own colour. A fog of (0, 0, 1) was enough, and red and green fog didn't tint them. [observed]
The highlights of lamps don't depend on it. This holds for tree branches too, as they go through the same code.
[oracle: object-light-passes]

## Without a normal map

Per vertex, interpolated over the triangle: [observed]

light = clamp(emissive + ambient light · material ambient + sun · clamp(*N* · *L*) · material diffuse)

and the pixel is light · texture.

- With no material on the object, it was as bright as with an ambient and diffuse colour of 0.5. [observed]

- The specular colour, the glossiness and a specular property did nothing, even with a white specular colour.
  [observed]

- **Lamps did nothing**, in any of the 20 plates: with and without vertex colours, and with every
  setting of the vertex colour property. The same lamp lit the plates with a normal map in the same place.
  [observed]

  A placed lamp is only given to an object that has a shader, and the shader's property with it. An object without either
  is never given any. [oracle: object-light-lamps] So it isn't about the distance, the number of lamps or the vertex colours.

  The fixed-function lighting takes its lights from another list, which an object has for that. It uses the first eight in it that
  aren't ambient, and would use a lamp like any other. [oracle: object-light-fixed-lights] The game puts only lights of its own there, for the world, its water and the menus, and no placed
  lamp. [hypothesis] That was only read in the code, but the plates agree.

- The ambient lights in that list are added up, limited to 1 and given to the card as its ambient colour, rounded down to a
  whole number out of 255. [oracle: object-light-fixed-lights]

- The material's alpha blends as usual. With apply mode 0 (replace) the texture is drawn without any light. [observed]

### Vertex colours

The vertex colour property (NiVertexColorProperty) decides: [observed]

| Lighting mode | Source mode | Result |
| -- | -- | -- |
| no property |  | the colours replace the material's ambient and diffuse colour |
| 1, emissive + ambient + diffuse | 0, ignore | the colours do nothing |
| 1 | 1, emissive | the colours replace the emissive colour, so they are added to the light |
| 1 | 2, ambient and diffuse | the colours replace the ambient and diffuse colour |
| 0, emissive only | 1 | only the colours, no light |
| 0 | 0 or 2 | black, unless the material has an emissive colour |

### A mesh without vertex colours

Here the sun lit meshes without vertex colours in full, also when the property names them as the source. [observed]
That is what Direct3D's documentation says: where the vertex has no colour, the
[material's diffuse colour is used](https://learn.microsoft.com/en-us/windows/win32/direct3d9/diffuse-lighting).
[docs] A trace in which the diffuse colour comes from a vertex colour the mesh lacks therefore doesn't mean
that only the ambient light is left. Whether every Windows driver follows the documentation wasn't checked. [hypothesis]

## High dynamic range

The sources of light and the rules above stay the same. What changes with a normal map:

- The light isn't limited to 1 before it is multiplied by the texture, and highlights aren't either. This is
  the other set of shaders (tree-lighting.md, *Shader packages*). [game]
- The emissive colour is multiplied by a factor before it is added, and the sum isn't limited. Without high dynamic range
  there is no factor, and the sum of ambient light and emissive colour is limited to 1.
  [oracle: object-light-material]
- The factor outdoors comes from the weather, or from `fEmissiveHDRMult:BlurShaderHDR` (1) without one; in a room it is
  `fEmissiveHDRMult:BlurShaderHDRInterior` (1). [decompiled] [game]
- Outdoors the sun is also multiplied by the sunlight dimmer (tree-lighting.md, *The sun's dimmers*). The
  tree dimmer is for trees only. [decompiled]

Without a normal map the factor does nothing: with it at 1 and 3 the plates looked exactly the same, while the
emissive plate with a normal map got brighter. [observed]

Objects with and without a normal map under the same ambient light and sun were equally bright without high dynamic
range (102 and 102 of 255), and close with it (137 and 144). [observed] These last two are from different rooms, and the game
fits the brightness of the whole picture to what is in it, so the small difference doesn't say
anything about the lighting. For the same reason the formulas weren't measured with high dynamic range, only
read and run.

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| Normal map, 0 to 4 lamps, no highlights | the passes of a branch | [oracle: object-light-passes] |
| Normal map, highlights, highlight fade 1, 0.5 and 0 | the passes of a branch; none for highlights at 0 | [oracle: object-light-passes] |
| The sun's highlight colour black, its own colour not | no highlight from the sun, lamps keep theirs | [oracle: object-light-passes] |
| Emissive 0.5 with ambient 0.75 | 1; with high dynamic range 0.75 + 0.5 · factor | [oracle: object-light-material] |
| Glossiness 0, 0.5, 1 and 100 | reach the shader unchanged | [oracle: object-light-material] |
| A room with fog (0, 0, 1) | the sun gives highlights in its own colour | [oracle: object-light-room-highlight] [observed] |
| Normal map, half the material's diffuse colour | no change | [observed] |
| No normal map, a lamp only | black | [observed] |
| No normal map, half the material's diffuse colour | half the sun | [observed] |

## Open questions

- A light inside the mesh file of an object without a normal map.
- Environment maps, parallax and glow maps.
- Shader model 3 (`bAllow30Shaders`), which is off by default and has its own set-up code.
- Fallout 3.
