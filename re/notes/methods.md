# How we do research here

Recipes that worked, so a research session doesn't rediscover them. Addresses
are in the Steam Oblivion.exe (`targets.md`); the same steps apply to
Fallout3.exe. Commands run from `re/`.

## Find the code for a feature

1. **Start from a string.** SpeedTree keeps its error texts and API names
   (`CSpeedTreeRT::Compute`, "malformed flare info", `__IdvSpt_02_`):
   `uv run spt-inspect strings '<regex>'`.
2. **Find who uses it.** `uv run --group ghidra spt-ghidra xrefs <address>`.
   If Ghidra lists nothing, its analysis never reached that code: use
   `uv run spt-inspect refs <address>`, which finds the 4-byte value in `.text`.
3. **Decompile.** `spt-ghidra decompile <address>` takes any address inside the
   function. Where Ghidra has no function, or one at a wrong start, it defines
   one at the 16-byte boundary after the previous function's padding or `ret`,
   and saves that in the project. Output lands in `work/<entry>.c`.
4. **Walk down.** Read the callees one level at a time. Library code outside
   SpeedTree (`0x0040xxxx` allocator, `0x0098xxxx`–`0x0099xxxx` C runtime) is
   not worth decompiling: name it and move on.
5. **Check what the decompiler guessed.** For x87 code, argument order and
   `this`, read the disassembly (`spt-inspect disasm`): Ghidra often drops
   `ecx` or misplaces stack arguments. Constants: `spt-inspect value`.

Known library functions: `0x00401f00` allocate, `0x00401f20` free,
`0x009828c0` float to int (truncates), `0x00984d5e` out of range error,
`0x00414500` std::string assign.

## Run the game's code in Unicorn

`libspt_re.spt_oracles.GameReaders` sets up an emulator where the game's
SpeedTree code runs unchanged. What it needed, and why:

| Replaced | With | Why |
| -- | -- | -- |
| allocate, free | the emulator's heap, zeroed; free does nothing | the game's heap needs the whole engine |
| atexit `0x00981fb4` | nothing | the program never exits |
| C runtime thread data `0x0098c072` | one block, filled by the runtime's own `0x0098bfbe` | it lives in thread-local storage |
| C runtime locks `0x0098c9d3`, `0x0098c8fb` | nothing | one thread; the real ones call Windows |
| GetModuleHandleA, InterlockedIncrement, Enter/LeaveCriticalSection | trivial stand-ins |  |
| GetSystemTimeAsFileTime | a fixed time | the tree constructor seeds rand() from the clock |
| C runtime `_decode_pointer` `0x0098beeb` | returns its argument | nothing is encoded; the real one asks Windows |
| out-of-range check `0x00984d5e` | `emu.stop_at`: raises StoppedAtError | where the game would fail; record it as a result |

Also: run the static initializer of the curve cache (`0x00a10c00`) once.
`Emu.call` sets the x87 control word to Windows' `0x027f` (53-bit precision);
Unicorn's default of 64 bits would give different numbers.

When a run stops:

- "unstubbed import X": stub X in `GameReaders._stub_windows`, after reading
  why the code calls it.
- an unmapped read: usually a global that a static initializer fills. Find
  the initializer (cross-references to the global) and call it.
- a C runtime fatal error path (`GetModuleFileNameA`, `_lock`): something
  in the runtime wants Windows; replace the smallest function that leads there.

Calling conventions: SpeedTree methods are thiscall (`ecx` = object, arguments
on the stack, callee pops); use `emu.call(address, *args, ecx=object)`.
`emu.replace_function(address, handler)` takes a handler returning
`(eax, number of stack arguments to pop)`; `emu.stack_arg(i)` reads them.
Floats come back in `emu.st0()`.

The whole pipeline as the game runs it: constructor `0x0078d6a0` on 0xa0
bytes, load `0x0078df90(buffer, size)`, Compute `0x0078cca0(0, seed, 1)`,
GetGeometry `0x0078c6f0(out, parts, branch LOD, frond LOD, leaf LOD)`. It takes
0.3 to 2 seconds per tree.

