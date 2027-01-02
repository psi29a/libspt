# How the games light a grown tree

|  |  |
| -- | -- |
| Specification version | 11 |
| Games | Oblivion, Shivering Isles, Fallout 3; the shaders of New Vegas |

What Oblivion and Fallout 3 compute for each pixel of a grown tree's branches
and leaves, what their unused frond shaders compute, and which set of shaders
each graphics card gets. [spt-in-play.md](spt-in-play.md) covers where the
vertices go (wind, leaf cards) and the distant billboards. A library that only
grows trees needs none of this; an engine that wants the games' look does.

## Versions

| Version | Change |
| -- | -- |
| 1 | First version |
| 2 | Fallout 3's fade of highlights with distance, and what it drops of a fading branch |
| 3 | Neither game alpha-tests branches; which normal map formats count as having an alpha channel; what a NaN normal, tangent or binormal becomes |
| 4 | What the canopy shadow is, with a document on shadows for each game; the flag that also turns highlights on |
| 5 | Where the sun's light comes from: a room's two angles, and the hour outdoors; the fog's distance isn't the distance from the camera; a room's fog |
| 6 | Corrected: with high dynamic range, Oblivion's leaves get the sunlight dimmer as well as the tree dimmer, rooms have no sunlight dimmer, and both come from the weather. Lamps close to a tree, measured in both games. An oracle for a room's fog |
| 7 | The colour of sunlight over the day; the sun's place on the sky confirmed by running both games' code; a room's tree dimmer is that of the weather, and its light's *fade* does nothing |
| 8 | Which lamps light a tree, in which order, and how they fade with distance |
| 9 | The choice, order and fade of lamps seen in Oblivion |
| 10 | Corrected: in an Oblivion room the fog's colour decides whether the sun gives highlights, not the sun's |
| 11 | The same in Fallout 3 |

## Sources

Tags as in [README.md](README.md). In this document:

- **[game]**: the compiled shaders in the games' `Data\Shaders` folder and the
  games' settings.
- **[decompiled]**: read in the executables of Oblivion and Fallout 3.
- **[observed]**: a `RendererInfo.txt` that Oblivion wrote on a card with an
  AMD driver, and pictures of made-up rooms taken in the games.
- **[oracle: spt-branch-pixels]**, **[oracle: spt-fo3-branch-pixels]**: every
  way to draw a branch below except the shadow receiver, the games' vertex and
  pixel shaders run one after the other on chosen inputs.
- **[oracle: spt-leaf-pixels]**, **[oracle: spt-fo3-leaf-pixels]**: the same
  for leaves.
- **[oracle: spt-frond-pixels]**, **[oracle: spt-fo3-frond-pixels]**: the
  frond shaders, vertex and pixel separately.
- **[oracle: spt-attenuation-map]**, **[oracle: spt-fo3-attenuation-map]**:
  texels of the attenuation texture, made by the games' code.
- **[oracle: spt-fo3-highlight-fade]**: Fallout 3's code from the settings, the
  camera and an object's bounding sphere to what each light's highlight is
  multiplied by.
- **[oracle: spt-fo3-highlight-passes]**: how many passes Fallout 3 chooses for
  a branch at a distance *d* with 0 to 4 point lights, with highlights and for
  the same branch without. `highlights_drawn` is 1 where the two differ.
- **[oracle: spt-fo3-fading-branches]**: which pixels of a fading branch its
  shaders drop, with the reference its code sets.
- **[oracle: spt-part-alpha-test]**, **[oracle: spt-fo3-part-alpha-test]**: each
  game's code making a branch part and a leaf part of a grown tree, and then giving
  them a series of alpha-test values.
- **[oracle: spt-highlight-formats]**, **[oracle: spt-fo3-highlight-formats]**:
  whether each game draws highlights with a normal map of a Direct3D format.
- **[oracle: spt-spoilt-branch-vertices]**, **\[oracle:
  spt-fo3-spoilt-branch-vertices\]**: one vertex of a grown branch, with one
  number of its normal, tangent or binormal made NaN, as each game hands it to the
  graphics card.
- **[oracle: spt-branch-nans]**: how many vertices of each shipped tree have a
  NaN in each of the three.
- **[oracle: spt-lamp-fade]**, **[oracle: spt-fo3-lamp-fade]**: whether each game still uses a
  lamp, and its fade, by the camera's place, the lamp's sphere and the two distances.
- **[oracle: spt-lamp-view]**, **[oracle: spt-fo3-lamp-view]**: whether a lamp is used when its
  sphere lies across or outside one side of the camera's view. *x* times the plane's normal less
  `plane_distance` is the distance inside.
- **[oracle: spt-lamp-order]**, **[oracle: spt-fo3-lamp-order]**: the place each of 2 to 6 lamps gets
  in an object's list, whether it `reaches` the object, and the order they were `added` in.
- **[oracle: spt-shader-package]**, **[oracle: spt-fo3-shader-package]**: the
  package each game's code chooses.
- **[oracle: spt-room-fog]**, **[oracle: spt-fo3-room-fog]**: the games setting a room's
  fog. `record_start` and `record_end` are what the room's record has, `start` and `end` what
  the game uses.
