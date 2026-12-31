# Performance

libspt must not get slower. A bug fix or a new feature keeps the speed and heap use as they are,
or improves them.

## The rule

1. **A pull request that changes `include/` or `src/` runs the comparison** and puts its table in
   the description. It compares with trunk, on one computer:

   ```sh
   uv run examples/benchmark/compare.py
   ```

2. **It fails when anything got worse.** Then make the change cheaper. When that can't be done, say in
   the pull request what got worse, by how much and what it is for, and let the reviewer decide.

3. **When the numbers change, log them:** commit the change, run the comparison with `--log`, and commit the
   new lines of [performance.tsv](performance.tsv) after it.

CI does its part with `HeapUse.NeverGrows`: it grows the made-up tree and fails when the library allocates more often
or more bytes than before. The limits are in `examples/benchmark/tests/test_heapuse.cpp`. Lower them when
the library gets better. CI doesn't judge time, which changes too much on shared computers.

## The comparison

`compare.py [BASE] [HEAD]` builds both commits in release mode with the same benchmark, and runs them
in turns. Without `HEAD` it takes the files as they are now, and without `BASE` it takes `origin/trunk`.

It uses the made-up tree of the tests. With the games' files, extracted to folders, it says more:

```sh
uv run examples/benchmark/compare.py --oblivion extracted/oblivion/trees --fallout3 extracted/fallout3/trees
```

| Measure | Worse from | Note |
| -- | -- | -- |
| `nanoseconds` | 5% more | the best of all runs |
| `instructions` | 1% more | the processor's own count, which hardly changes between runs, so it shows small losses. Only on Linux, with `kernel.perf_event_paranoid` at 2 or lower |
| `allocations`, `allocated-bytes` | any more | always the same for the same code |

| Step | What it does |
| -- | -- |
| `read` | `readTree` |
| `grow` | `growTree`, after the games' setup |
| `grow-slowest-tree` | the same, only for the tree that takes longest |
| `leaf-meshes` | `makeLeafMesh` for every leaf LOD |
| `choose-lods-1000x` | `getLodLevel` and `chooseLods`, from 1000 distances for each tree |
| `trunk-capsule-1000x` | `makeTrunkCapsule` at 1000 scales for each tree |
| `wind-10000-frames` | `advanceWind` and its four matrices, for both games |

All steps run on one thread, and each number is for all trees together.

## The log

[performance.tsv](performance.tsv) has a line for each step of each logged commit. **Compare times only between lines with the same
processor, compiler and trees.** `trees` is how many of the games' files were used, or `made-up`, and `date` is
the day of the measurement. A build changes the numbers too, so compare two commits with `compare.py`
and not with the log. The log is to see where the speed went over a longer time.

Growing all 149 shipped trees:

| Commit | What changed | Time | Instructions | Allocated |
| -- | -- | -- | -- | -- |
| `71115155b6d3` | before the faster growth | 379 ms | 3.62 billion | 292.6 MB |
| `12f6e4e7d8cf` | leaves only look for room near them, and seeds are reused (#90) | 246 ms | 2.66 billion | 294.1 MB |
