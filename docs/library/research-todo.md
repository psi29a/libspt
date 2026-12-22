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

## 1. Inputs of oracles that exist

The library has the code, but its tests can't repeat these runs.

1. `spt-leaf-lighting`, `spt-fo3-leaf-lighting`: the two lights. For each, is
   it directional or positional, its direction or position, its colours and its
   attenuation; and which values of the tree were changed for the run?
2. `spt-leaf-cpu-wind`, `spt-fo3-leaf-cpu-wind`: the wind matrices, how many
   there are, and the first one's number.
3. `spt-fronds`, `spt-fo3-fronds`: what do `guides_sha256` and `extra_sha256`
   hash, in which order and number format?
4. `spt-curves`: at which *x* and with which seed are the curves read? The tests
   use 0, 0.1, 0.25, 0.333, 0.5, 0.77, 0.999 and 1 with seed 12345, found by
   trying. Please confirm them in the specification.
5. `spt-growth-trace`: it ends after 3000 draws for fo3/pine01, which makes 19940.
   Please write that limit down.

## 2. Wind and drawing in play

OpenMW needs these to show trees as the games do. They are in `spt-in-play.md`,
but nothing has checked them by number.

1. An oracle for the four wind matrices over several frames, for both games: a
   constant wind, a changing wind, no wind, and wind that starts again after
   none. With the phases after each frame.
2. Where do the phases start, and is the previous wind speed kept through frames
   without wind? What happens when the previous speed is 0 and the new one isn't?
3. An oracle for the leaves' rock and rustle amounts and times over the same
   frames, also with sway influences other than 1.
4. *Drawing leaves* and *Drawing branches* use the matrices on positions scaled
   to the tree's size in play. Is the wind moved about the tree's own origin,
   and does the reference's rotation turn the wind with it?
5. *Textures* says the corners' *v* change places when the leaf maps don't all
   name the same texture. How are the names compared: with or without folders,
   and does case matter? How many shipped trees does it concern?
6. How does the engine use the alpha-test value of a LOD that fades: as the
   reference of a greater-than or a greater-or-equal test? Is anything blended?
7. The card number has room for 12 cards. What does the engine do with a tree
   whose leaf maps need more?

## 3. Oracles for facts without one

1. The LOD level from the distance, both games: at, below, between and above the
   near and far distances, and with near equal to far.
2. The tree as Fallout 3 grows it in play. `spt-in-play`, `spt-in-play-arrays`
   and `spt-record-dimming` come from Oblivion's code only.
3. `spt-missing-blocks`, `spt-cross-sections` and `spt-growth-trace` from Fallout
   3's code.
4. The joined physics shapes for a sphere, a capsule, a box, and several objects,
   with a tree and a reference scale other than 1.
5. Which trees get a distant billboard in Oblivion, at the edges: a width of 200
   and 201, a height of 350 and 351, 0, and negative values.
6. The corners of a placed distant tree in Fallout 3, for a few rotations and
   scales.
7. The seed for a reference's byte, at and past the length of the list.
8. A made-up file with a 7000 block, through growth: the leaves of each LOD, and
   what its wind weight, colour and shade become.

## 4. Files that no game ships, but mods may

The library throws an error in these cases, except where noted. What do the
games do?

01. A tag twice in one block, and a whole block twice after the header. Does the
    second value replace the first, or add to it?
02. A level, leaf map, leaf LOD, leaf card, frond texture or 9005 block with no
    fields, and a header with no blocks. The specification settles this for whole
    blocks only: is it the same error?
03. A 7000 block without LODs; 15000 or 16000 in a tree without levels.
04. A negative number of levels, leaf maps, frond textures, curve points or LODs
    in a 7000 block.
05. A curve text that ends before all its numbers, or has a number too large for
    a float.
06. A missing value that growth needs: what does each field of 1002, the levels,
    1004, 8000, 9000 and 13000 start as?
07. A missing curve, or one with a single point: which values does the tree get?
08. A branch level with 0 or fewer segments around or along it, or a leaf level
    with 6009 = 0.