- **[oracle: spt-room-light]**, **[oracle: spt-fo3-room-light]**: the direction the
  light travels in a room, by the two angles of its record.
  **[oracle: spt-fo3-room-light-template]**: the same with a lighting template.
- **[oracle: spt-sunlight]**, **[oracle: spt-fo3-sunlight]**: the direction the sunlight
  travels outdoors, by the hour, the climate's times and the game's settings. The
  first path in each file is the one the game ships.

The shaders were run in double precision, from every package numbered 2 and
up. In the tables, `clamped` and `old` are packages 2 to 9, `high_range` and
`light`, `new` and `pixel` packages 10 to 19 (*Shader packages*). Shaders that differ
between packages of one group gave the same result to 1e-9.

## Words used here

- *clamp(x)*: *x* limited to 0…1.
- *unit(v)*: *v* divided by its length.
- Light directions point toward the light.
- *P* is the vertex position after wind, in the tree's space; the light
  positions and directions and the camera position are in that space too.
- Colours multiply component by component.

## Shader packages

Each game ships its shaders compiled several times, as
`shaderpackageNNN.sdp`, and loads one package. Oblivion has 001 to 019,
Fallout 3 has 002, 003, 004, 006, 007 and 009 to 019. New Vegas ships the same
16 files as Fallout 3, byte for byte. [game]

Three things make a difference for trees: [game]

| Packages | Light on branches | Sun dimmer on leaves | Fog |
| -- | -- | -- | -- |
| 1 (Oblivion only) | shader model 1, not specified here | no |  |
| 2 to 9 | *clamped* | no | linear in Oblivion, a power in Fallout 3 |
| 10 to 19 | *high range* | yes | the same |

For branches and leaves, all other differences between packages within a group
change the order of the instructions but not the result (*Fronds* has theirs). [oracle: spt-branch-pixels] \[oracle:
spt-fo3-branch-pixels\] [oracle: spt-leaf-pixels] \[oracle:
spt-fo3-leaf-pixels\]

### Which package a game loads

Both games use one rule. [decompiled] [oracle: spt-shader-package] \[oracle:
spt-fo3-shader-package\] The inputs are the pixel and vertex shader versions
the card reports, the file name of its driver, the number of instruction slots
it reports for pixel shader 2.x, and whether high dynamic range (HDR) is on.

1. If either shader version is 0, no package fits (0).
2. If either is 1, or `bForce1XShaders` (`[Display]`) is on: package 1.
3. Otherwise by the driver's file name, in any case of letters:

| Driver name starts with | Slots | No HDR | HDR | HDR, long shaders |
| -- | -- | -- | -- | -- |
| `nv` | up to 96 | 5 | 5 | 5 |
| `nv` | more than 96 | 3 (4 with long shaders) | 10 | 12 |
| `ati` | up to 96 | 8 | 8 | 8 |
| `ati` | more than 96 | 6 (7 with long shaders) | 14 | 16 |
| anything else | any | 2 | 2 | 2 |

With HDR, packages 10, 12, 14 and 16 become 11, 13, 15 and 17 when the card
can filter half-float textures.

*Long shaders* means more than 255 slots in Oblivion, and in Fallout 3
pixel and vertex shader version 3 or higher.

HDR is on when `bDoHighDynamicRange` (`[BlurShaderHDR]`) is on and the card
can blend into half-float textures; Oblivion also needs
`bDoImageSpaceEffects` (`[Display]`). Shader versions below 2 turn it off.
[decompiled]

So a current card with HDR gets 13 with an NVIDIA driver, 17 with an AMD one,
and 2 with any other, such as Intel's. On an AMD card with 512 slots, HDR and
filtering, Oblivion reports package 17. Fallout 3 under Proton, where the driver has NVIDIA's name, reports 13. [observed] Packages 9, 18
and 19 are never chosen. [decompiled] In Fallout 3 the rule can also give 1, 5 and 8, which don't
ship. [game] Each game writes its choice to `RendererInfo.txt` as `Shader Package`. [decompiled] [observed]

A driver's name decides this, not its abilities, so an engine that wants one
look should take 10 to 19, which NVIDIA and AMD cards get with HDR on.

## The sun's dimmers

With high dynamic range Oblivion makes the sun stronger with two numbers, the *sunlight dimmer*
and the *tree dimmer*. Despite the names they are mostly above 1. [game]

|  | Outdoors | In a room |
| -- | -- | -- |
| Branches | sun · sunlight dimmer | sun |
| Leaves | sun · sunlight dimmer · **tree dimmer** | sun · tree dimmer |

[decompiled] [observed] So outdoors the leaves get **both**. Neither touches the ambient light or a lamp.
Without high dynamic range there is neither.

- Outdoors both come from the weather: the last three of the 14 floats in the subrecord HNAM
  of its record (WTHR) are the dimmers for sunlight, grass and trees. While one weather changes into another,
  the values blend with it. Where one isn't above 0, the setting counts instead:
  `fSunlightDimmer` (1.3) and `fTreeDimmer` (1.2) in `[BlurShaderHDR]`. [decompiled]
- 10 of the 37 weathers in `Oblivion.esm` have 1.3 for sunlight and 1.2 for trees. The others have
  0.5 to 2 for sunlight and 1 to 2 for trees, one has only zeros. [game]
