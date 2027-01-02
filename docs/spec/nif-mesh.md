# A grown tree as a NIF mesh

|  |  |
| -- | -- |
| Specification version | 2 |
| Game | Oblivion |

How to save a grown tree in a file that Oblivion draws as a static object, to place it next to the game's own tree. This is for a
tool around libspt: an engine that draws the library's trees itself doesn't need it.

## Versions

| Version | Change |
| -- | -- |
| 1 | First version |
| 2 | Corrected: fixed leaves only need a flat normal map for lamps, in sunlight they are right without one. New: *Next to the game's own tree*, and how many turning leaves the game takes |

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
- **A part whose texture has no normal map got no light from a lamp**, only the ambient light; the same part with a flat one (128, 128, 255) did. For
  the leaves that is a choice between two lights, see *Next to the game's own tree*. [observed]
- **A flat normal map needs an alpha of 0, or a format without alpha.** With an alpha of 255 the sun gives the leaves a strong highlight. [observed]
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
   a tree are, from the front, from the side and from above. [observed] It takes at least one node and one part per leaf. *Next to the game's own tree* says what they cost.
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

## Next to the game's own tree

Six of Oblivion's trees (a shrub, a maple, an oak, a pine, a birch and the large ginkgo), saved with the seed, leaf texture and dimming
of their records, each in a room of its own with the game's tree in another room at the same place. The camera was 420 to 3130 units away and the same as
the one they were saved for. High dynamic range and wind off. [observed]

- **In ambient light the picture is the same**, with fixed leaves and with turning ones, also while two leaf LODs fade into each other. In 10 of the 12 pairs
  less than 0.05 % of the pixels differ, in the other two 0.3 % and 4 %. The pair with 4 % was exact in another run: the camera moves by parts of a pixel as the player breathes.
- So saving the leaves' shade as a vertex colour is right: they are as bright as the tree's.
- **The LODs are those of the setting `fLODMultTrees`** (spt-growth.md, *What the games set before growth*). The game ships with 1.2, but an
  installation's `Oblivion.ini` can have another number, as the one used here did at first. With its 1.8 the ginkgo showed one leaf LOD where the saved one had two.
- **Sunlight: fixed leaves without a normal map are the same as the tree's**, from five sides, with the maple. With a flat one they get 50 to 80 % of the light. Turning leaves get something
  else from every side, as their normals turn with the card.
- **A lamp: the other way around.** With a flat normal map the leaves get about 70 % of the light the tree's get, without one 9 to 27 %.
- Branches have a normal map and get the same light as the tree's, from the sun and from lamps.

The share of the sun's light that reaches the camera from the maple, for a sun 30° above the horizon, without ambient light: [observed]

| The sun is | Tree | Fixed, no normal map | Fixed, flat normal map | Turning, no normal map |
| -- | -- | -- | -- | -- |
| behind the camera | 0.557 | 0.557 | 0.311 | 0.859 |
| on the left | 0.169 | 0.168 | 0.092 |  |
| on the right | 0.311 | 0.311 | 0.241 |  |
| behind the tree | 0.237 | 0.238 | 0.160 | 0.144 |
| straight above | 0.455 | 0.455 | 0.229 |  |

The reason is probably where the light is cut off at 0. The tree's shader does it at each corner of the card, and the corners' normals point in very
different directions (spt-in-play.md, *Drawing leaves*). With a normal map it happens at each pixel, after the corners have been mixed, so a dark corner takes
light from a bright one. Calculated that way, the light from behind the camera and from above falls to 55 % and 54 %; measured were 56 % and 50 %. [hypothesis]

**Turning leaves are expensive.** Copies of an oak with 840 leaves, in frames per second on an AMD Ryzen 7 9800X3D at 1280 × 960: [observed]

| Oaks | Leaves | The game's trees | Fixed | Turning |
| -: | -: | -: | -: | -: |
| 4 | 3,360 | 628 | not measured | 117 |
| 9 | 7,560 | 842 | not measured | 44 |
| 16 | 13,440 | 450 | 245 | 24 |
| 36 | 30,240 | 503 | 164 | 9 |

That is 2.5 to 4 µs for each turning leaf, and the game keeps running with all of them. One tree is no problem, a forest needs fixed leaves. Every strip is a draw call
of its own, 1,014 for one oak in both forms against a few for the game's tree, so joining the strips of a part (spt-growth.md, *Branch strips and branch LOD*) should make the fixed
form cheaper still. [hypothesis]

**What does differ.** A static object doesn't move in the wind, and keeps its LOD at any distance. With high dynamic range the game makes the sun on a tree's leaves stronger
than on objects (tree-lighting.md, *The sun's dimmers*). That wasn't tried here.

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| A trunk of two strips, a fixed leaf and a turning leaf, from the values in the oracle | the same bytes | [oracle: nif-made-up-tree] |
| A part without colours, and one with | flag 0 and nothing else; flag 1 and four floats per vertex | [oracle: nif-made-up-tree] |
| A material without a name | never written | *Textures and materials* |
| More than 65,535 vertices in a part | split or refused, not cut off | [docs] |
| A tree saved for a camera, in ambient light, next to the game's own | the same picture | *Next to the game's own tree* |

## Open questions

- Turning leaves on a reference with a rotation: the cards of a real tree turn with it (spt-in-play.md). Not tried.
- Fallout 3: its files are of a later version with other shader blocks. Not looked at.
