# Questions for research

What the library needs from the specification and doesn't find there yet. A
research session takes its work from here.

**Notes go one way.** An implementation session writes questions here. The
answer goes into `docs/spec/` or `tests/oracles/`, never into this file, so that
everything that crosses to the library is reviewed as specification
([CLEANROOM.md](../../CLEANROOM.md)). An implementation session removes a
question once the library uses the answer.

**How to work through it.** Top to bottom: the parts are in order of use to the
library, and no question waits for another. Take as many as fit in one session.
"It can't be found out" and "the games don't do this" are answers too, so write
them in the specification. Where a question asks for an oracle, give the inputs
with it: in columns, in a `#` header line, or in the specification's test cases.

## Open questions

### A tree saved as a NIF in the running Oblivion

For [#139](https://github.com/psi29a/libspt/issues/139). The viewer can save one now ([viewer.md](viewer.md), *A mesh for
Oblivion*), and gives the oracle's bytes for the made-up tree. A whole tree hasn't been in the game yet.

- Does it look like the game's own tree next to it, from the camera it was saved for?
- The leaves' shade is saved as a vertex colour, as it multiplies the texture in the tree's shader too. Are they as bright
  as the tree's?
- How many turning leaves can the game take?

### libspt's trees in the running Oblivion

For [#139](https://github.com/psi29a/libspt/issues/139). `spt-bridge.dll` is there now ([bridge.md](bridge.md) says how to
build it), and passes the test cases of [tree-bridge.md](../spec/tree-bridge.md) under Wine. It hasn't been in the game yet.

- Does the plugin get the same bits as the game's own trees from this DLL as it did from the stand-in, for all 368
  combinations of tree and seed, and is the picture the same?
- Does it stay that way when the game grows a tree on its main thread, with the x87 at 24 bits?
- How long does the game wait for a tree, next to its own growth?

### A tree that is too large for the bridge

[tree-bridge.md](../spec/tree-bridge.md) has 16-bit indices and strip lengths, and doesn't say what to do with a tree that has more
than 65,535 vertices or a longer strip. The bridge refuses it. No shipped tree is that large, but a mod's might be.

- What does the game do with such a tree of its own?
- May the bridge split a long strip in several, as the structure has a strip count, and does the plugin draw them all?
