# A grown tree as a NIF mesh

|  |  |
| -- | -- |
| Specification version | 1 |
| Game | Oblivion |

How to save a grown tree in a file that Oblivion draws as a static object, to place it next to the game's own tree. This is for a
tool around libspt: an engine that draws the library's trees itself doesn't need it.

## Sources

- **[docs]**: [nif.xml](https://github.com/niftools/nifxml) by NifTools, a public description of the format under GPL-3.0,
  at commit `970a6238218a106daaeb89a61bcda0eeaf9d08c4`. **An implementation may work from it directly.** Names in `code` below are its names.
- **[oracle: nif-made-up-tree]**: a whole file, field by field in file order. `block` is the block's number (−1 is the
  header; the last one is the footer, which has no number in the file), `layout` is the count and type of the values (B, H and I
  are unsigned integers of 1, 2 and 4 bytes, i is a signed one of 4, f is a float, s are characters), all little-endian, without gaps.
  The `bytes` column strung together is the file. It was written from made-up data by our own script, so it isn't the
  output of a game's function; what makes it an oracle is that Oblivion shows it as it should. [observed]
- **[game]**: the 8,032 `.nif` files in `Oblivion - Meshes.bsa`.
- **[observed]**: the same and similar made-up meshes in a room of their own in Oblivion, high dynamic range off.

## The file

1. **Version** 20.0.0.4, `User Version` 11, `BS Version` 11, little-endian. 5,785 of the shipped files have these, more than any other
   combination. [game] 20.0.0.5 with the same content works as well. [observed]
2. **Header**: as in [docs]. Author and the two script names may be empty strings, which are one byte of length (1) and a
   zero. Each block's kind is an index in a list of kind names. [docs] [observed]
3. **Blocks**, one after the other without sizes, so a mistake in one spoils all that follow. They refer to each other by number,
   −1 for none. The first is the root. [docs]
4. **Footer**: one root, block 0. [docs]

The smallest set that shows a textured part: [observed]

| Block | For |
| -- | -- |
| `NiNode` | the root, with every part as a child |
| `NiTriStrips` | a part: refers to its properties, its tangents and its data |
| `NiBinaryExtraData` | the part's tangents |
| `NiMaterialProperty` | its colours |
| `NiTexturingProperty` | which texture is the base texture |
| `NiSourceTexture` | the texture's file name |
| `NiTriStripsData` | vertices and strips |

Leaves also need `NiAlphaProperty`, and `NiStencilProperty` if both sides should show. Any order works as long as block 0 is the root:
shipped files place the properties before the data. [game]

No collision block is needed for the object to be drawn. [observed] The file goes under `Data\Meshes`, as
a loose file, and a STAT record names it relative to that folder. [observed]

## Vertices

- Positions, normals, colours and texture coordinates are floats. Each has a flag that says if it's there; the number of
  sets of texture coordinates is in the lowest six bits of `Data Flags`. At most 65,535 vertices per part. [docs]
- **Triangle strips** as in the grown tree: a count, each strip's length, then the indices. Front faces run
  counterclockwise for the first triangle of a strip, seen from outside. Back faces aren't drawn. [observed]
- **Texture coordinates are drawn as they are**, with *v* = 0 at the texture's first row. [observed] The games negate *v*
  of a branch before they draw it (spt-in-play.md), so **save the negated one**.
- **Colours** multiply the texture. [observed] A tree's shader uses only the green byte / 255 of a branch's colour (spt-in-play.md, *Branch
  colours*), so save that as red, green and blue, with alpha 1. `NiVertexColorProperty` isn't needed: with 0, 2, 1 in it,
  as shipped files have, the picture is the same. [observed]
- **Bounding sphere**: one around all vertices. The oracle has the middle of their bounding box, and the largest distance from there.
- **Tangents** aren't in the vertex data but in a `NiBinaryExtraData` named `Tangent space (binormal & tangent vectors)`.
  It holds two vectors of three floats per vertex: **first those for the normal map's green, along increasing *v* of the saved texture coordinates,
  for all vertices, then those for its red, along increasing *u***. Shipped files have them in that order too. [game] [observed]
  In the terms of tree-lighting.md the first half is the binormal and the second the tangent. Without this block a normal map
  is lit wrongly. [observed]

## Textures and materials

- `File Name` is relative to `Data`, starting with `textures\`. [game]
- **The normal map isn't named anywhere.** The game looks for the same name with `_n` before the extension, as it does for a tree's branches
  (spt-in-play.md, *Textures*). [observed]
- **A part whose texture has no normal map got no light from a lamp**, only the ambient light; the same part with a flat one (128, 128, 255) did. So
  give the leaves a flat normal map. [observed]
- **The material must have a name**, any name. With an empty one Oblivion crashes as soon as the texture has a normal map.
  [observed] Of 1,704 materials in shipped files one has no name. [game]
- Ambient and diffuse colour 1. Without a material the part is only about half as bright in ambient light. [observed]
- Highlights come from the normal map's alpha, if its format has one, also when the material's specular colour is 0. Use the formats of
  tree-lighting.md, *Passes*, for the same choice as a tree. [observed]

## Leaves

- **Alpha test**: `Flags` 4844 (test on, "greater", no blending) and the reference in `Threshold`. The cut is where it should be for 84 and 200. [docs] [observed] The value for a
  leaf is in spt-in-play.md, *LOD in play*, as for the tree itself.
- **Both sides**: a `NiStencilProperty` with `Draw Mode` 3 and the test itself off. [docs] [observed] A tree's leaves don't show
  their backs, but their cards always face the camera.

There are two ways to save a leaf:

1. **Turning, as in a tree.** A `NiBillboardNode` with the leaf's centre as its place, and the card as its child. The card lies in
   the node's *xy* plane, its front to +*z*, its top to +*y*. **`Billboard Mode` 2 keeps it upright and parallel to the screen**, as the leaves of
   a tree are, from the front, from the side and from above. [observed] It takes at least one node and one part per leaf. How many of them the game can take wasn't
   tried.
2. **As they look from one side.** The corners as the leaf shader puts them for one camera (spt-in-play.md), all leaves in one
   part. Right in a picture from that camera and lighter for the game.

For a test room with a fixed camera take the second way. Its leaves can also keep the tree's own normals, where a turning card's normals turn with it, and
with them its light. [observed]

The other modes, seen from the front, from the side and above: [observed]

| Mode | The card |
| -- | -- |
| 0, 3 | faces the camera, but turned in its own plane |
| 1 | turns, but doesn't face the camera squarely, and is turned in its own plane as well |
| 5 | upright, and turns only about the vertical: seen from above it's foreshortened |

## What will differ from the game's own tree

A static object doesn't move in the wind, isn't drawn with the tree's shaders and has no sun dimmer. So compare shapes, texture placement and
which side is lit, not exact colours.

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| A trunk of two strips, a fixed leaf and a turning leaf, from the values in the oracle | the same bytes | [oracle: nif-made-up-tree] |
| A part without colours, and one with | flag 0 and nothing else; flag 1 and four floats per vertex | [oracle: nif-made-up-tree] |
| A material without a name | never written | *Textures and materials* |
| More than 65,535 vertices in a part | split or refused, not cut off | [docs] |

## Open questions

- Turning leaves on a reference with a rotation: the cards of a real tree turn with it (spt-in-play.md). Not tried.
- Fallout 3: its files are of a later version with other shader blocks. Not looked at.
