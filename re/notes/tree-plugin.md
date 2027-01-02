# Putting trees into the running game

2027-01-02, Steam's Oblivion, for `re/plugin` and docs/spec/tree-bridge.md.

- **Where**: each of these functions is called from one place only, so a changed call is enough. `0x0078e39f` calls the loader from memory
  (`0x0078df90`, file and size). `0x00560888` calls Compute (`0x0078cca0`: transform, seed, flag). After it the game makes its
  meshes from GetGeometry (`0x0078c6f0`).
- **The tree object** (0xa0 bytes): +0 the engine, +0x40 the bounds (7 floats). **The engine**: +0x48 the seed in use, also when the game picked one by the clock,
  +0x70 branch LODs (9007), +0x88 leaf dimming, +0x8c branch dimming, +0xc0 leaf LODs (9011).
- **GetGeometry's result**, branches, in words: 1 strip count (16 bits), 2 strip lengths, 3 strips, 4 vertex count (16 bits), 5 colours, 6 normals,
  7 binormals, 8 tangents, 9 positions, 10 texture coordinates, 12 wind weights, 13 wind matrices. Leaves from +0x78: 0 there at all (8 bits), 3 count (**16 bits**, what's above is
  rubbish), 4 entries, 5 cards, 6 centres, 7 and 8 pointers to texture coordinates and corners per leaf, 9 colours, 10 normals, 13 wind weights, 14 wind matrices.
- **The test**: one cell with 370 references, each to a copy of a tree record with one seed. In each of three starts 368 trees, 59,958,271 numbers, had the same bits. The
  other two are records without a seed.
- **Steam's wrapper** isn't touched: the plugin is loaded after it is done, and changes two calls in memory only.
- **Pictures**: the cell with the 368 trees that have a seed, 1280 × 960, no wind, the camera still, a fresh start of the game each time; four with the plugin and
  four without. Of the 16 pairs with and without, 6 are the same in every pixel; the most is 27 of 1,228,800. Two starts without the plugin
  differ by 0 to 22 pixels themselves, always among the same few. With `TwiceAsWide` 546,127 pixels differ.
- These were loaded with `load_without_obse.cpp`.
- **Through xOBSE 22.15**, started with `obse_loader.exe` under Proton 9: loaded by OBSE, and the same 368 trees with the same bits. Then three
  places in Tamriel, (10, −10), (−20, 10) and (30, 20), walking five seconds at each: 48 trees, all the same bits, no crash.
- **With libspt's own bridge**, 2027-01-02, loaded with `load_without_obse.cpp`. 1e8ba3a: the room with all 370 trees, now also the two records without a
  seed: 60,303,415 numbers, all the same bits. Six places in Tamriel and the Shivering Isles on foot: 77 trees, all the same. 5437e1f: the 368 trees in two
  starts and the same walk, all the same again, and the pictures and times in docs/spec/tree-bridge.md.

## Trees too large for the game

Oracle `spt-too-large` (`too_large.py`). The places that count in 16 bits:

- Growth of a branch (`0x007925b0`): the strip's room is made with the low 16 bits of its count; the loop around `0x0079290b` writes them all. The rebuilt strips per LOD
  (`0x0078f420`) get their full size, and only the count that goes along (`0x00796100`) is cut.
- GetGeometry for branches (`0x00789fe0`): vertex count word 4. The next-vertex counter on the branch geometry (+0x22) is 16 bits too, so the indices wrap.
- The branch mesh (`0x005616f0`): flags per vertex from `0x00561ad1`, set at `0x00561b04` for each index. It reads strip 0 only.
- The leaf mesh (`0x005622b0`): 4 · count, low 16 bits, for the room of all its arrays; the loop runs over the leaves.

In the game, each in a cell of its own, from the made-up file in `Data\Trees` with a tree record (the record's path starts with a backslash, or the tree isn't found):

| Changed in level 0 |  | The game |
| -- | -- | -- |
| 6008 = 255, 6009 = 64 or 126; 6008 = 5, 6009 = 4600 | strip fits | runs |
| 6008 = 255, 6009 = 140; 60 and 560; 5 and 4700 | strip of the trunk too long | gone within a second |
| 6012 = 3000 | joined strip too long | runs |
| 6008 = 255, 6009 = 256, 6012 = 0; 6012 = 4000 | too many vertices | gone within a second |
| `fewer than 16,384 leaves` of the oracle | 14,979 leaves | runs |
| `more than 16,384 leaves` of the oracle | 19,724 leaves | gone within a second |