## Find the same code in another game's build

Fallout 3's SpeedTree code is the same source built with SSE, so byte
patterns don't carry over. What worked:

- A string both builds use (an error text), then its reference: one function
  for sure.
- A game function that calls many SpeedTree functions in a fixed order (the
  tree setup): line the two call lists up, call for call.
- Normalised mnemonic sequences (`movss` as `fld` and so on) compared with
  `difflib` over a range of functions. Scores of 0.6 or more were right;
  below 0.55 check by hand.
- A characteristic instruction run (`divss`, `mulss`, `cvttss2si` for the
  child count) scanned for directly.
- For a game class: the constructor that stores the form type byte next to
  its vtable, then the vtable's slots.

Check a match by its arguments and the calls it makes before trusting it.
A build encrypted by its copy protection (New Vegas: one function prologue
in `.text`) is left alone.

## Match another build's arithmetic to the bit

What took Fallout 3 from "same counts" to bit-exact:

- Find the per-branch and per-section functions by counting call targets
  during one growth (hook every `call rel32` site in the tree code's range)
  and matching the counts to the known branch and section numbers; confirm
  with the `ret` size.
- Dump the game's own intermediate arrays (cross-sections, curve tables,
  readings, leaf arguments) and compare with the model in order; fix the
  first difference only, then compare again.
- Read the instructions, not the decompiler, for operand types and order:
  an x87 `fdiv` into a double between SSE code is easy to miss in C.
- Monkeypatch the model in a scratch script to try a rounding rule before
  changing the model; check the scratch script's own load order (a
  `__main__` block above later definitions ran the old code).
- Compare model and experiment helpers on random inputs to find which one
  the port got wrong.
- When one value is an ulp off and the code reads the same as the model,
  hook the instruction that combines the inputs and dump them: the fronds'
  profile angles were right, one profile height wasn't (its curve was parsed
  in double), and that height came from x87 code inside SSE code.
- SSE2 C library routines (MSVC's cos, sin) take and return xmm0; reading the
  stack at their entry gives garbage.
- When a sum of squares is off, try every order: Fallout 3 sums x², y², z²
  where Oblivion's code sums z², x², y².
- One emulator per file: the game's heap is the emulator's and is never
  freed; about 100 trees exhaust it.
- To find a global of the other build (lights, wind matrices, flags), find
  its function first: list the calls of a shared caller (Compute) in both
  builds and pair them by order, or switch the feature on with its global
  left null and see where the emulator crashes.
- Hook memory reads of the image's data sections during one call, and diff
  two runs that differ in one setting: what only one run reads is the
  setting's code path.

## Look into the running game

What a game really grew can be read from its memory, without a plugin and without
changing anything in it. Start the game from a script that first makes itself a child
subreaper (`prctl(36, 1)`): the game then stays its descendant and Linux lets it read
`/proc/<pid>/mem`.

- Grow the trees in the emulator first, with every seed and at 24 and 53 bits, and search the
  game's writable memory for the same 8 bytes of x and y. One hit says little, all points of
  a tree together say which tree, seed and precision it is. It takes two seconds for 520 MiB.
- Leave out vertices that no strip uses: the game doesn't keep them.
- Oblivion's tree objects start with `0x00a8c894` and have their seed at +0x48, so they can
  be listed too.
- `PTRACE_GETREGSET` gives a thread's x87 control word.
- The console command `player.placeatme <record>` grows any record's tree. The trees of the
  Shivering Isles need its archives in `SArchiveList`.
- A few idle threads of the graphics driver are at 24 bits as well, as the main thread
  started them. They aren't the game's.
- Everything read stays on the machine, like the game's files.

## Turn a finding into an oracle

- One function in `spt_oracles.py` per oracle, registered in `ORACLES`
  (per file) or `SINGLE_ORACLES` (once). `uv run spt-oracles <dirs>` rewrites
  all of `tests/oracles/`.
- Oracles are text (TSV) only: binary files are forbidden in the repository.
  Large outputs become digests, counts and bounds, never dumps.
- Keep files small enough for git: for big outputs (geometry) store counts,
  bounds and a SHA-256 of each array's exact bytes. An implementation that
  matches the digest is bit-exact; bounds tell it how far off it is when not.
- Run it on every shipped file. If the game's reader refuses a file or stops
  early, that's a finding too.
- Add synthetic inputs of our own (as `spt-curves` does): their text can go
  in the oracle, and they reach edge cases the shipped files never do. To
  force a rare state, write it into the game's globals (as `spt-random` does
  for the out-of-table draw).
