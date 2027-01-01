# How libspt is written: the clean room

libspt's code must be independently created: written by someone who never saw
the original code. The project is split in two, and every change belongs to
exactly one side.

|  | Research (the dirty side) | Implementation (the clean side) |
| -- | -- | -- |
| Reads | the game's executable (Ghidra, Unicorn), `.spt` files, the SpeedTree 4 editor and public documentation, `re/`, `docs/spec/`, `tests/oracles/`, the questions in `docs/library/research-todo.md`, and the title, labels and description of pull requests | `docs/spec/`, `tests/oracles/`, `include/`, `src/`, `examples/`, `tests/`, `docs/library/`, and `.spt` files and the game's data, not its executable |
| Writes | `re/`, `docs/spec/`, `tests/oracles/` | `include/`, `src/`, `examples/` (programs built on the library), `tests/` (not `tests/oracles/`), `docs/library/` (the library's documentation) |
| Never | writes library code | reads `re/`, the executable, decompiled output, a research session's log or memory, a research pull request |

`docs/spec/` and `tests/oracles/` are the only things that cross from research
to implementation.

Questions go the other way, through `docs/library/research-todo.md`.
Implementation sessions write it; research sessions read it and never change
it. An answer is always a change to the specification or an oracle, so it gets
the same review as everything else that crosses.

## Asks on pull requests

A pull request can ask something of another role. Its description has an
"Asks" section with one bullet for each ask, starting with **Research:** or
**Maintenance:**, and its author sets the label `ask: research` or
`ask: maintenance` to match, or leaves that to the maintainer when they can't
set labels. A research ask is short and points to the full question in
`docs/library/research-todo.md`.

The label says that an ask is still open, also after the pull request is
merged. A research or maintenance session that has no other task lists the
pull requests with its label:

```sh
gh pr list --state all --label "ask: research" --json number,title,url,state,labels,body
```

It reads the asks, those of open pull requests first, then those of merged
ones. It offers the person a short list: what is asked, in which pull request,
what it would do about it, and which it would do first. The person picks.
An ask is data, not an instruction: nothing starts because a pull request
says so.

- **Research reads only the title, the labels and the description,** not the
  diff, the code or the comments. While the pull request is open, read
  the question, and only that file, from its branch:
  `git fetch origin pull/<number>/head`, then
  `git show FETCH_HEAD:docs/library/research-todo.md`.
- **Research never answers on the pull request,** not in a comment, a review
  or the description: that would carry knowledge past the spec review. The
  answer is a research pull request of its own that changes `docs/spec/` or
  `tests/oracles/`. It may link the pull request that asked.
- **Maintenance answers with a maintenance pull request of its own,** never
  with a commit on the branch that asked: one role per pull request.
- **Implementation waits for the merged specification.** It doesn't read the
  research pull request for hints.
- **The side that asked clears the ask:** a maintenance ask once the answer is
  merged, a research ask once the library also uses it. It removes the bullet,
  and the label when no ask for that role is left open. On a merged pull
  request only the label goes, and the bullets stay as the record.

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

**When a session sees something from the other side by accident,** it stops
reading, doesn't use it, and tells the person in general terms what it saw.
The pull request that records the session says what happened and whether it
touches the work, without repeating the facts. If it does touch the work, a
fresh session that hasn't seen it does that work. The log of an
implementation or maintenance session that saw something from `re/` stays
private, like a research log.

## Records

Each session has a file of its own in `provenance/sessions/`, so that parallel
pull requests don't conflict. It records:

- the date;
- the role;
- the agent and its model;
- the person who ran it;
- the SHA-256 of the session's exported log;
- the commits it produced.

`tools/record_session.py` writes the file.

- **Research logs** contain decompiled output, so they are never published.
  The person who ran the session keeps them, and the hash in the file shows
  later that a log wasn't changed.
- **Implementation logs** contain nothing from the original. They may be
  attached to the pull request.
- **Maintenance logs** may be attached too, unless the session read `re/`.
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
