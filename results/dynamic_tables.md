# Task 1: static vs dynamic partitioning

3 trials per configuration, 4 workers, activity heuristic, on ghc33 (8 cores). Each column is the median trial by wall time.

## countbitsrotate016 (UNSAT)

Sequential baseline: 16.279 s (trial 2).

| Metric | Static | Dynamic (0s) | Dynamic (1s) |
|---|---:|---:|---:|
| Wall time (s) | 1.936 | 2.345 | 2.704 |
| Speedup vs sequential | 8.41x | 6.94x | 6.02x |
| Steals | 0 | 35 | 2 |
| Cubes generated | 4 | 39 | 6 |
| Mean interrupt latency (ms) | N/A | 0.101 | 0.112 |
| Max interrupt latency (ms) | N/A | 0.223 | 0.116 |
| Total worker idle time (s) | 0.209 | 0.007 | 1.683 |
| Total worker busy time (s) | 7.534 | 9.371 | 9.133 |
| Accounted (busy+idle) / (workers x wall) | 99.99% | 99.96% | 99.99% |

Wall time of every trial (s):

| Configuration | Trial 1 | Trial 2 | Trial 3 |
|---|---:|---:|---:|
| Sequential | 16.224 | 16.279 | 16.322 |
| Static | 1.936 | 1.957 | 1.933 |
| Dynamic (0s) | 2.461 | 2.329 | 2.345 |
| Dynamic (1s) | 2.653 | 2.717 | 2.704 |

## schup-l2s-abp4-1-k31 (UNSAT)

Sequential baseline: 13.429 s (trial 1).

| Metric | Static | Dynamic (0s) | Dynamic (1s) |
|---|---:|---:|---:|
| Wall time (s) | 13.673 | 13.675 | 9.040 |
| Speedup vs sequential | 0.98x | 0.98x | 1.49x |
| Steals | 0 | 8 | 2 |
| Cubes generated | 4 | 12 | 6 |
| Mean interrupt latency (ms) | N/A | 0.192 | 0.145 |
| Max interrupt latency (ms) | N/A | 0.474 | 0.192 |
| Total worker idle time (s) | 41.019 | 30.177 | 19.388 |
| Total worker busy time (s) | 13.674 | 24.520 | 16.770 |
| Accounted (busy+idle) / (workers x wall) | 100.00% | 99.99% | 100.00% |

Wall time of every trial (s):

| Configuration | Trial 1 | Trial 2 | Trial 3 |
|---|---:|---:|---:|
| Sequential | 13.429 | 13.428 | 13.480 |
| Static | 13.673 | 13.581 | 13.782 |
| Dynamic (0s) | 10.091 | 23.888 | 13.675 |
| Dynamic (1s) | 11.169 | 8.363 | 9.040 |

## q_query_3_L60_coli.sat (SAT)

Sequential baseline: 12.552 s (trial 2).

| Metric | Static | Dynamic (0s) | Dynamic (1s) |
|---|---:|---:|---:|
| Wall time (s) | 12.505 | 7.295 | 9.384 |
| Speedup vs sequential | 1.00x | 1.72x | 1.34x |
| Steals | 0 | 5 | 1 |
| Cubes generated | 4 | 9 | 5 |
| Mean interrupt latency (ms) | N/A | 0.397 | 0.104 |
| Max interrupt latency (ms) | N/A | 0.607 | 0.104 |
| Total worker idle time (s) | 37.491 | 14.578 | 19.743 |
| Total worker busy time (s) | 12.530 | 14.598 | 17.791 |
| Accounted (busy+idle) / (workers x wall) | 100.00% | 99.98% | 99.99% |

Wall time of every trial (s):

| Configuration | Trial 1 | Trial 2 | Trial 3 |
|---|---:|---:|---:|
| Sequential | 12.298 | 12.552 | 12.559 |
| Static | 12.505 | 12.513 | 12.273 |
| Dynamic (0s) | 11.154 | 3.425 | 7.295 |
| Dynamic (1s) | 6.527 | 9.384 | 10.312 |

## UTI-15-5p1 (SAT)

Sequential baseline: 26.558 s (trial 3).

| Metric | Static | Dynamic (0s) | Dynamic (1s) |
|---|---:|---:|---:|
| Wall time (s) | 26.265 | 51.443 | 37.983 |
| Speedup vs sequential | 1.01x | 0.52x | 0.70x |
| Steals | 0 | 2 | 1 |
| Cubes generated | 4 | 6 | 5 |
| Mean interrupt latency (ms) | N/A | 0.061 | 0.379 |
| Max interrupt latency (ms) | N/A | 0.101 | 0.379 |
| Total worker idle time (s) | 78.678 | 102.807 | 76.847 |
| Total worker busy time (s) | 26.381 | 102.958 | 75.079 |
| Accounted (busy+idle) / (workers x wall) | 100.00% | 100.00% | 100.00% |

Wall time of every trial (s):

| Configuration | Trial 1 | Trial 2 | Trial 3 |
|---|---:|---:|---:|
| Sequential | 26.239 | 26.788 | 26.558 |
| Static | 26.260 | 26.265 | 26.517 |
| Dynamic (0s) | 51.208 | 51.761 | 51.443 |
| Dynamic (1s) | 198.732 | 36.014 | 37.983 |