- Fallout 3 has the same two numbers and leaves out the sunlight dimmer in a room in the same way.
  Its values come from the image space, or from the settings `fSunlightDimmer` (1.5) and
  `fTreeDimmer` (1). [decompiled] [game] In a room its leaves had the sun at 1.00 and 0.99 times the plain strength. [observed]
  Outdoors wasn't measured.
- **In an Oblivion room the tree dimmer is still the weather's.** The sky goes on having a weather inside, though none is
  seen. Weathers with 1, 1.2, 1.5 and 2 for trees, forced while standing in one room, made its leaves
  brighter in even steps. 1 and 2 for sunlight looked the same. [observed] With no change of weather it was 1.2,
  which most clear weathers have, also with `fTreeDimmer` at 2. [observed]

## Where the sun's light comes from

*x* points east, *y* north and *z* up. The games compute the way the light **travels**.
*L*, the direction toward the light that the formulas below use, is the opposite, and
both games bring it to length 1 before the shaders see it. [decompiled]

### In a room

A room's record (CELL) has its lighting in the subrecord XCLL, with two whole numbers
in degrees: *a* at byte 20 and *u* at byte 24. [game] The light travels toward
[oracle: spt-room-light] [oracle: spt-fo3-room-light]

(cos *a* · cos *u*, −sin *a* · cos *u*, sin *u*)

so *L* = (−cos *a* · cos *u*, sin *a* · cos *u*, −sin *u*).

- *a* = *u* = 0, what 1522 of Oblivion's 1770 rooms and 400 of Fallout 3's 421 have, is a
  level light from the west. [game]
- **A *u* from 1 to 179 lights the room from below.** For a light from above *u* has to be from
  181 to 359. Oblivion has 91 rooms with *a* = 0 and *u* = 45. [game]
- The games read both numbers as **unsigned**. A negative angle becomes one close to
  2³² degrees, too large for a 32-bit float to tell its last degrees apart, so in the
  oracles every small negative *u* gives the same light, from 42.7° above the horizon. No room of either game has a negative angle. [game] An engine
  can take such an angle as it is meant.
- In Fallout 3 a room can take both angles from its lighting template instead (LTMP,
  record LGTM), when bit 0x20 of what it inherits (LNAM) is set.
  [oracle: spt-fo3-room-light-template]
- A room's fog runs from the float at byte 12 to the float at byte 16. When the end isn't above
  0 or is past 163,840, it is 163,840. When the start isn't above 0 or is past the
  end, it is **0.17 times the end**, rounded; exactly, the factor
  is 0.17000001668930054, one float above the nearest to 0.17. [oracle: spt-room-fog] [oracle: spt-fo3-room-fog] So a room with a start of 0
  has no fog up close. Two rooms photographed in Oblivion agree. [observed]
- **In Fallout 3 without high dynamic range the fog's colour is dimmed** by the sun's dimmer
  divided by 3.75. [decompiled] [observed] The sun's dimmer is the image space's, or
  `fSunlightDimmer` when there is none. In two rooms run that way trees faded toward 0.4 times
  the room's fog colour, (51, 51, 64) for (128, 128, 160), which is a dimmer of 1.5. The empty background
  behind them has the full colour. [observed] With high dynamic range, and in Oblivion, the
  colour is as it is in the record. [decompiled] Oblivion's rooms agree without high dynamic range and
  Fallout 3's with it: a trunk behind 79 % of fog showed a fog colour of 0.92 times the
  background, not 0.4. [observed]
- XCLL also has a *fade* for this light, at byte 28. **It does nothing**: rooms with 0, 0.25, 1 and 4 look the same in
  both games, [observed] and no code was found that reads it. [decompiled] It is 1 in all but 6 of
  Oblivion's rooms and 2 of Fallout 3's. [game]

### Outdoors

The light follows the hour *h*, from 0 to 24, but not the way the sun on the sky does. The
climate's record (CLMT) has four times in TNAM, in tens of minutes: sunrise from *t₀* to
*t₁*, sunset from *t₂* to *t₃*. [game]

| Setting | Oblivion | Fallout 3 |
| -- | -- | -- |
| *X*, `fSunXExtreme` | −400 | 800 |
| *Y*, `fSunYExtreme` | 25 | −100 |
| *Z*, `fSunZExtreme` | −100 | −100 |
| *F*, `fSunAlphaTransTime`, in hours | 0.5 | 2 |

These are the values in play: Oblivion's last one and Fallout 3's first three come from
`Oblivion.esm` and `Fallout3.esm`, which change those in the executables. [game]

1. Oblivion: rise = *t₀* / 6 − *F* / 2 and fall = *t₃* / 6 + *F* / 2.
   [oracle: spt-sunlight]
   Fallout 3: rise = (*t₀* + *t₁*) / 12 − *F* / 2 and fall = (*t₂* + *t₃*) / 12 + *F* / 2.
   [oracle: spt-fo3-sunlight]
2. By day, rise < *h* < fall: *e* = 1 − 2 · (*h* − rise) / (fall − rise).
   Otherwise, with *n* the hours since the last fall: *e* = 2 · *n* / (24 − (fall − rise)) − 1.
   [oracle: spt-sunlight] [oracle: spt-fo3-sunlight]
