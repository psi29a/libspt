# Executables studied

| Game | Build | SHA-256 | Image base | Notes |
|---|---|---|---|---|
| Oblivion GOTY | Steam | `a8f313845c1545e9a60e1e995961eef4c033115da9443f6d756341df3c2b7dc6` | `0x00400000` | SteamStub wrapper (`.bind`, holds the entry point); `.text` not encrypted |

## Sections of the Steam build

| Section | Address | Size | |
|---|---|---|---|
| `.text` | `0x00401000` | `0x626e00` | code |
| `.rdata` | `0x00a28000` | `0xd9a00` | |
| `.data` | `0x00b02000` | `0xa9c1c` | |
| `.tls` | `0x00bac000` | `0x200` | |
| `.rsrc` | `0x00bad000` | `0x1800` | |
| `.bind` | `0x00baf000` | `0x56000` | SteamStub; never executed |

From `uv run --project re spt-exe`. A GOG build, which has no copy
protection, is preferred where available (CLEANROOM.md, "Executables"); add
its row when one is studied.
