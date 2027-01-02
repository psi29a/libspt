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