3. The light travels toward (*e* · *X*, *Y*, *Z*) in Oblivion and (−*e* · *X*, *Y*, *Z*) in
   Fallout 3. [oracle: spt-sunlight] [oracle: spt-fo3-sunlight]

With the shipped settings:

- In the morning the light comes from the east and in the evening from the west. Around
  the middle of the day it comes from almost straight above in Oblivion, but 14° from it to
  the south. In Fallout 3 it is 45° high at its highest and comes from the north.
- The light never goes below the horizon. It stands 14° above it at sunrise in Oblivion and 7° in
  Fallout 3.
- At night the light goes back from west to east.

The sun drawn on the sky is at (−*e* · *X*, *Y*, |*X*| − |*e* · *X*|) in Oblivion and
(*e* · *X*, *Y*, |*X*| − |*e* · *X*|) in Fallout 3, seen from the camera, so it does touch the
horizon, and it is never quite where the light comes from. [oracle: spt-sun-in-sky]
[oracle: spt-fo3-sun-in-sky]

**The light's colour** is a mix of four colours of the weather's record (WTHR): its sunlight at sunrise,
by day, at sunset and at night. Both games mix them the same way. [oracle: spt-sunlight-colour]
[oracle: spt-fo3-sunlight-colour]

- With *E* = `fDaytimeColorExtension`, in hours, there are two twilights: from *t₀* / 6 − *E* to *t₁* / 6,
  and from *t₂* / 6 to *t₃* / 6 + *E*.
- In a twilight the colour is that of sunrise or sunset in the middle and changes evenly to both ends:
  to night's before sunrise and after sunset, to the day's in between.
- Between the twilights it is the day's colour, and at night the night's.
- *E* is 1 in Oblivion, where `Oblivion.esm` changes the executable's 0.5, and 0.5 in Fallout 3. [game]

The mix is the same for red, green and blue. While a new weather arrives, the light is *w* · its mix + (1 − *w*) · the last
weather's mix, with *w* the part of it that has come, from 0 to 1. [oracle: spt-sunlight-mix]
[oracle: spt-fo3-sunlight-mix]

## Which lamps light a tree

This is for an engine that places lamps; a library that only grows trees needs none of it. Both
games do the same, and not only for trees. [decompiled] An *object* here is one drawn part, so a
tree's branches and its leaves each have a list of their own. Distances are between centres,
and every lamp is a sphere with its radius.

1. **Reach.** A lamp gets on an object's list when the distance from the lamp to the centre of the
   object's bounding sphere, less that sphere's radius, is below the lamp's radius.
   [oracle: spt-lamp-order] [oracle: spt-fo3-lamp-order] The nodes above the object have to pass the same test.
   [decompiled]
2. **Order.** The list is sorted by *that distance less the object's radius, divided by the
   lamp's radius*, smallest first. Equal lamps stay in the order they were added. **Brightness and
   colour don't count**, so a dim lamp can come before a bright one. [oracle: spt-lamp-order]
   [oracle: spt-fo3-lamp-order]
3. **Left out.** A lamp is skipped while its sphere is completely outside the camera's view.
   [oracle: spt-lamp-view] [oracle: spt-fo3-lamp-view]
4. **Fade.** *d* = the distance from the camera to the lamp, less the lamp's radius. The fade is 1 if
   *d* < start or end = 0, and 1 − (*d* − start) / (end − start) up to the end. Beyond it the
   lamp is skipped. [oracle: spt-lamp-fade] [oracle: spt-fo3-lamp-fade] So it goes by the distance to
   the edge of the lamp's light, not to the tree.
   - Oblivion: start = `fLightLOD1` and end = `fLightLOD2` (`[Display]`), 1000 and 1500 in the INI
     it ships. [decompiled] [file]
   - Fallout 3: start = `fLightLODStartFade` and end = start + `fLightLODRange` (`[Display]`). The
     INI files it ships give 500 for the range, and 1000 for `fLightLODDefaultStartFade`. [decompiled] [file] *d* is
     multiplied by the camera's level-of-detail factor of *Highlights fade with distance*. [decompiled]

Leaves take the first lamp of their list that isn't skipped (*Leaves*), branches take all of them (*Passes*).
[decompiled] So near two lamps it's the order of step 2 that decides which one the leaves get.

Seen in Oblivion, with a red and a green lamp next to an oak: [observed]

- A dim lamp 600 units away lights the crown alone, next to one almost three times as bright 1100 away with the same
  radius. That stays so with the colours swapped, and with the lamps added the other way round. The trunk and the
  twigs are lit by both.
- With equal brightness, a lamp 1100 away with radius 5000 wins from one 600 away with radius 500.
- A lamp with *d* = 1251 lights the leaves 0.48 times as much as with 630, where the rule says 0.50. At 1499 and
  1717 nothing is left of it.

## Branches

### Inputs

