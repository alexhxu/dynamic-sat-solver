# dynamic-sat-solver

Shared-memory parallel SAT solver for 15-418. MiniSat is the sequential engine. The project is the scheduler: static guiding-path partitioning versus dynamic cube division, then flip-count splitting, learned-clause sharing, and a portfolio baseline.

## Layout

```
third_party/minisat/   MiniSat 2.2 (niklasso/minisat @ 37dc6c67)
src/Cube.*             guiding path (assumption literals)
src/Worker.*           one MiniSat instance, load CNF, solve under a cube
src/Master.*           sequential, static, dynamic, and portfolio scheduling
src/Metrics.*          wall time, idle time, cubes, steals
src/main.cpp           CLI
benches/               tiny SAT and UNSAT CNFs
tests/                 interrupt test
```

Changes to the vendored tree: `memUsedPeak` takes the `bool` argument the header declares and `mkLit` is an ordinary function instead of a friend with a default argument (both so AppleClang accepts it), and `asynch_interrupt` is atomic (see Interrupt).

## Build

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Interrupt

`Worker::requestInterrupt()` can be called from any thread. The running `Worker::solve()` returns `l_Undef` at MiniSat's next safe point, with the solver back at decision level 0, and `Worker::currentCube()` still holds the unfinished cube. `solve()` does not clear a pending interrupt: call `clearInterrupt()` before handing a worker new work. `tests/test_interrupt.cpp` checks this on a pigeonhole instance.

The vendored `Solver::asynch_interrupt` is a `std::atomic<bool>` so the cross-thread write is not a data race.

## Run

Exit codes follow the SAT competition convention: 10 satisfiable, 20 unsatisfiable.

```bash
./build/dssolver benches/smoke-sat.cnf
./build/dssolver benches/smoke-unsat.cnf
```

```
--workers N
--mode sequential|static|dynamic|portfolio
--min-runtime SEC
--heuristic activity|flip
--share-clauses
```

`sequential` with `--workers 1` solves the formula on one MiniSat instance. `static` splits the root cube on variables 0, 1, … until each worker has one subspace, solves those in parallel, cancels the rest when one cube is satisfiable, and returns unsatisfiable only after every cube is refuted. `dynamic` keeps those workers alive. An idle worker interrupts the one that has been running the longest, once that run is at least `--min-runtime` seconds, and the two split the victim's cube. `--heuristic activity` picks the highest-activity free variable. `--heuristic flip` picks the free variable whose assigned polarity has changed the most. `portfolio` gives every worker the full formula and a different `random_seed`, with random polarity on so the seed changes decisions. No cubes are cut. The first satisfiable worker cancels the rest. Unsatisfiable requires every worker to return unsatisfiable. `sequential` with `--workers` other than 1, and `--share-clauses`, parse and then fail with a clear error. A static or dynamic run with more workers than the formula has splits to give out fails the same way.

```bash
./build/dssolver --mode static --workers 4 benches/smoke-sat.cnf
./build/dssolver --mode dynamic --workers 4 --heuristic flip --min-runtime 1 benches/smoke-sat.cnf
./build/dssolver --mode portfolio --workers 4 benches/smoke-sat.cnf
```

## Next

1. Learned-clause sharing. The ghc33 sweep of the modes that already run is in `results/sweep.csv`, with medians in `results/sweep_median.csv`. Regenerate it with:

```bash
scripts/sweep.sh /tmp/sat-cnf results/sweep.csv
```

Sequential, static, dynamic activity, dynamic flip, and portfolio, at 1, 2, 4, and 8 workers, three trials. Dynamic modes use `--min-runtime` 0, 1, and 5. Sequential stays at one worker.
