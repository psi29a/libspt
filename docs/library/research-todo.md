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

## 1. Where the text and the oracles differ

1. **Leaf texture coordinates with fewer quads than leaf maps.** `spt-growth.md` (*What the
   games hand out*) says that with fewer quads in 10002 than maps, every leaf gets
   (0, 1), (1, 1), (1, 0), (0, 0). The rows "2 quads for 3 leaf maps" and "10002 twice
   in 10000, 1 quads" of `spt-malformed` and `spt-fo3-malformed` only fit when the maps
   that have a quad use it, and just the others get those. The library does what
   the oracles say. Is that right?
2. **A leaf card of a 7000 block whose group (7007) is too large.** The same section says that both
   the corners and the texture coordinates move on to a later map. In the rows "7000: a group
   of 7" the corners do, but the texture coordinates are still those of 7011's own map. The library
   does what the text says, and its test leaves that one column out. Which
   coordinates do the games hand out?
3. **A single leaf map with two quads in 10002.** `spt-format.md` has the cases of no quad,
   one and three. The library uses the first quad.

## 2. Distant trees

1. **Oblivion:** a billboard's place comes from the horizontal part of the view
   direction, normalised. What happens when the camera looks straight up or down?
2. **Fallout 3:** the colour uses "the z of the sun's direction". Is that the
   direction toward the sun or the light's direction of travel, and is it clamped
   at 0? An oracle for a few sun directions would settle it. The library has no
   function for this light until then.
