# The example viewer

`examples/sptviewer` opens `.spt` files, grows them with libspt and draws them. It also draws
the distant trees of Fallout 3 and Skyrim. It shows
how an engine uses the library, and gives pictures and meshes to hold next to other
programs. libspt itself doesn't need it, and a normal build neither builds it nor downloads
anything for it.

## Building

| Option | Default | What it builds |
| -- | -- | -- |
| `LIBSPT_VIEWER_OSG` | off | the viewer with the OpenSceneGraph renderer. Downloads osgos, OpenMW's fork |
| `LIBSPT_VIEWER_VSG` | off | the viewer with the VulkanSceneGraph renderer. Downloads VSG |
| `LIBSPT_VIEWER_CORE` | off | the viewer without a renderer, which can only save meshes and NIF files, and the tests of the shared code |

```sh
cmake -B build/viewer -DLIBSPT_VIEWER_OSG=ON -DLIBSPT_VIEWER_VSG=ON
cmake --build build/viewer --target sptviewer
build/viewer/examples/sptviewer/sptviewer --textures extracted/Data extracted/Data/trees
```

With `LIBSPT_BUILD_TESTS` on, each of the three also builds the viewer's tests.

## Using it

Give it one `.spt`, `.dtl` or `.btt` file, or a folder. Of a folder it takes all such files directly in it,
in the order of their names. `sptviewer --help` lists all options and keys.

| Keys | What they do |
| -- | -- |
| left, right | previous and next tree |
| up, down; f | next and previous seed; the file's own seed |
| page up, page down; l | more and less detail; detail by distance |
| + and -; p | more and less wind; pause the wind |
| g | Oblivion or Fallout 3 rules |
| h | the ground: none, plain, with canopy shadow |
| k | show or hide the trunk's capsule |
| r | next renderer. The tree, seed, camera and settings stay |
| c | fit the camera to the tree |
| s, m, n | save a picture, the mesh or a NIF in the current folder |
| q, escape | quit |

Drag with the left button to turn, and use the wheel to zoom.

A file that can't be read or grown gives a message. In the window its place stays empty,
and the arrow keys go on to the next tree.

### Distant trees

A `.dtl` file is a block of trees that Fallout 3 draws in the distance
([distant-trees.md](distant-trees.md), *Crossed quads*). The viewer needs the worldspace's `TreeTypes.lst` in
the same folder, as the game has it. The camera starts far enough away for the whole block, so zoom in, or
choose a place with `--target` and `--distance`.

```sh
sptviewer --textures extracted/Data extracted/Data/meshes/landscape/lod/wasteland/trees
```

A `.btt` file is the same for Skyrim, both editions. It needs `<worldspace>.lst` in the same folder.

```sh
sptviewer --textures extracted/Data extracted/Data/meshes/terrain/tamriel/trees
```

The keys and options for the seed, LOD, wind, game, tree record, rotation, ground and trunk's capsule do nothing here, and there is no mesh to save.

### Turned and leaning trees

`--rotation` gives the tree the three angles of a reference in the games' world, in degrees. 16,527 of the
trees placed in Oblivion lean, all of them bushes. The leaf cards turn along with the tree, as in both games, and nobody sees their backs. So a tree turned about the vertical
has narrower leaves, and past 90° almost none:

```sh
sptviewer --rotation 0,0,60 --textures extracted/Data extracted/Data/trees
```

The billboard of the last LOD leans with the tree, but always turns to the camera. A saved mesh isn't turned.

### Ground and canopy shadow

`--ground shade` puts the tree on a flat square of land with the shade that Oblivion and Fallout 3 lay
around their trees ([shadows.md](shadows.md)). It darkens the branches too, but never the leaves. `--ground plain` is
the same land without it, to compare.

```sh
sptviewer --ground shade --canopy-radius 512 --textures extracted/Data extracted/Data/trees
```

The shade sways with the hour of the day. `--hour` is where it starts, and one second is 30 seconds of the
game's day, the games' usual time scale. The p key stops it with the wind.

### What stops the player

