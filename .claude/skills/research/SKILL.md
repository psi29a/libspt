---
name: research
description: libspt research session (the dirty side of the clean room) - find out how the SpeedTree 4 runtime in a game's executable reads .spt files and grows trees, with Ghidra and Unicorn oracles, and write it up as a specification. Use only when the person said this session is a research session.
---

# Research session

You study the original and write down what it does. You never write library
code (`include/`, `src/`, `examples/`, `tests/` outside `tests/oracles/`).
Read [CLEANROOM.md](../../../CLEANROOM.md) first.

## Where the work comes from

Unless the person names a subject, look in two places and offer the person
what you found:

- the asks in pull requests with the label `ask: research`, open or merged
  ([CLEANROOM.md](../../../CLEANROOM.md), "Asks on pull requests", which also
  says what you may read there and where the answer goes);
- `docs/library/research-todo.md`: what the library needs and the
  specification doesn't say yet.

Read `research-todo.md`, but never write in it. The answer goes into
`docs/spec/` or `tests/oracles/`, and an implementation session removes the
question once the library uses the answer. Don't read the rest of
`docs/library/`.

## 1. Look where it's free first

Before decompiling anything, check whether the `.spt` files themselves, the
SpeedTree 4 editor or public documentation answer the question. Facts from
those get [file], [editor] or [docs], and need no decompiling.

## 2. Read the code (Ghidra, headless)

```sh
uv sync --project re --group ghidra                        # once; ask the person first
uv run --project re spt-exe                                # which executable, its hash
uv run --project re --group ghidra spt-ghidra import       # once per executable, a few minutes
uv run --project re --group ghidra spt-ghidra decompile 0x00a1b2c3   # writes re/work/<address>.c
uv run --project re --group ghidra spt-ghidra xrefs 0x00a1b2c3
```

- Ghidra 12 with `GHIDRA_INSTALL_DIR` set. The executable comes from
  `LIBSPT_GAME_EXE`, or the default Steam path for Oblivion.
- Start from `re/notes/openmw-hypotheses.md`: earlier findings whose
  research record was lost. Confirm each one before it goes into the
  specification.
- `re/work/` is git-ignored and stays on this machine. Never commit it, quote
  it in the specification or paste it anywhere.
- Notes with addresses go in `re/notes/<subject>.md`: which function does
  what, and how you know. Write prose, not code.

## 3. Prove it (Unicorn oracles)

Reading isn't proof. Run the original function on inputs you choose:

```python
from libspt_re.emu import Emu
from libspt_re.exe import GameExe

emu = Emu.from_exe(GameExe.locate())
seed = emu.call(0x00A1B2C3, 12345)  # cdecl; ecx= for thiscall
```

- `Emu` maps the executable's sections and calls one function. It never runs
  the entry point or the DRM wrapper. An import the function calls stops the
  run with its name. Stub it with `emu.hook_import(name, handler)` only if the
  result doesn't depend on it.
- Freeze what the oracle returned with `libspt_re.oracle.write_cases(...)`
  into `tests/oracles/<name>.tsv`. These are numbers, inputs and outputs, so
  they can cross to the clean side. Sweep many inputs: one match proves
  little.

## 4. Write the specification

- `docs/spec/<subject>.md`, following `docs/spec/README.md`: facts,
  formulas, orders and formats in prose, each with its source tag.
- No addresses, no original names, no pseudo code, no structure copied from a
  function. Describe *what* happens, so that someone could implement it
  without ever having seen the original.
- [decompiled] facts need an oracle before they merge, or the tag
  [hypothesis].

## 5. Finish

- Commit with `Role: research`. Touch only `re/`, `docs/spec/` and
  `tests/oracles/`.
- Compare the performance, without `--log`
  ([AGENTS.md](../../../AGENTS.md), "Performance").
- Export this session's log, then `uv run tools/record_session.py research <log> <commits>`. Keep the log private: it contains decompiled output.
- A person reviews the specification change (CLEANROOM.md, "Spec review").