| Input | What the games put in |
| -- | -- |
| base | the branch texture at the pixel |
| bump | the normal map at the pixel (spt-in-play.md, *Drawing branches*), a flat one (128, 128, 255) if there is none |
| shade | the branch vertex colour's green byte / 255 |
| ambient | the ambient light's colour · the light's dimmer |
| sun | the sun's colour · its dimmer; with HDR outdoors also times the sunlight dimmer (*The sun's dimmers*) |
| each point light | its colour · its dimmer · its fade (*Which lamps light a tree*); position and radius |
| gloss | 4, the glossiness of the engine's own default material |
| fade | the material's alpha, 1 for a tree that isn't fading |

All [decompiled].

The file's
materials for branches, leaves and fronds (8003, 8005 and 8009) never reach a
shader: the games give trees no material from the file, so the renderer falls
back to its default, whatever 8003 says about shininess. [decompiled] The games also set 8004 to dynamic leaf lighting before growth
(spt-growth.md, *What the games set before growth*), so nothing that only
works in static lighting shows in play. [decompiled]

The *shade* is where the colours of the branch vertices end up: 1 when branch
dimming is 0, darker with the tree record's branch dimming (spt-in-play.md,
*Branch colours*). Both games copy that byte into each branch vertex, next to
the wind weight and wind matrix, and turn its use on. [decompiled] The shader
multiplies the texture by it. [game]

### Formulas

*T*, *B* and *N₀* are the vertex's tangent, binormal and normal. For each light
with direction *L* (for a point light at *Q*, *L* = unit(*Q* − *P*)), and with
the camera at *E*: [oracle: spt-branch-pixels] [oracle: spt-fo3-branch-pixels]

1. *n* = unit(2 · (bump.rgb − 0.5)).
2. *l* = unit(*T* · *L*, *B* · *L*, *N₀* · *L*); *d* = *n* · *l*.
3. *H* = unit(*L* + unit(*E* − *P*)); *h* = unit(*T* · *H*, *B* · *H*, *N₀* · *H*).
4. Attenuation *a* = max(1 − |*Q* − *P*|² / radius², 0) for a point light, 1
   for the sun.
5. Shadow *s* = 1 + mask · (canopy texture.rgb − 1) for the sun when shadows are
   drawn, else 1.
6. Diffuse = colour · clamp(*d*) · *a* · *s*. In packages 2 to 9, colour ·
   clamp(*d*) is limited to 1 before the other two factors.
7. Shine *g* = bump.alpha · clamp(*n* · *h*)^gloss. When *d* ≤ 0.2, *g* is
   multiplied by max(*d* + 0.5, 0), so the highlight drops by almost a third
   at once at *d* = 0.2 and is gone at *d* = −0.5.
8. Specular = clamp(colour · *g* · *a*) · *s*.

A NaN normal is replaced with (0, 0, 1) before drawing, whichever of its numbers
is NaN. The tangent and the binormal aren't checked: a NaN in one of them goes to
the graphics card as it is. [oracle: spt-spoilt-branch-vertices] \[oracle:
spt-fo3-spoilt-branch-vertices\] What is drawn then depends on the card
[hypothesis], so any finite vector will do in a library. It doesn't come up with
the shipped trees: none of their branch vertices has a NaN tangent or binormal,
not even where the normal is NaN.
[oracle: spt-branch-nans]

*L*, *H* and the point light's offset are computed per vertex and
interpolated. Per pixel, point lights' *l* and every *h* are brought back to
length 1, the sun's *l* only in the separate specular passes. [game]

The pixel of an ordinary branch is then: [oracle: spt-branch-pixels] \[oracle:
spt-fo3-branch-pixels\]

1. light = max(ambient + sum of the diffuse terms, 0). Packages 2 to 9 limit it
   to 1 as well.
2. colour = light · base.rgb · shade + sum of the specular terms.
3. Fog: colour + *f* · (fog colour − colour), with *f* = 1 − clamp((end −
   distance) / (end − start)). Fallout 3 then raises *f* to the fog's power. The
   distance is the length of the vertex's clip-space (*x*, *y*, *z*), as for billboards
   (spt-in-play.md, *Fog, alpha and fade*), **not** the distance from the camera. With a field
   of view under 90° that gives more fog at the edges of the picture.
4. alpha = base.alpha · fade.

Fallout 3 differs in two more ways: [oracle: spt-fo3-branch-pixels]

- When fade is below 1, it drops every pixel whose texture alpha is below 1
  (255 of 255) and keeps those at exactly 1. With fade at 1 it drops nothing.
  See *Fading branches in Fallout 3*.
- The sun's specular in this pass is multiplied by the *highlight fade* before
  the clamp: clamp(colour · *g* · highlight fade) · *s*. The point light's
  isn't. See *Highlights fade with distance*.

### Highlights fade with distance

Both games draw highlights only near the camera. [decompiled] In Fallout 3,
for each branch object: [decompiled] [oracle: spt-fo3-highlight-fade]

1. *d* = the distance from the camera to the centre of the object's bounding
   sphere, less the sphere's radius. It is negative inside the sphere. The game
   also multiplies it by a level-of-detail factor that the camera carries, 1
   when a camera is made; no code that sets another was found. [decompiled]
2. start = `fSpecularLODStartFade`, end = start + `fSpecularLODRange` (both
   `[Display]`).
3. Highlight fade = 1 if *d* < start or end ≤ 0; 0 if *d* ≥ end; otherwise 1
   − (*d* − start) / (end − start).

