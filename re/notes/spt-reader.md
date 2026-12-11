# The game's .spt reader (Oblivion.exe)

Research notes: addresses are in the Steam build
(`a8f313845c1545e9a60e1e995961eef4c033115da9443f6d756341df3c2b7dc6`, see
`targets.md`). Function names are ours. Decompiled output stays in `re/work/`.

## How it was found

`__IdvSpt_02_` is at `0x00a8c824` in `.rdata`. A pointer to it at
`0x00b2ba10` and one function reference it: `0x007a4df0`, the top-level reader.

## Stream primitives [decompiled]

The stream is a buffer with a read position (position, unused, begin, end).
Reading past the end calls an error routine at `0x00984d5e`.

| Address | Ours | What it does |
|---|---|---|
| `0x0078eb40` | read_tag | Reads 4 bytes little-endian at the position, advances 4 |
| `0x0078ebf0` | peek_tag | Reads 4 bytes at the position without advancing |
| `0x0078ec20` | read_string | Reads a signed 32-bit length; if it is greater than 0, appends that many bytes one by one. Zero or negative gives an empty string |

## Top-level reader: `0x007a4df0` [decompiled]

1. read_tag; anything but 1000 fails: "missing begin_file token".
2. read_string, compared with `__IdvSpt_02_`; a mismatch fails: "not a valid SpeedTree SPT file".
3. Loop on read_tag until 1001:
   - 1002: `0x007a4950` (tree properties)
   - 1004: `0x007a6020` (leaf data)
   - 1011: `0x007a84a0`
   - anything else fails: "malformed SpeedTree SPT file".
4. If data remains and peek_tag is 7000: read_tag, then `0x007a42d0` (leaf LOD cards).
5. Then `0x007a34f0` and `0x007a4c60` on members of the tree object; not readers of the
   stream, to be checked.

Not yet found: where blocks 8000 and later are read; the top-level reader
stops after 7000, so they are read by another caller.

## File cross-check

`uv run --project re spt-layout --shapes notes/spt-shapes-openmw.json <dirs>`
checks a tag-to-shape table against the game files. With the table OpenMW's
reader implies (`spt-shapes-openmw.json`), all 149 files (Oblivion, Shivering
Isles, Fallout 3) read to their last byte in exactly one way. For 99 of the 161
tags the files alone would also allow another shape, so the files confirm a
layout but can't establish it: the reader above is the source.

## Next

- Decompile the block readers listed above and record, per tag, which
  primitive reads it and into what.
- Find the readers for 8000 and later (callers of `0x007a4df0`, or the
  rest of the loader).
- Unicorn: run read_tag, read_string and one block reader on real file bytes,
  and keep what they return as oracle cases.