09. A leaf LOD fade (9003, 9004, 16014) that divides by 0.
10. Seed 1 in the file and 1 given to growth, so that neither names a seed.
11. The second 7000 block, or one that isn't straight after the header. The
    library stops reading there.
12. A negative number of branch, leaf or frond LODs (9007, 9011, 13009). This
    gives no error: the library takes it as no LODs.
13. Where does a composite map store the rectangle for self-shadow coordinates?
    This gives no error: growth returns coordinates that aren't mapped into it.

## 5. Distant trees of the later games

New subjects, each its own specification. The library can't start on a reader
before them.

1. **Skyrim, Skyrim SE:** the `.btt` files, the `.lst` files and the atlas. They
   are at `meshes\terrain\<worldspace>\trees\<worldspace>.<level>.<x>.<y>.btt`,
   `meshes\terrain\<worldspace>\trees\<worldspace>.lst` and
   `textures\terrain\<worldspace>\trees\<worldspace>treelod.dds`. Mostly [file]
   facts, since the Steam executables can't be studied. Do the two editions'
   files differ? What are the values that look unused? Some worldspaces have a
   `.lst` without any `.btt`: what does an empty list look like?
2. **Skyrim:** how a distant tree is drawn: its shape, its size, its turn
   towards the camera or not, and its colour, as far as compiled shaders and
   public documentation tell.
3. **Fallout 4:** how distant trees are drawn, what its two `.lst` files hold, and
   whether `.bto` files belong in this library or with the NIF reader.
4. **Fallout 3:** at which distances the game uses the level 4 and level 8
   blocks, and whether a tree can be in both.
5. **Oblivion:** when a billboard changes to the grown tree. The fade distances,
   the range in cells, the blending and the mipmap bias are marked \[hypothesis\]:
   can an observation or an oracle confirm them?
6. **Oblivion:** a billboard's place comes from the horizontal part of the view
   direction, normalised. What happens when the camera looks straight up or down?
7. **Fallout 3:** the colour uses "the z of the sun's direction". Is that the
   direction toward the sun or the light's direction of travel, and is it clamped
   at 0? An oracle for a few sun directions would settle it. The library has no
   function for this light until then.
8. Does any tree data inside NIF meshes, such as wind or LOD, need this library,
   or does it stay with the NIF reader? For Fallout 3, New Vegas, Skyrim and
   Fallout 4.

## 6. Hypotheses to settle

1. The seed list is SNAM and the reference's byte XSED. The plugin files can
   confirm both. Do shipped references have XSED, and do all tree records have
   seeds?
2. New Vegas: do its trees follow Fallout 3's arithmetic and seeds? Only with a
   build without copy protection; otherwise please say that it stays open.
3. 8002, 8003, 8009, 10004 and the sizes of 12002 and 12003 are marked
   [hypothesis] in `spt-format.md`. `spt-in-play.md` seems to settle the last
   two.
4. Do the games' worker threads run the x87 at 53 bits? An observation on one
   would settle which bits are right in play.

## 7. Damaged or outdated text in the specification

1. `spt-growth.md`, *Wind on the CPU*: in the formula for *Mc*, two plus signs at
   the start of a line seem to have become list dashes, so they read as minus.
2. `spt-in-play.md`, *Test cases*: the row *Wind speed 0* stops at *s* = | sin 0 |.
   The bars of the absolute value probably ended the table cell.
3. `spt-growth.md`, *The tree's seed*: "Trees made from one file with different
   seeds are kept apart" is tagged both [hypothesis] and [decompiled], and
   `spt-in-play.md` says that one record keeps one tree. Which is right for two
   records that use the same file?
4. `spt-in-play.md`, *Light*: "the fractions of *z* and of the scale are 0.97 for
   all 104,243 trees". Reading every `.lod` file in `Oblivion - Meshes.bsa` and
   `DLCShiveringIsles - Meshes.bsa` gives 105,399 trees. The scale's fraction is
   always 0.97, but that of *z* isn't for 203 trees, and that of *x* is neither 0
   nor 0.5 for 398. They are in `camoranparadise`, `ms14world`, `ms37world`,
   `oblivionmqkvatch` and `palepassworld`, so light does differ per tree there. Which
   files did the first count leave out?