So it lies between 0 and 1. It belongs to the whole object, not to a pixel, and
no material, texture, weather or tree record changes it. [decompiled]

| Setting | Built in | Shipped files |
| -- | -- | -- |
| `fSpecularLODStartFade` | the built-in `fSpecularLODDefaultStartFade`, 500 | 200, 500, 1000 and 2000 in the low, medium, high and very high presets |
| `fSpecularLODRange` | 300 | 300 |

The built-in values are [decompiled], the shipped ones [game]. The options menu
moves the start between `fSpecularLODMinStartFade` (200) and
`fSpecularLODMaxStartFade` (600 built in, 2000 in the shipped file).
[decompiled] [game]

What it multiplies: [decompiled] [oracle: spt-fo3-highlight-fade]

| Highlight | Drawn with the texture in one pass | In a pass of its own (*Passes*) |
| -- | -- | -- |
| the sun's | times the highlight fade | colour times the highlight fade |
| a point light's | not faded | colour times the highlight fade |

From *d* = end on, the object gets no highlights at all: the game chooses the
passes of an object without any. So in one pass the point light's highlight, not
faded before, stops at once there. With end = 0 this never happens, at any
distance. A negative end contradicts itself: the fade is 1, but from *d* = end on
there are no highlights either. No shipped file has one.
[oracle: spt-fo3-highlight-passes]

Oblivion's fade is the same line between two settings of its own, the end
given directly (*Passes*). [decompiled]

### Fading branches in Fallout 3

Fade is below 1 only while the engine fades the whole tree in or out.
[decompiled] The alpha a pixel is tested against is always 1. The object's own alpha
test, the settings, the file and the tree's record don't change it. The test is
"texture alpha ≥ 1 is kept", made before the alpha is multiplied by fade.
[decompiled] [oracle: spt-fo3-fading-branches]

The bark textures that Fallout 3 ships for its trees are all DXT1 without a
transparent texel, in every mipmap. [game] So nothing is ever dropped in the
unmodified game. A mod's bark with an alpha channel loses every pixel below
full alpha, and those filtering makes so, for as long as the tree is fading.

### Attenuation texture

The games read *a* from a 128 × 128 texture they make at start-up. Texel (*x*,
*y*) holds floor(255 · min(*u*² + *v*², 1)) in all three channels, with *u* =
|*x* − 63.5| / 63.5 and *v* the same of *y*. [oracle: spt-attenuation-map]
[oracle: spt-fo3-attenuation-map] The shader reads it twice, at the first two
coordinates of (*Q* − *P*) / radius · ½ + ½ and at (the third, ½), and takes
clamp(1 − first − second). [game] That is the formula of step 4 in steps of
1/255; the oracles of the shaders use the formula itself. Fallout 3's additive
specular computes it without the texture. [game]

### Passes

With at most one point light, a branch is drawn once, with everything above in
one pass, provided that: [decompiled]

- in Oblivion, the specular fade (below) is exactly 1; Fallout 3's one pass
  takes the highlight fade instead, and
- there isn't both a point light and a shadow.

Oblivion ships no pixel shader for a highlight, a point light and a shadow
together, and its code never asks for it. [game] [decompiled] Fallout 3 ships
one. [game]

Otherwise the games split the work: [decompiled]

1. With at most one point light: the pass above without specular. With two or
   more: a pass without the texture (ambient, sun and the first two lights),
   then the other lights two or three at a time, added; then the texture
   times shade, multiplied onto the result. The fog can't be part of these;
   a shader ships that draws the fog colour with *f* as its alpha. [game]
2. The specular terms, one pass for the sun and then the point lights, added.
   Oblivion draws one light per pass, Fallout 3 up to three.

The added passes draw only where the branch is already the nearest surface,
and don't write depth. [decompiled] Their pixels, before blending: \[oracle:
spt-branch-pixels\] [oracle: spt-fo3-branch-pixels]

| Pass | rgb | alpha |
| -- | -- | -- |
| light without texture | ambient + diffuse terms, not limited | base.alpha |
| two or three point lights | sum of the diffuse terms; at most 1 in packages 2 to 9 | 1 |
| sun specular | clamp(colour · *g* · *s*) | sum of the three before the clamp |
| one point light's specular | clamp(colour · *g* · *a*) | sum of the three before the clamp |
| two or three lights' specular, Fallout 3 | clamp(sum of colour · *g* · *a*) | clamp(sum of *g* · *a*) |

An engine that lights a pixel in one go should use the single-pass formula
with every light in its sums.

- Specular is drawn only if the normal map has an alpha channel. [decompiled] What counts is the texture's format, not its texels, and it
  is the same in both games: DXT3, DXT5, and uncompressed with red, green, blue
  and alpha (A8R8G8B8, A8B8G8R8, A1R5G5B5, A4R4G4B4). **DXT1 doesn't count**, also
  when it has transparent texels, and neither do DXT2 and DXT4.
  [oracle: spt-highlight-formats] [oracle: spt-fo3-highlight-formats]
  Environment mapping would turn highlights on with any normal map, but nothing found in
  either game gives it to a tree. [oracle: spt-environment-map-flag]
  [oracle: spt-fo3-highlight-flags] [hypothesis]
