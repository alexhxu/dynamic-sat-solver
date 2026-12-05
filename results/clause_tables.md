# Task 2: learned-clause sharing

3 trials per configuration, dynamic mode, 4 workers, activity heuristic, min runtime 1 s, on ghc33 (8 cores). Worker count, heuristic and minimum runtime are identical in both columns, so the only difference is the sharing. Each column is the median trial by wall time. Only learnt clauses of at most 8 literals are shared; workers import at a cube handoff, at decision level 0.

## countbitsrotate016 (UNSAT)

Sequential baseline: 16.052 s, 177806 conflicts (trial 1).

| Metric | Sharing OFF | Sharing ON |
|---|---:|---:|
| Wall time (s) | 2.614 | 1.868 |
| Total conflicts | 101480 | 83067 |
| Speedup vs sequential | 6.14x | 8.59x |
| Wall time vs OFF | — | -28.5% |
| Conflicts vs OFF | — | -18.1% |
| Clauses shared (<= 8 literals) | 0 | 14040 |
| Clauses dropped (too long) | 0 | 69027 |
| Clauses imported | 0 | 39223 |
| Steals | 2 | 3 |
| Cubes generated | 6 | 7 |
| Mean interrupt latency (ms) | 0.154 | 0.052 |
| Max interrupt latency (ms) | 0.159 | 0.076 |
| Total worker idle time (s) | 1.580 | 0.093 |
| Total worker busy time (s) | 8.873 | 7.379 |

Wall time of every trial (s):

| Configuration | Trial 1 | Trial 2 | Trial 3 |
|---|---:|---:|---:|
| Sequential | 16.052 | 16.103 | 16.045 |
| Sharing OFF | 2.614 | 2.659 | 2.598 |
| Sharing ON | 1.849 | 1.883 | 1.868 |

Every trial that finished agreed on UNSAT.

## schup-l2s-abp4-1-k31 (UNSAT)

Sequential baseline: 13.225 s, 123246 conflicts (trial 1).

| Metric | Sharing OFF | Sharing ON |
|---|---:|---:|
| Wall time (s) | 12.286 | 10.224 |
| Total conflicts | 234686 | 154687 |
| Speedup vs sequential | 1.08x | 1.29x |
| Wall time vs OFF | — | -16.8% |
| Conflicts vs OFF | — | -34.1% |
| Clauses shared (<= 8 literals) | 0 | 10476 |
| Clauses dropped (too long) | 0 | 144211 |
| Clauses imported | 0 | 10409 |
| Steals | 10 | 7 |
| Cubes generated | 14 | 11 |
| Mean interrupt latency (ms) | 0.158 | 0.192 |
| Max interrupt latency (ms) | 0.341 | 0.441 |
| Total worker idle time (s) | 29.977 | 26.546 |
| Total worker busy time (s) | 19.162 | 14.346 |

Wall time of every trial (s):

| Configuration | Trial 1 | Trial 2 | Trial 3 |
|---|---:|---:|---:|
| Sequential | 13.225 | 13.319 | 13.187 |
| Sharing OFF | 13.984 | 9.963 | 12.286 |
| Sharing ON | 9.646 | 10.224 | 14.168 |

Every trial that finished agreed on UNSAT.

## q_query_3_L60_coli.sat (SAT)

Sequential baseline: 12.061 s, 150316 conflicts (trial 1).

| Metric | Sharing OFF | Sharing ON |
|---|---:|---:|
| Wall time (s) | 10.162 | 7.252 |
| Total conflicts | 214188 | 158447 |
| Speedup vs sequential | 1.19x | 1.66x |
| Wall time vs OFF | — | -28.6% |
| Conflicts vs OFF | — | -26.0% |
| Clauses shared (<= 8 literals) | 0 | 31672 |
| Clauses dropped (too long) | 0 | 126775 |
| Clauses imported | 0 | 39884 |
| Steals | 1 | 5 |
| Cubes generated | 5 | 9 |
| Mean interrupt latency (ms) | 0.196 | 0.170 |
| Max interrupt latency (ms) | 0.196 | 0.449 |
| Total worker idle time (s) | 21.301 | 16.764 |
| Total worker busy time (s) | 19.345 | 12.241 |

Wall time of every trial (s):

| Configuration | Trial 1 | Trial 2 | Trial 3 |
|---|---:|---:|---:|
| Sequential | 12.061 | 12.084 | 12.033 |
| Sharing OFF | 16.312 | 8.198 | 10.162 |
| Sharing ON | 8.677 | 7.252 | 4.425 |

Every trial that finished agreed on SAT.

## UTI-15-5p1 (SAT)

Sequential baseline: 26.070 s, 113248 conflicts (trial 3).

| Metric | Sharing OFF | Sharing ON |
|---|---:|---:|
| Wall time (s) | 92.360 | 73.421 |
| Total conflicts | 450776 | 383072 |
| Speedup vs sequential | 0.28x | 0.36x |
| Wall time vs OFF | — | -20.5% |
| Conflicts vs OFF | — | -15.0% |
| Clauses shared (<= 8 literals) | 0 | 31408 |
| Clauses dropped (too long) | 0 | 351664 |
| Clauses imported | 0 | 35300 |
| Steals | 4 | 3 |
| Cubes generated | 8 | 7 |
| Mean interrupt latency (ms) | 0.616 | 0.644 |
| Max interrupt latency (ms) | 1.225 | 0.942 |
| Total worker idle time (s) | 187.607 | 147.728 |
| Total worker busy time (s) | 181.826 | 145.950 |

Wall time of every trial (s):

| Configuration | Trial 1 | Trial 2 | Trial 3 |
|---|---:|---:|---:|
| Sequential | 26.000 | 26.345 | 26.070 |
| Sharing OFF | 141.605 | 72.292 | 92.360 |
| Sharing ON | 73.421 | 43.861 | 76.618 |

Every trial that finished agreed on SAT.

