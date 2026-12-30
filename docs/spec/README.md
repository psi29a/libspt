# The specification

libspt is implemented from these documents and nothing else
([CLEANROOM.md](../../CLEANROOM.md)). Research sessions write them; a person
reviews every change; implementation sessions read them.

## Documents

| Document | What it covers |
| -- | -- |
| [spt-format.md](spt-format.md) | the `.spt` file format |
| [spt-growth.md](spt-growth.md) | how the games turn a tree's values into geometry |
| [spt-in-play.md](spt-in-play.md) | what Oblivion and Fallout 3 do around a grown tree: tree records, drawing, wind, and Oblivion's distant billboards |
| [tree-lighting.md](tree-lighting.md) | how the games light a grown tree's branches and leaves |
| [tree-shadows.md](tree-shadows.md) | shadows of trees and on trees in Oblivion |
| [fo3-tree-shadows.md](fo3-tree-shadows.md) | shadows of trees and on trees in Fallout 3 |
| [fo3-distant-trees.md](fo3-distant-trees.md) | Fallout 3's distant trees: their files, and how the game draws them |
| [skyrim-distant-trees.md](skyrim-distant-trees.md) | Skyrim's distant trees: the same for its files |
| [skyrim-grown-trees.md](skyrim-grown-trees.md) | how the leaves of Skyrim's near trees sway |
| [later-games-tree-meshes.md](later-games-tree-meshes.md) | what the games after Oblivion keep about trees in NIF meshes and plugin records |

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
