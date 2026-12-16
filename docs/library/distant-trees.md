# Fallout 3's distant trees

`spt/distanttrees.hpp` reads the two files Fallout 3 draws trees beyond the
loaded cells from. They are described in
[fo3-distant-trees.md](../spec/fo3-distant-trees.md), along with their paths,
the atlas texture and how to draw them.

```cpp
std::vector<Spt::DistantTreeType> readDistantTreeTypes(std::span<const std::byte> data);
std::vector<Spt::DistantTreeGroup> readDistantTreeBlock(std::span<const std::byte> data);
```

- `readDistantTreeTypes` reads `TreeTypes.lst`. A type has a width, a height and
  its rectangle on the atlas.
- `readDistantTreeBlock` reads a `.DTL` file. A group's `mType` is a position in
  the type list; skip a group whose type is past its end. A type can have more
  than one group.
- A `DistantTree` has a position, a rotation about the vertical axis in
  radians, a scale, and the form ID of its reference. Don't draw it while that
  reference is loaded.

Both ignore data after the last entry, as the game does, and throw `ReadError`
when the data ends early or a count can't be right.