- `LIBSPT_SPT_DIR=<folder with <game>/trees/*.spt> uv run pytest` also checks
  the models against every shipped file (skipped without it).
- `spt-oracles --only <name>` regenerates one oracle. Growth takes minutes:
  run several `--only` processes in parallel.

## Check the spec with a model

`libspt_re/spt_models.py` re-implements what the spec says in plain Python,
and `tests/test_models.py` checks it against the oracles. Write the model from
the spec text where you can: when it matches the oracle bit for bit, the spec
has said enough. Rounding is where models go wrong: read the x87 code
(`spt-inspect disasm`) for every `fstp dword` (a rounding to float) and
reproduce exactly those.

When the model can't do a part yet (leaf placement, which depends on
geometry), let the test replay that part's draws from the trace and check
everything around it: see `test_growth_order`. The generator stays in step,
so the rest is still checked bit for bit; say in the spec which part was
replayed.

Read model inputs from the file (`read_spt`), never retype them: a value
shown as 0.2 may be one ulp away from the float nearest 0.2.

## Checking a layout against the files

`spt-layout --shapes notes/spt-shapes.json <dirs>` reads all files under a
tag-to-shape table and says, per tag, whether the files force that shape.
They forced only 62 of 165: files confirm a layout, the game's reader
establishes it. Don't infer layout from files alone.

## Writing it down

- `re/notes/*.md`: addresses, function names (ours), how we know. Facts for
  the implementation go to `docs/spec/` without addresses or code, each tagged
  [decompiled], [oracle: …], [file] or [hypothesis] (`docs/spec/README.md`).
- Every spec document ends with **Test cases**: one row per behaviour worth a
  test (normal input, edges, error paths, quirks of the game), with the
  expected result and the oracle that settles it. Add rows as you find them,
  not at the end: the implementation's tests and coverage are planned from
  these tables. When a case has only [decompiled], consider an oracle row
  that forces it (as `spt-random` does for the out-of-table draw).
- Decompiled output stays in `work/` (git-ignored).

## Committing

- Every commit has a `Role:` trailer. A research session's commits are
  `Role: research`; a change to shared tooling config (`.mdformat.toml`,
  `REUSE.toml`) is `Role: maintenance` and must be its own commit, since a
  maintenance commit may not touch `docs/spec/` or `re/`. Run
  `uv run tools/role_guard.py origin/trunk HEAD` before pushing.
- Run `uvx pre-commit run --all-files` twice: the first run reformats.
- New files in `re/` that can't carry a header (JSON) get a `.license` sidecar;
  research commits don't edit `REUSE.toml`.

## Pitfalls we hit

- Don't name a scratch script `dis.py`, `inspect.py` or another stdlib module
  name: capstone imports `inspect`, which imports `dis`.
- Inside a PyGhidra `open_program`, a transaction is already open and the
  program is saved on close: don't start your own or call `save`.
- Steam builds of New Vegas and Skyrim have encrypted code: never decrypt;
  use Oblivion or Fallout 3 (CLEANROOM.md).
- A `qword` constant can hold a float value widened to double (0.85 as
  0.8500000238418579): use the value `spt-inspect value` prints as double,
  not the round number.
- When a model is 1 ulp off, check its inputs before the arithmetic; the
  emulator honours the x87 precision control (53 bits, `0x027F`).
- The games have two random sources in growth: the tree's generator and the
  C library's `rand` (flares). When values drift, hook `srand` and `rand`
  (search for their byte patterns) before suspecting the arithmetic.
- A hook at a function's end fires in completion order: with recursion, the
  first record is a leaf of the call tree, not the root.
