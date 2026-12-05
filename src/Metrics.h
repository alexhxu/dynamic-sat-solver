#pragma once
#include <vector>

// Counters the evaluation harness will report. Fields stay zero until the
// scheduler that produces them is implemented.
struct Metrics {
    double wall_seconds = 0.0;
    std::vector<double> worker_seconds; // busy time
    std::vector<double> worker_idle_seconds; // idle time per worker
    double idle_seconds = 0.0;
    int cubes_generated = 0;
    int steals = 0;
    double interrupt_latency_seconds = 0.0;
    double max_interrupt_latency_seconds = 0.0;

    long long conflicts = 0;
    long long clauses_shared = 0;
    long long clauses_dropped = 0;
    long long clauses_imported = 0;

    void print() const;
};
