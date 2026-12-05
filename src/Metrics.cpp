#include "Metrics.h"

#include <cstddef>
#include <iostream>

void Metrics::print() const {
    std::cout << "c wall_seconds " << wall_seconds << "\n"
              << "c idle_seconds " << idle_seconds << "\n"
              << "c cubes_generated " << cubes_generated << "\n"
              << "c steals " << steals << "\n"
              << "c interrupt_latency_seconds " << interrupt_latency_seconds << "\n"
              << "c max_interrupt_latency_seconds " << max_interrupt_latency_seconds << "\n";
    for (std::size_t worker_id = 0; worker_id < worker_seconds.size(); ++worker_id) {
        std::cout << "c worker_seconds " << worker_id << ' '
        << worker_seconds[worker_id] << '\n';
    }

    for (std::size_t worker_id = 0; worker_id < worker_idle_seconds.size(); ++worker_id) {
        std::cout << "c worker_idle_seconds " << worker_id << ' '
                  << worker_idle_seconds[worker_id] << '\n';
    }


}
