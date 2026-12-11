# Oracle cases

What the original functions returned for inputs a research session chose
(CLEANROOM.md). Written by `re/libspt_re/oracle.py`, read by the tests. They
hold numbers only, so they may cross to the clean side.

## Format

UTF-8 text, one file per subject, `<name>.tsv`:

```
# libspt oracle cases
# generator: <the research script that wrote it>
# exe-sha256: <the executable it ran, re/notes/targets.md>
<column>	<column>	...
<value>	<value>	...
```

- Lines starting with `#` are header lines (`# key: value`).
- The first other line names the columns, tab-separated.
- Each following line is one case.
- Integers are decimal.
- Floats are decimal with up to nine significant digits, which round-trips a
  32-bit float exactly. Read them with `std::from_chars` into a `float`.
- Strings contain no tabs or newlines.

Never edit a file by hand, and never change one to make a test pass: if it's
wrong, a research session regenerates it.