`--trunk-capsule show` draws an orange cage around the trunk: the capsule that stops the player in both games
([games.md](games.md), *The trunk's collision*). Where the trunk is wider than the capsule, it hides the cage. Low trees
have no capsule, so nothing is drawn for them.

```sh
sptviewer --trunk-capsule show extracted/Data/trees
```

### The sun

The sun stands still, where `--sun-direction` puts it. With `--hour` and no `--sun-direction` it is where the game
has it at that hour ([lighting.md](lighting.md)), and moves on with the day. Fallout 3's is somewhere else than
Oblivion's. It never moves the canopy shadow, as in the games.

Its colour changes with the hour too, as in the games: `--sunrise-colour`, `--sun-colour` for the day, `--sunset-colour`
and `--night-colour`.

`--time` moves the day on too, also for a picture: `--hour 7.5 --time 720` has the sun of 13:30.

```sh
sptviewer --hour 7.5 --ground plain extracted/Data/trees
```

### Without a window

`--picture`, `--mesh` and `--nif` save files instead of opening a window. For one tree they name a
file. For a folder they name a folder, which gets a file for each tree. Without `--picture`
it needs no graphics.

```sh
sptviewer --picture oak.png --size 800x800 --yaw 45 --wind 0.3 --time 5 --seed 1234 oak.spt
sptviewer --picture pictures --mesh meshes --game fallout3 trees
```

The same options always draw the same scene. The wind doesn't follow the clock: it blows for
`--time` seconds, in steps of 1/60 second, before the picture. After a broken file the others are
still saved, and the exit code is 1.

The files of a game belong to its makers, and so do pictures and meshes made from them.
Keep them on your computer.

### A mesh for Oblivion

`--nif` saves the tree as a mesh that Oblivion draws as a static object ([nif-mesh.md](../spec/nif-mesh.md)), to place it
next to the game's own tree.

```sh
sptviewer --nif oak.nif --lod 0 --yaw 45 --leaf-texture Oak.dds oak.spt
```

- **What it holds:** the branches and leaves that a picture with the same options shows, with the same LODs, seed and
  rotation, but at rest. Not the billboard, the ground, the capsule or fronds, which the game never draws. When only the
  billboard shows, there is nothing to save, and you get a message.
- **The leaves** lie as the camera sees them, so they look right from there only. `--nif-leaves turning` turns each to the
  game's camera instead. That takes a node for every leaf, and it isn't known how many the game can take. Their
  light turns with them, and they can't be combined with `--rotation`.
- **Put it in** `Data\Meshes`, and place it with no rotation and a scale of 1. `--rotation` is already in it.
- **Textures:** it names the game's own, `textures\trees\branches\` and `textures\trees\leaves\`. Give the leaf texture
  with `--leaf-texture`, or the viewer takes the one it finds with `--textures`, or else the name of the tree.
- **Leaves need a flat normal map**, every texel (128, 128, 255), or lamps don't light them. Its name is the leaf
  texture's without the extension, cut at the last underscore if there is one, then `_n` and the extension. So both
  `Oak.dds` and `Oak_Leaf.dds` need `Oak_n.dds`. The viewer doesn't make it.
- **Shade** of branches and leaves is in the vertex colours.
- **Large trees** are split into parts of at most 65,535 vertices.
- Only with Oblivion's rules. Fallout 3 has another version of the format.

### What a `.spt` file doesn't have

The games take some values from the tree's record in their plugin files, which the viewer doesn't
read. Set them by option:

| Option | Default | In the record |
| -- | -- | -- |
| `--leaf-texture` | see *Textures* | ICON |
| `--billboard-size` | the grown tree's size | BNAM |
| `--corner-bend` | 0 | CNAM, 1st float |
| `--canopy-radius` | 0, which the games replace by 300 | CNAM, 6th value, an integer |
| `--branch-dimming` | 0.5, as in most of Oblivion's records | CNAM, 4th float |
| `--leaf-dimming` | 0.7, as in most of Oblivion's records | CNAM, 5th float |
| `--rock-speed`, `--rustle-speed` | 1 | CNAM, 7th and 8th float |
| `--seed` | the file's | SNAM, a list |

`file` as a dimming keeps what the `.spt` file gives.

### Textures

`--textures` names a folder that has the game's `Textures` folder in it. Names are found in any
case of letters. The viewer reads DXT1, DXT3, DXT5 and uncompressed RGB `.dds` files. When
a file has fewer mipmaps than it could, the viewer makes the rest.

- Branches use the paths of `getBranchTextures` ([games.md](games.md)).

- Leaves use `--leaf-texture`. Without it the viewer tries, in `Textures\Trees\Leaves`, the
  name of the file's composite map, that of the `.spt` file, and those of the leaf maps. This is a
  guess of the viewer. The games only go by the record.

- The billboard uses the path of `getBillboardTexture`, with the name of the `.spt` file as the record's model.

- Distant trees use the atlas of `getDistantTreeAtlas`, with the start of the `.dtl` file's name as the worldspace.
  The game goes by the capitals `DLC4`. The viewer takes them in any case, because extracted files often have
  names in lower case. For a `.btt` file it is the atlas of `getSkyrimDistantTreeAtlas`.

- The canopy shadow uses `sCanopyPatternTexture`.

Without a texture the viewer draws a stand-in: brown checks for bark, a leaf shape in each
part of the texture that a leaf card shows, a round tree for the billboard and for each type of distant tree,
and dark spots for the canopy shadow. The ground is always the viewer's own.

## How it is made

| Part | What it does |
| -- | -- |
| `core/loadedtree` | reads, sets up and grows a tree, as in [README.md](README.md) |
| `core/treescene` | makes the triangles once, and every frame the vertices: LODs, wind, leaf cards, the billboard, light and fog |
| `core/distanttreescene` | the same for a block of distant trees, which only needs light and fog every frame |
| `core/scene.hpp` | what the viewer asks of either |
| `core/canopyground` | the ground, and the canopy shadow's mask and texture coordinates |
| `core/capsulecage` | the cage in the shape of the trunk's capsule |
| `core/steadywind` | moves the wind on in steps of one size |
| `core/orbitcamera` | the camera |
| `core/viewer` | keys, and saving without a window |
| `core/renderer.hpp` | what a renderer gets: a `Model` once per tree, and a `Frame` for each picture |
| `osg/`, `vsg/` | the two renderers, which only draw |

The renderers do no arithmetic of the tree's own except shading each pixel, with the formulas
of [lighting.md](lighting.md). This is on purpose not how an engine should do it: moving
vertices on the CPU is slow for a forest, but it makes both renderers draw the same tree.

As in the games, highlights need a normal map with an alpha channel, and a DXT1 file counts as having
none, even with transparent pixels. Only leaves, fronds and billboards are alpha-tested, never branches.

Where the games show nothing, or it isn't known, the viewer makes a choice:

- **As its last LOD** the tree becomes a billboard, as in both games ([distant-trees.md](distant-trees.md), *The
  billboard a grown tree becomes*). A fixed LOD never has one. The sun lights it like flat ground, the same from every
  side. That was measured in rooms without high dynamic range. The viewer multiplies the sun by the branches' dimmer first,
  which is an assumption.
- **In the distant land** Oblivion has another billboard. The viewer shows it from three cells of 4096 away, if the
  LODs have ended by then. The tree stands in the middle of its cell. Its light is that of a tree
  on flat land, as nearly all of the game's are. Fallout 3's distant trees don't come from `.spt` trees, so with its rules
  the last LOD stays.
- **The billboard's size** is in the tree's record. Without `--billboard-size` the viewer takes the grown
  tree's width and height. Small trees have none in the distant land, as in the game.
- **Sunrise and sunset** with `--hour` are from 6 to 10 and from 16 to 20 o'clock. In the games they are the climate's.
- **The sun's four colours** with `--hour` are made up. In the games they are the weather's. The light that comes from
  everywhere (`--ambient-colour`), the sky and the fog keep their colours all day.
- **Skyrim's distant trees** get no sun by the hour, because its path in that game isn't known.
- **Fog** goes by the length of the clip-space vector, as in the games, so a narrower `--field-of-view` gives more of it.
  The viewer's near plane follows the tree, so its distance is left out. For branches and the ground every pixel has its
  own length, because the ground's triangles are large.
- **Distant trees** are all drawn, at any distance. The game loads blocks by distance, only those of level 8, and hides
  trees that stand in a loaded cell. The viewer also opens Fallout 3's blocks of level 4.
- **Skyrim's distant trees** are drawn as in the 2011 edition. `--fog` has one colour, so the near and far fog
  colours are the same, and the fog has no upper limit. The factor for brightness is 1. The Special Edition's trees get the
  same alpha test, because its own value isn't known.
- **The canopy shadow** is that of one tree in the middle of one cell of land, the only one loaded. The viewer reads the
  cell's own mask of 64 × 64 texels, filtered linearly. The games draw it into a larger texture first,
  with slightly larger texels, and it isn't known how they filter it then. So the patch's edge can look a little different.
- **Where the canopy shadow shows:** whenever it is asked for, also with Fallout 3's rules, though that game has it in three
  worldspaces only. Without the grown tree, far away, there is none. A tree whose billboard size is 200 or less
  either way has none either, as in the games.
- **The trunk's capsule** is that of a reference of scale 1. The viewer doesn't look for a NIF that
  replaces it. With `--rotation` it leans along with the tree, as in both games.
- **The mask's random numbers** are the same each time.
- **The ground** is lit like a branch. Fronds get no canopy shadow, because no game shows any.
- **Fronds** are lit as `lightFrond` does, with the bark stand-in. No shipped tree has them.
- **A branch's tangent or binormal that isn't a number**, where its radius is 0, becomes
  (1, 0, 0) or (0, 1, 0). The games don't check these two, and no shipped tree has one. The normal
  becomes (0, 0, 1), as in the games.
- **LOD distances and leaf wind** are those each game has in play, with its own data files and the INI it ships
  ([games.md](games.md)).
- **Highlights fade** from 500 to 800 units, Oblivion's own distances and those of Fallout 3's
  medium preset. The viewer measures to a sphere around the tree's box. Oblivion draws a fading highlight in a pass of its
  own, the viewer always in one pass, so the two can differ slightly there.

## The mesh format

`--mesh` writes the tree as it was grown, with the game's setup and before any wind, as
text. Each line is a word and its numbers, separated by single spaces. Floats are written with as
many digits as it takes to read back the same float. A number can be `nan` or `inf`.
Lines come in this order:

| Line | Numbers |
| -- | -- |
| `sptmesh` | the format's version, 2 |
| `game` | `oblivion` or `fallout3` |
| `seed` | the seed used |
| `size` | the size drawn |
| `bounds` | the box's lowest corner and highest corner, 3 each, and the radius |
| `branches` | how many vertices and how many LODs |
| `v`, for each vertex | position, normal, binormal, tangent (3 each), texture coordinates (2), colour (3, 0 to 255), wind weight, wind matrix input |
| `strip`, for each LOD | how many vertex numbers, and then those of a triangle strip. The first vertex is 0 |
| `fronds` | as `branches`, followed by its own `v` and `strip` lines |
| `leaves` | how many LODs, how many map entries, and 1 if the games turn the leaf texture over, else 0 |
| `uv`, for each map entry | the texture coordinates of the card's four corners, not turned over |
| `leaflod`, for each LOD | how many leaves, how many map entries, and the size factor |
| `card`, for each map entry | the four corners, right and up from the leaf's centre, with the size factor in them |
| `leaf`, for each leaf | centre, normal (3 each), colour (3), map entry (its `card` line), group, wind weight, wind matrix input, texture map entry (its `uv` line) |

The `card` and `leaf` lines follow their own `leaflod`. The values are those of `Tree`
([growing.md](growing.md)).

## How the renderers are compared

With both renderers built, `sptviewer-comparison` draws a made-up tree with each, off screen,
and compares the pictures: near and far, from above, in wind, in fog, while two leaf LODs fade,
with a normal map, as a billboard, also while that fades, and on the ground with and without canopy
shadow. A pixel of the shaded ground is also held against `shadeBranch`. A made-up block of distant trees is compared too. It is skipped when either can't draw on the computer.

**The tolerance:** a pixel is different when one of its colours differs by more than 3 of
255\. At most 0.2% of the tree's pixels may be, or 10 pixels when that is more. The tree's
pixels are those that aren't background in one of the pictures.

**Why it isn't 0:**

- **Edges.** OpenGL and Vulkan drivers round the corners of triangles to slightly
  different parts of a pixel. A pixel right at an edge then shows the leaf in one picture and
  what is behind it in the other, so its colours can differ a lot. The alpha test does the same
  at the edge of a leaf's shape. On an AMD card this is 1 to 5 pixels of a tree of 12,000 to 262,000.
  It is why the share is limited, and not the size of a difference.
- **Rounding.** Colours and texture filtering are rounded to 1/255 in slightly different places. The
  same frame can also differ by 1 from itself in OpenGL, because the driver makes a faster
  shader after the first picture.
- **The highlight's step.** Highlights drop by almost a third at once where the light's
  angle passes 0.2 ([tree-lighting.md](../spec/tree-lighting.md), *Branches*). Rounding decides on which side a
  pixel is. With a normal map everywhere, 15 of 262,000 pixels differ in all.

With Mesa's software drivers for both OpenGL and Vulkan, at most 2 pixels differ. OpenGL in
software against Vulkan on a graphics card is outside the tolerance, up to 0.6%, because their textures are
filtered with different precision. Compare on the same device.
