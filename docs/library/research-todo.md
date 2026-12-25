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
4. **Green below 255.** *Drawing leaves* in `spt-in-play.md` caps *h*, the green byte / 255,
   at 0.99. In `spt-leaf-drawing` and `spt-fo3-leaf-drawing` only a green of 255 becomes
   0.99: 253 and 254 stay 253/255 and 254/255, which are above it. The library
   follows the oracles. Please correct the text, or say what else explains them.
5. **A stand-in billboard whose reference isn't "visible when distant".** *The stand-in billboard* in
   `spt-in-play.md` says the stand-in is taken away when the grown tree is put in place. In
   `spt-billboard-stand-in`, the two rows with `model_is_stand_in` 1 and `visible_when_distant` 0
   keep it (`stand_in_removed` 0). Can that happen in play, for example when a script clears the
   flag while the tree loads, and is the grown tree then drawn too? libspt leaves the stand-in to the engine.
6. **When Fallout 3 looks for distant trees.** `spt-fo3-distant-tree-switches` has the columns
   `distant_land` and `land_manager`, and all three switches must be on. `fo3-distant-trees.md` only
   names `bUseDistantTrees`. What are the other two?

## 2. Without a formula

1. **SpeedTree's own billboards (10003).** `spt-format.md` says which quad each takes and
   where the flat one lies, but not how the corners of the one that faces the camera follow from
   the tree and the camera's direction, or how two views are chosen and blended. Nor does it say
   when the flat one is drawn and with which alpha test. The columns
   `corners`, `second_corners`, `alpha`, `second_alpha` and `flat_alpha` of `spt-library-billboards` and
   `spt-fo3-library-billboards` have the answers for a few cases, and so do `quad` and `second_quad` in
   the rows with 4 `views`. No game asks for these
   billboards, so this only matters to an engine that wants them. libspt reads the quads and the flat one's
   flag, and makes no geometry. Its tests compare the other columns.
2. **Highlights in Fallout 3.** What is the number that multiplies the sun's highlight on a branch,
   and the alpha below which a fading tree's pixels are dropped? `tree-lighting.md` lists both as
   open. libspt takes the first as an argument and leaves the second to the engine.

## 3. From the viewer

1. **The alpha test of branches in Oblivion.** *Passes* in `tree-lighting.md` says that Oblivion draws branches
   without an alpha test. *LOD in play* in `spt-in-play.md` says that each part comes with a value that both
   games use the same way, which `spt-lod-alpha-test` shows. The viewer tests branches too. Which
   is right for a branch? It only shows where a bark texture's alpha is 84 or less.
2. **Which normal maps count as having an alpha channel.** Highlights need one (*Passes* in
   `tree-lighting.md`). Does a DXT1 file, which can have one bit of alpha, count? The viewer says no.
3. **Tangents and binormals that aren't numbers.** The games draw a NaN branch normal as (0, 0, 1). What do they do
   with a NaN tangent or binormal? The viewer uses (1, 0, 0) and (0, 1, 0).
