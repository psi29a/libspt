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

### A point light on Oblivion's grass

*Needed for:* `lightGrass` in `spt/games/canopyshadow.hpp`, which now takes the point light as it arrives at the blade.

tree-shadows.md adds "point light" to the light on grass without saying how it arrives. In `spt-canopy-grass` it is
0.4 · (1 − `attenuation_1` − `attenuation_2`) · its colour, or 0 when that is negative. Is the 0.4 the shader's own, or does it
come from an input that isn't in the oracle's columns, such as a normal, a height or a dimmer? If it does, please add that
column. Where on the attenuation texture are the two texels read?
