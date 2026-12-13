---
name: reverse-engineer
description: Research-session workflow for libspt. Find how the game's SpeedTree code does something (a file field, growth, geometry), run it in Unicorn, record oracle cases and write the spec. Use for any Ghidra, decompile, emulation, oracle or docs/spec work in this repository. Never in an implementation session.
---

# Reverse-engineering the game's SpeedTree code

Only for a research session (CLEANROOM.md). If this session has written or
will write anything in `include/`, `src/` or library tests, stop: it is an
implementation session and must not use this.

Read `re/notes/methods.md` first: it has the commands, the stand-ins the
emulator needs, and the pitfalls already hit. Then:

1. Find the code from a string: `uv run --project re spt-inspect strings '<regex>'`,
   then `spt-ghidra xrefs`, or `spt-inspect refs` where Ghidra finds nothing.
2. Decompile with `uv run --project re --group ghidra spt-ghidra decompile <address>`
   into `re/work/` (git-ignored; never commit it). Confirm arguments and
   constants with `spt-inspect disasm` and `spt-inspect value`.
3. Record each function you understand in `re/notes/` (address, our name,
   what it does, how we know).
4. Run the game's code on the game's files in `re/libspt_re/spt_oracles.py`
   and write `tests/oracles/` with `uv run --project re spt-oracles <dirs>`.
5. Write the behaviour into `docs/spec/`: no addresses, no code, every fact
   tagged [decompiled], [oracle: …], [file] or [hypothesis]. Add each edge
   case, error path and quirk you meet to the document's **Test cases** table
   as you go.
6. Commit with `Role: research` (tooling config changes separately as
   `Role: maintenance`); run `uvx pre-commit run --all-files` and
   `uv run tools/role_guard.py origin/trunk HEAD` first.
7. Add to `re/notes/methods.md` whatever you had to work out that the next
   session shouldn't have to.

Never decrypt protected code, never commit game files or decompiled output,
never post under the user's name without showing the draft first.
