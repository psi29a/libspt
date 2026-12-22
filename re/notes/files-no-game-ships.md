# Files no game ships

How `made_up.py`, `malformed.py`, `starting_values.py` and
`made_up_extras.py` get their answers, and what else they showed. The facts
are in [spt-format.md](../../docs/spec/spt-format.md) and
[spt-growth.md](../../docs/spec/spt-growth.md).

## How a case is run

Every case runs twice, with everything the game allocates, its stack and the
tree object filled with 0x00 and then with 0xCD, and with two clocks. A result
that differs isn't the game's doing. Room behind the file has the same junk.

The game's own error is a C++ throw, stopped at its entry. Oblivion's "out of
range" is its library's range check, which ends the process. A crash is a bad
address in the emulator: in the game that needn't be fatal, since memory that
nobody maps in the emulator may be mapped there. The same goes for `endless`,
which means more instructions than any shipped tree needs, many times over.
Allocations are capped, so that a junk size can't take the machine's memory.

Three things were the emulator's fault first: Fallout 3's maths error handler
(`0x0132967c`) holds an encoded null after start-up; errno goes through a
second entry to the per-thread data (`0x00d93ac1`); branch dimming is only set
by the engine, so the oracle sets 0 through the tree's own setter.

## Settings

The texture flip is `0x00b4297d` and `0x01324e60`; the billboard as a LOD
`0x00b4297c` and `0x01324e61`. The composite map object hangs at +0x4c of
the outer tree, with 20005's floats from +0x34; `0x00787480` hands them to
`0x007a51c0`, for the branches and then the fronds. 20003 and 20004 are kept
at the tree's +0x6d and +0x6c.

## Fallout 3's section for a child past the end

An earlier version of the specification said that Fallout 3 goes on from the
section the last child found. The index does live in a local variable around
the search (`0x00c7c840`), but `0x00c7c787` clears it for every child. No
shipped file can tell: it takes a file with 6011 above 1 or 6010 above 1.
