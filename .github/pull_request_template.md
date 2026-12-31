<!-- CLEANROOM.md: one role per pull request. Delete the sections that don't apply. -->

## Role

<!-- research, implementation or maintenance. Every commit carries the same `Role:` trailer. -->

## What changes

## Sources (research)

<!-- For each fact added to docs/spec/: its tag and how to re-check it. For an oracle: the exact
call in re/ and the inputs, so a reviewer can run it on their own copy. -->

## Spec it implements (implementation)

<!-- The docs/spec/ sections this code implements, and any [hypothesis] it relies on. -->

## Performance

<!-- Every pull request, whatever its role: the table from `uv run examples/benchmark/compare.py`.
If anything got worse: what, by how much and what for. Explain jumps, improvements too (AGENTS.md, "Performance"). -->

## Sessions

<!-- One row per agent session, as in provenance/sessions.tsv. Say if one person ran both sides. -->

| Role | Agent | Model | Log SHA-256 |
| -- | -- | -- | -- |
|  |  |  |  |

## Checklist

- [ ] `uv run tools/role_guard.py` passes
- [ ] `cmake --preset dev && cmake --build --preset dev && ctest --preset dev` passes (implementation, maintenance)
- [ ] The Performance section has the comparison's table, and anything that got worse is explained
- [ ] No game files, decompiled output or addresses outside `re/` (research)
- [ ] A person other than the research session reviewed the spec change for expression of the original (research)