- **The sun's specular** is also left out when the sun's highlight colour is black, in both games. That is a second colour
  next to the sun's own: outdoors the same one, [decompiled] but **in a room the fog's colour**. A room with black fog
  has no highlights from the sun, and with any other fog they are there in full, in the sun's own colour. Lamps keep theirs.
  [oracle: object-light-passes] [oracle: object-light-room-highlight] [oracle: spt-fo3-sun-highlight] \[oracle:
  spt-fo3-room-highlight\] Seen on ordinary objects, which go
  through the same code ([object-lighting.md](object-lighting.md)). [observed] In Fallout 3 it was
  only read and run, not seen on screen.
- So most shipped bark in Oblivion has no highlights: DXT1 is the format of 39 of the 46
  normal maps for bark in Oblivion with Shivering Isles, and of 4 of the 8 in
  Fallout 3. [game]
- In Oblivion the specular fade falls from 1 to 0 as the camera's distance to
  the object, less its radius, goes from `fSpecularLOD1:Display` (500) to
  `fSpecularLOD2:Display` (800). It multiplies the light colour of the separate
  specular passes. [decompiled] [game]
- The sun's shadow on a tree is a repeating picture of leaf shade, shown only in
  patches around trees. [tree-shadows.md](tree-shadows.md) and
  [fo3-tree-shadows.md](fo3-tree-shadows.md) say where the patches are and how both are
  read. Shaders with
  shadow run only when there is one and the package isn't 1. [decompiled]
- Branches are neither blended nor alpha-tested, in either game. The LOD's
  alpha-test value (spt-in-play.md, *LOD in play*) only hides a branch part when it
  is 255; any other value changes nothing. [oracle: spt-part-alpha-test]
  [oracle: spt-fo3-part-alpha-test] What Fallout 3's shaders drop of a fading branch
  is separate (*Fading branches in Fallout 3*).

## Leaves

A leaf is drawn in one pass, lit per vertex. The normal, the wind and the
corner of the card are in spt-in-play.md, *Drawing leaves*. The *leaf lighting
adjustment* is its step 5: it pulls the leaf's normal toward the card corner by
the record's first value, so that a card is lit as if it were curved.

With *n* that normal, *h* the leaf's shade (the fraction in the third vertex
number) and the first point light if there is one: \[oracle:
spt-leaf-pixels\] [oracle: spt-fo3-leaf-pixels]

1. light = (clamp(*n* · sun direction) · sun · dimmer + ambient) · *h*. The
   dimmer isn't there in packages 2 to 9.
2. If the tree has a point light at *Q*, add clamp(*n* · unit(*Q* − *P*)) ·
   colour · (1 − clamp(|*Q* − *P*| / radius)²). **This part isn't multiplied
   by *h***, so a lamp lights the dark inside of a crown as brightly as the
   outside. *P* is the card's corner, not the leaf's centre, and *Q* is in the
   tree's space. Lamps 280 to 950 units from the tree's foot, also with the tree turned or
   leaning, agree in both games. [observed]
3. The pixel is texture.rgb · light, then blended toward the fog colour as for
   branches; alpha = the texture's alpha.

There is no normal map, no specular and no shadow on leaves. [game] The dimmer
is the tree dimmer of *The sun's dimmers*.

Only the first point light counts, however many reach the tree (*Which lamps light a tree*). Fog is
computed only if the tree's bounding sphere reaches past the fog's start.
[decompiled]

Alpha test: greater than the LOD's value (spt-in-play.md, *LOD in play*). With
`bTransparencyMultisampling` (`[Display]`) and multisampling on, Fallout 3 uses
leaf shaders that return twice the texture's alpha and the same colour.
[decompiled] [oracle: spt-fo3-leaf-pixels]

## Fronds

**Neither game can draw a frond.** Both make the frond shader at start-up, but
Oblivion never makes geometry for it and never asks for that shader again, and
in Fallout 3 nothing creates the property that would select it. [decompiled]
No setting changes that. [decompiled]

The shaders ship all the same. The vertex shader's light, with the vertex colour *c*
and no point light: [oracle: spt-frond-pixels] \[oracle:
spt-fo3-frond-pixels\]

- light = (clamp(*n* · sun direction) · sun · dimmer + ambient) · *c*. Again
  the dimmer is only in packages 10 to 19.

With a point light, *k* = clamp(*n* · unit(*Q* − *P*)) and:

- light = (*k* · sun · dimmer + ambient) · *c* + *k* · point colour · (1 −
  clamp(|*Q* − *P*| / radius)²).

So the sun then shines from the point light's direction, which looks like a
mistake nobody saw, as nothing uses it. A viewer should use the
sun's own direction there.

The pixel shaders of packages 2 and up don't fit these vertex shaders. The
vertex shaders write the light to the second texture coordinate and the fog to
the third; the pixel shaders read the light from the vertex colours, which
nothing writes, and the fog from the second coordinate. [game] In packages 2 to
9 they compute texture · colour 1, in 10 to 19 texture · (colour 1 + colour 2 ·
dimmer), then the fog blend; alpha is the texture's. \[oracle:
spt-frond-pixels\] [oracle: spt-fo3-frond-pixels]

