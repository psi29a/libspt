# Performance

libspt must not get slower. A bug fix or a new feature keeps the speed and heap use as they are,
or improves them.

## The rule

1. **Every pull request runs the comparison** with trunk, also one that shouldn't change anything, and puts
   its table in the description:

   ```sh
   uv run examples/benchmark/compare.py --log
   ```

2. **It fails when anything got worse.** Then make the change cheaper. When that can't be done, say in
   the pull request what got worse, by how much and what it is for, and let the reviewer decide.

3. **`--log` adds a file to `docs/library/performance/`.** Commit the change first, as the log names its commit, and the
   new file after it. Research and maintenance commits may not touch `docs/library/`, so those pull requests leave
   out `--log`. One that only records a session has nothing new to log.

4. **It also prints what looks odd** in the log. Look into a jump that the change doesn't explain, also when
   it is for the better: work may have gone missing.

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
| `grow-most-for-one-tree` | the most time, instructions and heap that `growTree` takes for a single tree. Each number can be from another tree |
| `grow-slowest-tree` | only in older logs: all costs of the tree that took longest. They jumped when another tree became the slowest |
| `leaf-meshes` | `makeLeafMesh` for every leaf LOD |
| `choose-lods-1000x` | `getLodLevel` and `chooseLods`, from 1000 distances for each tree |
| `trunk-capsule-1000x` | `makeTrunkCapsule` at 1000 scales for each tree |
| `wind-10000-frames` | `advanceWind` and its four matrices, for both games |

All steps run on one thread, and each number is for all trees together.

## The log

`docs/library/performance/` has a file for each measured commit, so that pull requests don't
get in each other's way. `trees` is how many of the games' files were used, or `made-up`, which is always there.

```sh
uv run examples/benchmark/trend.py                          # time
uv run examples/benchmark/trend.py --metric instructions
```

`trend.py` draws each step over time, and then lists:

- **jumps** from one logged commit to the next, up or down, past the limits above;
- **what the newest commit costs more than the best one so far.** This finds many small losses that each
  stay under the limit.

It only compares lines with the same processor, compiler and trees. Times are from different days, so what else the
computer did can show in them. When only the time jumps and not the instructions, measure both commits again
with `compare.py`.

The files up to `12f6e4e7d8cf` were measured in one go on 2027-01-01, with that day's benchmark. `trunk-capsule-1000x` starts with
the commit that added it.

### Jumps that are explained

| Commit | Jump | Why |
| -- | -- | -- |
| `21b4677e5ebc` | `choose-lods-1000x` costs 2% more | #58 corrected the games' LOD distances, so more of the 1000 distances are within a fade. `chooseLods` itself didn't change |
| `70657a3a4ff4` | `read` takes 11% more time, only at this commit | It repeats, but the instructions are the same and #68 doesn't touch reading. Most likely it's where the compiler put the code |
| `12f6e4e7d8cf` | `grow` takes 35% less time and 0.5% more heap | #90 keeps the leaves sorted, to look for room only near them |
| `30ba11d7e27e` | `leaf-meshes` of the made-up trees cost 1.1% more instructions | The library didn't change, and `compare.py` shows no difference with the commit before. The older files were measured with a slightly different build of the benchmark |
| `1c3a4bcd411a` | `choose-lods-1000x` takes 34% less time and no heap | `chooseLods` computes the fade once, and keeps the leaf LODs in the result itself |
| `b058a22bd9d1` | `grow` takes 15% less time and 8% less heap. For the made-up trees it is 82% less time | Most curves of a tree are equal and now share a table, and the tables are made faster. In small trees they were most of the work |
| `26e994ab01ef` | `grow` asks the heap 94% less often and for 55% fewer bytes | Cross-sections share a pool, vertices are made when their number is known, and branch strips are joined in place |
| `7cd2199010d7` | `grow` takes 25% less time. The heap use of `grow-slowest-tree` is 132% higher | Seeding steps eight at a time, and a grid finds colliding leaves. The pine that was the slowest tree takes 38% less time, so now that row is about an oak with more in it. The oak itself takes 1.7% more bytes |
| `058f29fc2c76` | `grow` takes 7% less time, and 0.02% more bytes | The sines and cosines of a branch's rings are computed once per level, and kept while the tree grows |
| `043cf82eda00` | `leaf-meshes` takes 41% less time, 91% fewer heap requests and 66% fewer bytes | The number of leaves gives the size of every array, so each gets its memory once |
| `cf60a252bde5` | `read` takes 28% less time, 71% fewer heap requests and 68% fewer bytes | The texts of curves are read where they are, instead of copied one character at a time |
