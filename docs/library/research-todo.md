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

1. **A stand-in billboard whose reference isn't "visible when distant".** *The stand-in billboard* in
   `spt-in-play.md` says the stand-in is taken away when the grown tree is put in place. In
   `spt-billboard-stand-in`, the two rows with `model_is_stand_in` 1 and `visible_when_distant` 0
   keep it (`stand_in_removed` 0). Can that happen in play, for example when a script clears the
   flag while the tree loads, and is the grown tree then drawn too? libspt leaves the stand-in to the engine.
2. **When Fallout 3 looks for distant trees.** `spt-fo3-distant-tree-switches` has the columns
   `distant_land` and `land_manager`, and all three switches must be on. `fo3-distant-trees.md` only
   names `bUseDistantTrees`. What are the other two?

## 2. From the viewer

1. **The alpha test of branches in Oblivion.** *Passes* in `tree-lighting.md` says that Oblivion draws branches
   without an alpha test. *LOD in play* in `spt-in-play.md` says that each part comes with a value that both
   games use the same way, which `spt-lod-alpha-test` shows. The viewer tests branches too. Which
   is right for a branch? It only shows where a bark texture's alpha is 84 or less.
2. **Which normal maps count as having an alpha channel.** Highlights need one (*Passes* in
   `tree-lighting.md`). Does a DXT1 file, which can have one bit of alpha, count? The viewer says no.
3. **Tangents and binormals that aren't numbers.** The games draw a NaN branch normal as (0, 0, 1). What do they do
   with a NaN tangent or binormal? The viewer uses (1, 0, 0) and (0, 1, 0).