To draw fronds, for a mod or a viewer, use texture.rgb · light with the light
of the first formula, plus the point light as on leaves, then the fog. No game
shows what it should look like, so this is a choice, not a fact.

## Test cases

| Case | Expected | Source |
| -- | -- | -- |
| Every branch pass on 14 inputs each, both package groups | rgba within 2e-6 | [oracle: spt-branch-pixels] [oracle: spt-fo3-branch-pixels] |
| Bright sun (over 1) on a branch | above 1 in packages 10 to 19, limited in 2 to 9 | [oracle: spt-branch-pixels] |
| Faded branch in Fallout 3, texture alpha below the reference (the oracle's references are made up, to test the comparison) | dropped | [oracle: spt-fo3-branch-pixels] |
| A branch part with alpha-test values 84 to 254, and 255 | drawn without an alpha test; hidden | [oracle: spt-part-alpha-test] [oracle: spt-fo3-part-alpha-test] |
| A normal map in DXT1, and in DXT5 | no highlights; highlights | [oracle: spt-highlight-formats] [oracle: spt-fo3-highlight-formats] |
| A branch normal with one NaN, and a tangent with one | (0, 0, 1); unchanged | [oracle: spt-spoilt-branch-vertices] [oracle: spt-fo3-spoilt-branch-vertices] |
| Fade 1, 0.999, 0.5, 0.004 and 0 with texture alpha 0 to 255 in Fallout 3 | with fade 1 all kept; below 1 only 255 kept, also at fade 0 | [oracle: spt-fo3-fading-branches] |
| Highlight fade in Fallout 3 for 8 pairs of settings, 70 places each | exact, with each step rounded to single precision (the square root taken in double) | [oracle: spt-fo3-highlight-fade] |
| Start and range both 0 | fade 1 and highlights at every distance | [oracle: spt-fo3-highlight-fade] [oracle: spt-fo3-highlight-passes] |
| *d* one bit below end, at end and one bit above it, with 0 to 4 point lights | highlights below it only, in one pass and in passes of their own | [oracle: spt-fo3-highlight-passes] |
| Start −500, range 300 | fade 1; highlights only for *d* < −200 | [oracle: spt-fo3-highlight-fade] [oracle: spt-fo3-highlight-passes] |
| Range 0, start 500 | 1 below 500, 0 from 500 on | [oracle: spt-fo3-highlight-fade] |
| Camera inside the bounding sphere | negative distance, fade 1 | [oracle: spt-fo3-highlight-fade] |
| Point light's highlight between start and end | full in the one pass, faded in its own pass | [oracle: spt-fo3-highlight-fade] |
| Leaves with and without fog and a point light | light and pixel within 1e-4 | [oracle: spt-leaf-pixels] [oracle: spt-fo3-leaf-pixels] |
| Leaf with shade 0 next to a point light | lit by the point light alone | step 2 of *Leaves* |
| Fronds with and without fog and a point light | within 2e-6 | [oracle: spt-frond-pixels] [oracle: spt-fo3-frond-pixels] |
| Attenuation texture, 324 texels | exact | [oracle: spt-attenuation-map] [oracle: spt-fo3-attenuation-map] |
| 48 pairs of a room's fog distances, with zeros, negatives, a start past the end and ends around 163,840 | the rule of *In a room*, exactly | [oracle: spt-room-fog] [oracle: spt-fo3-room-fog] |
| 36 pairs of a room's angles from 0 to 300, and five more | within 1e-6, in both games | [oracle: spt-room-light] [oracle: spt-fo3-room-light] |
| A room's *u* of −40, −90 and −1 | the same height of the light | [oracle: spt-room-light] [oracle: spt-fo3-room-light] |
| 51 hours of the day with three climates and two sun paths | within 1e-3 of the vector in Oblivion, 1e-5 of the unit vector in Fallout 3 | [oracle: spt-sunlight] [oracle: spt-fo3-sunlight] |
| The same hours and climates: the sun on the sky, and each colour's share with *E* 0.5 and 1 | within 1e-3 units; within 1e-5 | [oracle: spt-sun-in-sky] [oracle: spt-fo3-sun-in-sky] [oracle: spt-sunlight-colour] [oracle: spt-fo3-sunlight-colour] |
| 73 lamps near and far, also with both distances 0 | the same lamps used; fade within 2e-6 | [oracle: spt-lamp-fade] [oracle: spt-fo3-lamp-fade] |
| A lamp's sphere that just touches the edge of the view from outside | skipped | [oracle: spt-lamp-view] [oracle: spt-fo3-lamp-view] |
| 40 objects with 2 to 6 lamps each, five with two equal ones | the same order and reach, in both games | [oracle: spt-lamp-order] [oracle: spt-fo3-lamp-order] |
| Shader package for 43 cards and four settings | the same number | [oracle: spt-shader-package] [oracle: spt-fo3-shader-package] |

## Open questions

- How often the games put a lamp that moves back in its place in the list; the order above is
  what a new list gets.
- Package 1, for shader model 1 cards.
- Which package New Vegas chooses. Its shaders are Fallout 3's, but its
  executable is encrypted and wasn't read.
