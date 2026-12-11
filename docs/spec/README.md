# The specification

libspt is implemented from these documents and nothing else
([CLEANROOM.md](../../CLEANROOM.md)). Research sessions write them; a person
reviews every change; implementation sessions read them.

## What goes in

- File formats: layout, encoding, what each field means.
- Behaviour: what happens, in which order, with which numbers and formulas.
- Enough that someone could write the code without having seen the original.

## What stays out

- Code, pseudo code, or the original's names for functions, variables or
  types. Our names are ours.
- Addresses and offsets into the executable. They belong in `re/notes/`, on
  the research side.
- Structure copied from the original: describe what a step does, not how the
  original function is laid out.

## Source tags

Every fact carries one or more tags:

| Tag | Meaning |
| -- | -- |
| [file] | Visible in `.spt` files themselves |
| [editor] | Shown by the SpeedTree 4 editor (SpeedTreeCAD) |
| [docs] | Public documentation, with the reference |
| [game] | The game's own data: settings, records, archive layout |
| [observed] | Seen by running the game |
| [oracle] | Checked by running the original function: name the file in `tests/oracles/` |
| [decompiled] | Read in the decompiled executable; needs an [oracle] before it's implemented |
| [hypothesis] | Not confirmed; implementation leaves it out or marks it |

Start a new document from [TEMPLATE.md](TEMPLATE.md).
