# Questions for research

What the library needs from the specification and doesn't find there yet. A
research session takes its work from here.

**Notes go one way.** An implementation session writes questions here. The
answer goes into `docs/spec/` or `tests/oracles/`, never into this file, so that
everything that crosses to the library is reviewed as specification
([CLEANROOM.md](../../CLEANROOM.md)). An implementation session removes a
question once the library uses the answer.

## Oracles the tests can't repeat

- `spt-leaf-lighting`, `spt-leaf-cpu-wind` and their `fo3` versions: which
  lights (direction or position, colours, attenuation) and which wind matrices
  did the runs use?
- `spt-fronds` and `spt-fo3-fronds`: what exactly do `guides_sha256` and
  `extra_sha256` hash, in which order?
- `spt-growth-trace`: what does each column hold for each kind of row? The
  library isn't compared with it yet.

## Missing oracles

- The LOD level from the distance to the camera. `spt-lod-choice` starts from
  the level.
- The engines' wind matrices and the leaves' rock and rustle (`spt-in-play.md`,
  *Wind in the engine*).

## Missing behaviour

The library throws an error in these two cases. No shipped file has them.

- What do the games do with a repeated block, an empty block or a negative
  count?
- What do they do when a value that growth needs is missing?

This one gives no error, but an incomplete result:

- Where does a composite map store the rectangle for self-shadow coordinates?
  Until that is known, growth returns the coordinates without mapping them into
  the rectangle.

## Damaged text in the specification

- `spt-growth.md`, *Wind on the CPU*: in the formula for *Mc*, two plus signs
  at the start of a line seem to have become list dashes, so they read as minus.
- `spt-in-play.md`, *Test cases*: the row *Wind speed 0* stops at *s* = | sin 0 |.
  The bars of the absolute value probably ended the table cell.
