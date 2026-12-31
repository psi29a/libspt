# Executables studied

| Game | Build | SHA-256 | Image base | Notes |
| -- | -- | -- | -- | -- |
| Oblivion GOTY | Steam | `a8f313845c1545e9a60e1e995961eef4c033115da9443f6d756341df3c2b7dc6` | `0x00400000` | SteamStub wrapper (`.bind`, holds the entry point); `.text` not encrypted |
| Fallout 3 GOTY | Steam | `c3f97c2255fa041a851c17cf372d69aaadd8694e2dc4230ba556001bbfbd2f3e` | `0x00400000` | No copy protection; `.text` readable |
| Fallout: New Vegas | Steam | - | - | SteamStub with `.text` encrypted: **not studied** (CLEANROOM.md, "Executables") |
| Skyrim, Skyrim SE | Steam | - | - | `.text` encrypted; also no `.spt` files: not a target |
| Fallout 4 | Steam | `fdcef37ac1230af6d0b0050eb2142b139ef3a867b37b9211fb6edfcc646072f8` | x86-64 | SteamStub wrapper (`.bind`); `.text` and `.interpr` not encrypted |

## Which games ship `.spt` files

Counted in each game's mesh archives on 2026-12-11:

| Game | `.spt` files | Version string | 4.1+ blocks (23000 and up) |
| -- | -- | -- | -- |
| Oblivion | 113 | `__IdvSpt_02_` | none |
| Shivering Isles | 26 | `__IdvSpt_02_` | none |
| Fallout 3 | 10 | `__IdvSpt_02_` | none |
| Fallout: New Vegas | 10, byte-identical to Fallout 3's | `__IdvSpt_02_` | none |
| Skyrim, Skyrim SE | 0: trees are NIF meshes; distant trees are `.btt` and `.lst` files and a `<worldspace>treelod.dds` atlas |  |  |
| Fallout 4 | 0: trees are NIF meshes |  |  |

## Distant-tree files

Tree-related files other than `.spt`, `.nif` and `.dds`, in each game's archives (2026-12-11):

| Game | Files | Example path |
| -- | -- | -- |
| Oblivion | none |  |
| Fallout 3 | 75 `.dtl`, 4 `.lst` | `meshes\landscape\lod\wasteland\trees\wasteland.level8.x-8.y0.dtl` |
| Fallout: New Vegas | none in `Fallout - Meshes.bsa` |  |
| Skyrim | 353 `.btt`, 4 `.lst` | `meshes\terrain\tamriel\trees\tamriel.4.52.-28.btt`, `meshes\terrain\tamriel\trees\tamriel.lst` |
| Skyrim SE | 386 `.btt`, 9 `.lst` | as Skyrim |
| Fallout 4 | 2 `.lst`, no `.btt`; 497 `.bto` object-LOD blocks | `Meshes\Terrain\DiamondCity\Trees\DiamondCity.LST`, `Meshes\Terrain\Commonwealth\Objects\Commonwealth.16.-16.-32.BTO` |

Fallout 4 also ships tree LOD meshes as NIFs (`Meshes\LOD\Landscape\Trees\*_LOD.nif`, `*_LOD_FLAT.nif`); the placed trees' first distant meshes are merged into the level 4 `.bto` files (226 of 240 looked up, in the six blocks with the most trees among the first 4,000 placed trees of `Fallout4.esm`'s Commonwealth). The game wasn't run.

Skyrim's atlas: `textures\terrain\<worldspace>\trees\<worldspace>treelod.dds`.

## Sections of the Steam build of Oblivion

| Section | Address | Size |  |
| -- | -- | -- | -- |
| `.text` | `0x00401000` | `0x626e00` | code |
| `.rdata` | `0x00a28000` | `0xd9a00` |  |
| `.data` | `0x00b02000` | `0xa9c1c` |  |
| `.tls` | `0x00bac000` | `0x200` |  |
| `.rsrc` | `0x00bad000` | `0x1800` |  |
| `.bind` | `0x00baf000` | `0x56000` | SteamStub; never executed |

From `uv run --project re spt-exe`. A GOG build, which has no copy
protection, is preferred where available (CLEANROOM.md, "Executables"); add
its row when one is studied.
