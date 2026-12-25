# How libspt is written: the clean room

libspt's code must be independently created: written by someone who never saw
the original code. The project is split in two, and every change belongs to
exactly one side.

|  | Research (the dirty side) | Implementation (the clean side) |
| -- | -- | -- |
| Reads | the game's executable (Ghidra, Unicorn), `.spt` files, the SpeedTree 4 editor and public documentation, `re/`, `docs/spec/`, `tests/oracles/`, and the questions in `docs/library/research-todo.md` | `docs/spec/`, `tests/oracles/`, `include/`, `src/`, `examples/`, `tests/`, `docs/library/`, and `.spt` files and the game's data, not its executable |
| Writes | `re/`, `docs/spec/`, `tests/oracles/` | `include/`, `src/`, `examples/` (programs built on the library), `tests/` (not `tests/oracles/`), `docs/library/` (the library's documentation) |
| Never | writes library code | reads `re/`, the executable, decompiled output, a research session's log or memory |

`docs/spec/` and `tests/oracles/` are the only things that cross from research
to implementation.

Questions go the other way, through `docs/library/research-todo.md`.
Implementation sessions write it; research sessions read it and never change
it. An answer is always a change to the specification or an oracle, so it gets
the same review as everything else that crosses.

## Sessions

An AI agent works in a session, and a session has exactly one role, decided
before it starts and never changed. One session researches and writes the
specification. A later, separate session implements from it.

- **Research session.** Started in the main checkout, with the role told up
  front ("You are a libspt research session"). It follows
  `.claude/skills/research/SKILL.md`. Its output is a specification change and,
  if it ran the original functions, oracle files.
- **Spec review.** A person reads every specification change before it merges.
  They check that it states facts and behaviour (numbers, orders, formulas,
  formats) and no expression of the original: no decompiled or pseudo code,
  none of the original's names for its functions or variables, no structure
  that follows the original function by function. Addresses stay in `re/notes/`.
- **Implementation session.** Started in a clean worktree that has no `re/`
  (`tools/clean_worktree.sh`), with the role told up front ("You are a libspt
  implementation session"). It follows `.claude/skills/implement/SKILL.md`. It
  works from the merged specification only. If the specification is unclear or
  wrong, it stops and writes the question in `docs/library/research-todo.md`:
  the answer comes back as a specification change from a research session,
  never as a hint in the implementation session.
- **Best: different people.** The strongest clean room has different people on
  each side. When one person runs both, they steer the implementation session
  only through the specification, and the pull request says that one person
  ran both sides.

An agent's memory belongs to the directory it runs in. The clean worktree is a
different directory, so a research session's memory never reaches an
implementation session. Don't copy memory across.

## Records

Each session is listed in `provenance/sessions.tsv`. A row records:

- the date;
- the role;
- the agent and its model;
- the person who ran it;
- the SHA-256 of the session's exported log;
- the commits it produced.

`tools/record_session.py` adds the row.

- **Research logs** contain decompiled output, so they are never published.
  The person who ran the session keeps them, and the hash in the table shows
  later that a log wasn't changed.
- **Implementation logs** contain nothing from the original. They may be
  attached to the pull request.
- **Commits** carry a `Role:` trailer: `research`, `implementation` or
  `maintenance` (the framework itself: build, CI, these documents).
  `tools/role_guard.py` checks in CI that a commit touches only its side's
  paths.

## Executables

- **Identify the build.** Research names the executable it studied by SHA-256
  (`re/notes/targets.md`). Oracle files carry that hash too.
- **Never touch copy protection.** The tools map the executable's sections
  into the emulator and call single functions. They never run its entry
  point, its loader or a DRM wrapper, and they never write a changed
  executable.
- **Never decrypt.** An executable whose code is encrypted is not studied at
  all: reading it would mean removing the protection. The Steam builds of
  Fallout: New Vegas and Skyrim are like that. Use a build without copy
  protection, or another game with the same runtime.
- **The Steam build of Oblivion** carries a SteamStub wrapper around its
  entry point; its code sections are not encrypted. The Steam build of
  Fallout 3 has no copy protection at all. Prefer builds without copy
  protection, such as GOG's, when you have them.
- **Text only.** Nothing binary enters the repository: no game files, no
  executables, no extracted data, no images of it. Oracles are text; a
  large result is kept as digests, counts and bounds. A pre-commit hook,
  run in CI, rejects binary files and any file over 512 KB.

## Facts and sources

Every fact in the specification carries a source tag: [file], [editor],
[docs], [observed], [oracle] or [decompiled] (`docs/spec/README.md`). A
[decompiled] fact is confirmed against an oracle before an implementation
session relies on it. Where public documentation or the editor answers a
question, research uses that and does not decompile.

## A/B checks

Oracles check single functions. A/B checks compare whole trees: the same files
and seeds, grown and drawn by libspt and by a reference, compared as geometry
and screenshots. They are useful where no oracle covers something yet. The
references are:

- the original game, run under Wine;
- OpenMW's SpeedTree support (its `speedtree-geometry` branch);
- [ByroRedux](https://github.com/matiaszanolli/ByroRedux).

Each grows trees with its own code. They are references to compare against,
never sources to read: an implementation session doesn't open their code or
run them. A difference goes to research as a question in
`docs/library/research-todo.md`, and the fix reaches the library through the
specification. Screenshots and dumps of game data stay local, like the game's
files.
