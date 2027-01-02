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

### A NIF mesh that Oblivion loads

For [#139](https://github.com/psi29a/libspt/issues/139) we want to save a grown tree as a NIF mesh, to place it next to
the game's own tree in a test room. The specification doesn't say how such a file is built, nor which public
description of the format may be used, so an implementation session can't write one.

- Which public description of the NIF format can we work from? Naming it as a source in the specification is enough for
  the parts it covers.
- The smallest file that Oblivion draws as a static object: the version numbers in the header, the blocks, and their order.
- How such a file holds
  - a triangle strip with positions, normals, tangents, binormals, texture coordinates and vertex colours;
  - the texture, and how the game finds the normal map;
  - a material with the alpha test that leaves need.
- Does the game draw the texture coordinates of a NIF as they are, like those of a tree?
- A leaf turns to the camera in a tree. Is there a way to do that in a static NIF, or do we save the leaves as they look
  from one side?

Please also make one small file by hand or with a public tool, from made-up data, and check that the game shows it. Its
bytes can then be the oracle, as nothing in it comes from the game.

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
