# Changes

What is new in each release, and what code that uses libspt has to change for it.

## Not released yet

- `chooseLamps` gives the lamps that light a tree, in the games' order and with their fade
  ([lighting.md](lighting.md), *Which lamps light a tree*).
- `spt-bridge.dll` grows trees for a plugin in the original Oblivion ([bridge.md](bridge.md)).
- The viewer saves a tree as a mesh that Oblivion draws ([viewer.md](viewer.md), *A mesh for Oblivion*).
- It builds for Windows, with MSVC and with MinGW-w64, and grows the same trees there
  ([README.md](README.md), *Linking*).
- It builds for macOS 26 and newer, with Apple Clang.
- With `GrowthSettings::mFlipTextures`, which `applyGameSetup` turns on, the branches' second texture coordinate is
  negated as well, as in the games. Until now the bark was upside down, and its normal map was lit wrong. If your engine
  turned the bark around itself, stop doing that.
- When one of the generator's 62 rare numbers becomes an angle, about once in 35 million draws, the branch or leaf turns
  the same way as in Oblivion.
- On ARM, a NaN in a grown tree has the sign that the games give it. The wrong sign also moved vertices and left
  out leaves in trees from damaged files.

## 0.5.0

The first release. libspt reads all 149 `.spt` files of Oblivion, Shivering Isles and Fallout 3, and grows
their trees.

### What it does

- **Reading and growing:** `readTree` and `growTree`, with each game's own arithmetic. See
  [reading.md](reading.md) and [growing.md](growing.md).
- **Drawing:** the choice of LODs, leaf meshes, wind, and SpeedTree's own billboards. See
  [growing.md](growing.md) and [games.md](games.md).
- **Light and shade:** how the games light branches, leaves, fronds and grass, where their sunlight comes from, and
  the shadows on and under trees. See [lighting.md](lighting.md) and [shadows.md](shadows.md).
- **Collision:** physics shapes, and what stops the player. See [games.md](games.md).
- **Distant trees** of Oblivion, Fallout 3 and Skyrim. See [distant-trees.md](distant-trees.md).
- **Examples:** a viewer ([viewer.md](viewer.md)), and how an engine loads, places and draws trees
  (`examples/engine`).

It builds with GCC from 11 and clang from 18, and has no dependencies.

### Speed

On a Ryzen 7 9800X3D, one thread reads all 149 files in 1.2 ms and grows their trees in 0.14 seconds. No single tree takes
more than 6 ms. Several threads can do this at once.
Choosing a tree's LODs takes no memory from the heap. [performance.md](performance.md) has the numbers over time.

### Coming from an older trunk

There were no releases before, but the version number did go up. These are the changes that can break code written
for 0.3.0. Between 0.4.0 and 0.5.0 no public header changed.

| Since | What changed | What to do |
| -- | -- | -- |
| 0.4.0 | `LodChoice::mLeaves` is a `DrawnLods` instead of a vector | loops and indexing stay the same; use `DrawnLods` where the type is named |
| 0.4.0 | `Billboard` in `spt/billboards.hpp` is called `SpeedTreeBillboard` | rename it |
| 0.4.0 | `getFogAmount` takes the length of the position in clip space, not two positions | pass that length |
| 0.4.0 | `lightLeaf` and `lightFrond` take a factor for the sun instead of `sTreeSunDimmer` | get it from `getSunFactors` |
| 0.4.0 | the LOD and leaf wind settings are empty by default, which means each game's own | set them only to change them |