- Write constants in the spec in decimal: the role guard reads 6 to 8 hex
  digits after `0x` as an address. Run `python3 tools/role_guard.py trunk`
  before every push, not after.
- A field the reader stores is not always what growth uses: the leaf maps'
  4006 slot is overwritten by 4005 · 2006 when growth starts. When a model
  matches the candidates but not what the game keeps, dump the game's object
  after growth and compare it with the file's values; a memory-write hook on
  the slot then finds the writer.
- A process-wide "seeded once" flag can make a fresh emulator differ from a
  running game: the first clock seeding happens in every oracle run, but only
  once in the game. Set the flag before growth so draws continue as they do
  for every tree after the first.
- Shipped files exercise few seeds. Growing every file with seeds no file
  uses (an ordinary one, one near 2^31 so children's seed + 3 wraps, and
  2^31 - 1) found the 32-bit seed arithmetic and Fallout 3's entry 128.
  `spt-seeds`, `spt-fo3-seeds`.
- A rare state needn't be forced or waited for: the generator's step has an
  inverse, so the seed that gives any state at any draw can be calculated.
  `spt-rare-draws` does it for every draw of a small tree.
- The emulator isn't a processor for numbers no one tests it with. With huge
  angles its remainder and its sine were both wrong, and the game's start-up
  flags for SSE2 were off. A comparison with the running game showed it.
- An emulator runs only the static initialisers you call. Data that sits
  next to the code's own (a table's entry one past the end) may belong to an
  object the game builds at start: find its writers with `spt-inspect refs`,
  then call the initialiser that constructs it (`INIT_AFTER_TABLE`).
- The oracle scripts write each table whole from the directories given: a
  run on one game's folder drops every other game's rows. Pass `--only` for
  the tables you mean to write, with every folder they cover.
- `pgrep -f` and `pkill -f` match their own shell's command line when the
  pattern appears in it: wait on a PID, not on a pattern.
- Never rewrite a spec range by slicing between two headings: sections added
  later between them vanish silently. Replace an exact paragraph, and diff
  the spec's lines against the previous commit before committing.
- A plain `uv sync` removes the `ghidra` group, so `spt-ghidra` fails with "No
  module named 'pyghidra'". After adding a script entry, sync with
  `uv sync --group ghidra`.
- To learn what a value from outside the file changes, write it into the
  tree object between load and growth and hook memory reads on its slot
  across every oracle path (`re/work/inner_reads.py`, `who_reads.py`). No
  reads anywhere is evidence the value does nothing; a read in one function
  is where to look. Then patch the value in the emulator and compare the
  arrays the game hands out (the record's dimming: `spt-record-dimming`).
- The library's surface that an engine uses: every `call` from outside the
  library's address range into it (`re/work/api_calls.txt`). Name them from
  the error strings inside them ("CSpeedTreeRT::…"). Parts and LODs the
  game asks for are in the pushes before each GetGeometry call.
- The games' shaders are D3D9 bytecode in `Data\Shaders\shaderpackage*.sdp`
  (u32 version, count, size; then per entry a 256-byte name, u32 size, the
  bytecode). vkd3d-shader disassembles them (`re/work/d3dasm.py` through
  ctypes, source type 3 → target 3; the CTAB comment gives constant names
  and registers). The engine's registrations of its constants (name,
  register, count, address) say which global feeds which register. Check a
  formula read from a shader by interpreting the instructions on random
  inputs (`re/work/vsinterp.py`, `leaf_vs_random.py`); in vs_1_1 a move into
  a0 floors, in vs_2_0 `mova` rounds.
- Setting objects: INI settings are 8 bytes (value, then a pointer to the
  name "name:Section"); Oblivion's game settings the same, built by static
  initialisers; Fallout 3's game settings are 12 bytes (vtable, value,
  name). `re/work/setting_refs.py` finds a setting's code references from
  its name.
- A setup the games make once at start (the number of wind matrices) is easy
  to miss in an emulator and can fault far away (a division by a zero
  count). Call the tree manager's start-up setters before growth.
