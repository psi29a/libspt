# Legal notes

libspt reads the tree data of Bethesda's games: SpeedTree 4 `.spt` files, from
which it grows the trees, and the files the games draw distant trees from. Free
engines such as OpenMW can then show the trees in games their players own,
such as *The Elder Scrolls IV: Oblivion*, *Fallout 3* and *Skyrim*. It is a non-profit project and
licensed under the GPL-3.0-or-later.

This page explains why the project is built the way it is, and which parts of
EU law it relies on. It is not legal advice.

## What the repository contains

- **Our own code only.** Every line of the library is written for this
  project, from our own specification (`docs/spec/`), by people and agents who
  have not seen the original code. See [CLEANROOM.md](CLEANROOM.md).
- **No game or SpeedTree files.** The repository holds no game data, no `.spt`
  files from any game, no executables or libraries, no SpeedTree SDK files, no
  decompiled code and no dumps of the original program's bytes.
- **Research tools and notes.** The tools in `re/` load *your own* copy of the
  game's executable from your disk to study it and to run its functions under
  Unicorn, an emulator, as an oracle. They don't ship it. The notes in `re/notes/` and the
  specification in `docs/spec/` describe behaviour, formats and numbers, never
  the original code.
- **Oracle results.** `tests/oracles/` holds the numbers the original
  functions returned for inputs we chose, so that the tests can check our code
  without the game.

## The EU Software Directive

Directive 2009/24/EC on the legal protection of computer programs:

1. **Article 1(2): ideas are not protected.** Copyright protects a program's
   expression (its code), not the ideas and principles behind it. In *SAS
   Institute v World Programming* (C-406/10, 2012) the Court of Justice
   confirmed that a program's functionality and the format of its data files
   are not protected expression. A file format such as `.spt`, and what a
   program does with it, may be reimplemented in new code.

1. **Article 5(3): observing, studying and testing.** A person with the right
   to use a program may observe, study and test it while running it, to find
   the ideas and principles behind it. Running the game, and running its
   functions under the emulator, is this.

1. **Article 6: decompilation for interoperability.** A lawful user may
   decompile a program when that is needed to get the information for an
   independently created program to interoperate, if:

   - the person has the right to use the program;
   - the information was not already readily available to them;
   - the work is limited to the parts needed for interoperability.

   The information may not be used for other goals, given to others except
   when needed for interoperability, or used for a program substantially
   similar in its expression.

1. **Article 8: a license can't take this away.** Contract terms that forbid
   what Articles 5(3) and 6 allow are void.

## How libspt stays inside those lines

- **Interoperability is the purpose.** libspt lets other programs read the
  `.spt` files a game ships and show the same trees. SpeedTree 4's file format
  and growth rules are not published, so the information is not available any
  other way. We look in public documentation and the SpeedTree 4 editor first,
  and decompile only what they leave open.
- **Limited to what is needed.** Research covers the code that reads `.spt`
  files and grows trees from them, and nothing else in the game.
- **Clean room.** One session researches and writes a specification. A
  different session, which never sees the original code, decompiled output or
  research notes, writes the library from that specification. Both are
  recorded ([CLEANROOM.md](CLEANROOM.md)). Our code is therefore independently
  created, and cannot be similar in expression to the original.
- **Lawful copies, untouched.** Everyone uses their own purchased copy of the
  game. The tools never remove, bypass or run copy protection: they don't
  execute the program's entry point or any DRM wrapper, and they never write
  a modified executable. When a copy-protected executable is all you have, use
  one without copy protection instead (CLEANROOM.md, "Executables").

## Honest limits

- **Scope is debated.** Article 6 was written mainly with program-to-program
  interfaces in mind. Whether reproducing a component's behaviour to use its
  data files falls entirely within it hasn't been settled by the Court of
  Justice. We rely on Articles 1(2), 5(3) and 6 together, and on never copying
  code.
- **Two rights holders.** SpeedTree is IDV's (now Unity's) software, licensed to
  the game's publisher. Our notes concern the SpeedTree runtime as it is built
  into the game.
- **Other countries differ.** In the United States, for example, 17 U.S.C.
  § 1201(f) and fair-use cases such as *Sega v. Accolade* (1992) cover similar
  ground, but license terms can carry more weight there.

## Age: what it changes and what it doesn't

Oblivion came out in March 2006, Fallout 3 in October 2008.

- **Patents: helps.** A patent lasts at most 20 years from filing. European
  patents need filing before the invention is made public, so any European
  patent on what Oblivion shipped had expired by March 2026. In the United
  States an inventor may file up to a year after making the invention public,
  and patent-term adjustments can add time, so a US patent covering Oblivion's
  trees could in theory run into 2027. Fallout 3's ran later still. We found
  no patent assigned to Interactive Data Visualization for SpeedTree in
  searches on 2026-12-11. That isn't a formal search.
- **Copyright: no change.** The code of the executable and of the SpeedTree
  runtime stays protected for 70 years: in the EU from the author's death,
  or from publication for works without a named author. That runs to around
  2076\. The clean room exists for copyright, so age doesn't let us relax it.
- **Ideas: never protected.** Copyright never covered the algorithm, the file
  format or the functionality (Art. 1(2), SAS Institute). With patents gone,
  nothing restricts reimplementing the behaviour; what remains is not copying
  the code's expression, which the clean room handles.
- **Trade secrets: weak.** Under Directive (EU) 2016/943, Art. 3(1)(b),
  studying a product lawfully acquired is a lawful way to learn a secret,
  unless a contract validly forbids it. Software Directive Art. 8 voids
  contract terms against Art. 5(3) and Art. 6. Twenty years of public
  release also weakens any claim to secrecy.
- **Copy protection and trademarks: no change.** Neither expires with age.

SpeedTree is a trademark of Unity Technologies (formerly Interactive Data
Visualization, Inc.). The Elder Scrolls, Oblivion, Skyrim and Fallout are
trademarks of ZeniMax Media. They are used only to say which files libspt reads. libspt is not
affiliated with or endorsed by either.

## Contact

If you are a rights holder and believe something in this repository crosses
these lines, please open an issue and we will look at it promptly.
