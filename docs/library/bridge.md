# The bridge to Oblivion

`spt-bridge.dll` lets a plugin for the original game grow its trees with libspt
([#139](https://github.com/psi29a/libspt/issues/139)). It is a 32-bit Windows DLL with a small C interface, which
[tree-bridge.md](../spec/tree-bridge.md) describes: the functions, the structures and who frees what. An engine that uses
libspt itself doesn't need it. Its code is in `examples/bridge`, and uses only the library's public headers.

In the running game all 368 combinations of tree and seed have the same bits as the game's own trees, and libspt is
about four times as fast ([tree-bridge.md](../spec/tree-bridge.md), *In the running game*).

## Building it

On Linux with MinGW-w64, and Wine for the tests:

```sh
cmake --preset mingw32
cmake --build --preset mingw32 --target spt-bridge
```

|  |  |
| -- | -- |
| CMake target | `spt-bridge` |
| The DLL | `build/mingw32/examples/bridge/spt-bridge.dll` |
| Its tests | `sptbridge-tests`, in the same folder |
| To leave it out | `-DLIBSPT_BRIDGE=OFF` |

It needs `KERNEL32.dll` and `msvcrt.dll`, which come with Windows, and nothing else. A build with
`-DBUILD_SHARED_LIBS=ON` would need libspt's own DLL as well, so don't use that here.

With every other preset `spt-bridge` is a static library. It's only there so that the tests, clang-tidy and the
sanitizers check the same code on Linux.

To run the tests, also with your own copies of the games' trees
([README.md](README.md), *How exact it is*):

```sh
cmake --build --preset mingw32 --target sptbridge-tests
LIBSPT_TEST_DATA=/folder/with/trees wine build/mingw32/examples/bridge/sptbridge-tests.exe
```

## What `spt_bridge_grow` returns

| Number | Meaning |
| -- | -- |
| 0 | the tree is there; free it with `spt_bridge_free` |
| 1 | a structure that is too small, a null pointer, a seed of 0 or an unknown game |
| 2 | not a tree, or one that can't be grown ([growing.md](growing.md), *Errors*) |
| 3 | not enough memory |
| 4 | too large for the interface, whose indices and strip lengths have 16 bits. The game can't draw such a tree of its own either. No shipped tree is that large |

After any number but 0 the *Tree* is empty, and freeing it does nothing. Only when its structure size is too small does the
bridge leave it as it was.

## What it takes care of

- **Precision.** Oblivion's main thread has the x87 at 24 bits. libspt computes with SSE, but the C library's sine and
  power use the x87, and at 24 bits a third of the seeds of a made-up tree give other vertices. So the bridge sets 53
  bits while it grows, and puts back what it found.
- **The stack.** It may be aligned to only four bytes.
- **Exceptions** become one of the numbers above.

A branch LOD has one strip, or none when it draws nothing. Fronds aren't in the interface, so a tree with fronds comes out without them.
