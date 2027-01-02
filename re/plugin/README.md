# libspt's trees in Oblivion

An OBSE plugin that gives Oblivion the trees libspt grows, in place of the game's own. The trees should look exactly the same: that's the point, as
it shows that libspt grows them right. The plugin also writes down whether every number is the same.

## Install

You need Oblivion 1.2.0.416 (the Steam version is one) and [xOBSE](https://github.com/llde/xOBSE).

1. Install xOBSE as its own instructions say, and check that the game starts with it. On Linux with Proton the game has to be started
   through `obse_loader.exe`.

2. Unpack the plugin's zip in Oblivion's `Data` folder. You then have:

   ```text
   Data/OBSE/Plugins/libspt-trees.dll
   Data/OBSE/Plugins/libspt-trees.ini
   Data/OBSE/Plugins/libspt-trees/spt-bridge.dll
   ```

3. Start the game and go outside.

To remove it, delete those files. The plugin changes nothing in the game's files or in your saves.

## Did it work?

Open `Data/OBSE/Plugins/libspt-trees.log`. Each tree the game grew has a line:

| The line says | Meaning |
| -- | -- |
| `ready: trees are replaced` | the plugin is in |
| `replaced, 51907 numbers, all the same bits` | you're looking at libspt's tree, and it's the same as the game's |
| `replaced, … other bits in leaf positions: 12 of 3609` | libspt's tree, but it's not the same: please report it |
| `another shape (…)` | the two don't have the same number of vertices or leaves. The game's own tree stays: please report it |
| `not grown by libspt (…)` | libspt refused the file, or the tree is too large for the game's 16-bit counts. The game's own tree stays |
| `this isn't Oblivion 1.2.0.416, or …` | the plugin did nothing |

Each line ends with the time libspt took, and the time the game took for its own tree.

In a report, give the line and say which mods with trees you have.

Since the trees look the same, there's a switch to see that they are ours: set `TwiceAsWide=1` in `libspt-trees.ini` and start the game again.

| Setting under `[Trees]` |  |
| -- | -- |
| `Replace=1` | 0 only compares, and leaves the game's trees |
| `TwiceAsWide=0` | 1 makes every tree of libspt twice as wide |

## What it does and doesn't do

- It replaces branches, leaves, their normals, colours, texture coordinates and wind data, and the tree's bounds. Drawing, wind, distance, collision and
  the faraway pictures stay the game's.
- The game still grows its own tree first, so that there's something to compare with. It isn't faster.
- Oblivion only, not Fallout 3.

## For developers

| File | What |
| -- | -- |
| `trees_plugin.cpp` | the plugin: the game's side, with its addresses |
| `spt_bridge.h` | the interface of `docs/spec/tree-bridge.md` |
| `stand_in_bridge.cpp`, `pack_trees.py` | a bridge that reads trees from files, to try the plugin without libspt's own |
| `load_without_obse.cpp` | loads the plugin into the running game without OBSE, for tests |
| `build.sh FOLDER` | compiles all of it with MinGW-w64, 32-bit |

**This folder is on the research side** (CLEANROOM.md): it has the game's addresses, so an implementation session doesn't read it. libspt's own `spt-bridge.dll`
comes from that side and is made from `docs/spec/tree-bridge.md` alone. A zip for others needs that one: the stand-in's trees come from
the game's files and may not be passed on.

The plugin steps in at two calls in the game: where it hands a tree's file to its tree library, to keep a copy of the file, and where it lets
the library grow the tree. After that second call, and before the game makes its meshes, it asks the bridge for the same tree and
exchanges the numbers in the game's arrays. Before it changes anything it checks that both calls are what it expects.
