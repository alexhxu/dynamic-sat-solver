#include <utility>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

#include "Master.h"
#include "Metrics.h"
#include "SchedulerConfig.h"
#include "Worker.h"

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    std::cout << (ok ? "PASS " : "FAIL ") << what << "\n";
    if (!ok) ++failures;
}

Minisat::lbool solve(Mode mode, int workers, const std::string& cnf, Metrics* metrics = nullptr,
                     DivisionHeuristic heuristic = DivisionHeuristic::Activity,
                     double min_runtime = 0.0) {
    SchedulerConfig config;
    config.mode = mode;
    config.workers = workers;
    config.heuristic = heuristic;
    config.min_runtime_sec = min_runtime;
    Metrics local;
    Metrics& out = metrics == nullptr ? local : *metrics;
    return Master(config).solve(cnf, out);
}

// Every pigeonhole clause is extended with variable 1, so assuming it is
// satisfiable and assuming its negation leaves pigeonhole.
std::string writeSatWithHardBranch(int pigeons) {
    const int holes = pigeons - 1;
    auto php_var = [holes](int p, int h) { return 1 + p * holes + h + 1; };
    const int clauses = pigeons + holes * pigeons * (pigeons - 1) / 2;
    const std::string path = "test_dynamic_sat_php.cnf";
    std::ofstream out(path);
    out << "p cnf " << 1 + pigeons * holes << " " << clauses << "\n";
    for (int p = 0; p < pigeons; ++p) {
        out << "1 ";
        for (int h = 0; h < holes; ++h) out << php_var(p, h) << " ";
        out << "0\n";
    }
    for (int h = 0; h < holes; ++h) {
        for (int p = 0; p < pigeons; ++p) {
            for (int q = p + 1; q < pigeons; ++q) {
                out << "1 " << -php_var(p, h) << " " << -php_var(q, h) << " 0\n";
            }
        }
    }
    return path;
}

// One side of variable 1 is a unit contradiction. The other side is pigeonhole,
// so the idle worker has something long enough to steal.
std::string writeStealInstance(int pigeons) {
    const int holes = pigeons - 1;
    auto php_var = [holes](int p, int h) { return 1 + p * holes + h + 1; };
    const int php_clauses = pigeons + holes * pigeons * (pigeons - 1) / 2;
    const std::string path = "test_dynamic_steal.cnf";
    std::ofstream out(path);
    out << "p cnf " << 1 + pigeons * holes << " " << 1 + php_clauses << "\n";
    out << "-1 0\n";
    for (int p = 0; p < pigeons; ++p) {
        for (int h = 0; h < holes; ++h) out << php_var(p, h) << " ";
        out << "0\n";
    }
    for (int h = 0; h < holes; ++h) {
        for (int p = 0; p < pigeons; ++p) {
            for (int q = p + 1; q < pigeons; ++q) {
                out << -php_var(p, h) << " " << -php_var(q, h) << " 0\n";
            }
        }
    }
    return path;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: test_dynamic <smoke-sat.cnf> <smoke-unsat.cnf>\n";
        return EXIT_FAILURE;
    }
    const std::string sat_cnf = argv[1];
    const std::string unsat_cnf = argv[2];

    for (const auto& item : {std::make_pair("smoke-sat", sat_cnf), std::make_pair("smoke-unsat", unsat_cnf)}) {
        const Minisat::lbool sequential = solve(Mode::Sequential, 1, item.second);
        for (int workers : {1, 2, 4}) {
            for (DivisionHeuristic heuristic : {DivisionHeuristic::Activity, DivisionHeuristic::FlipCount}) {
                Metrics metrics;
                const Minisat::lbool parallel =
                    solve(Mode::Dynamic, workers, item.second, &metrics, heuristic);
                const char* name = heuristic == DivisionHeuristic::Activity ? "activity" : "flip";
                check(parallel == sequential,
                      std::string(item.first) + " dynamic/" + name + "/" + std::to_string(workers) +
                          " matches sequential");
                check(metrics.cubes_generated >= workers,
                      std::string(item.first) + " dynamic/" + name + "/" + std::to_string(workers) +
                          " generates at least one cube per worker");
            }
        }
    }

    {
        const std::string cnf = writeSatWithHardBranch(10);
        Metrics metrics;
        const Minisat::lbool result =
            solve(Mode::Dynamic, 2, cnf, &metrics, DivisionHeuristic::Activity);
        check(result == Minisat::l_True, "dynamic SAT cancels the hard branch");
        check(metrics.wall_seconds < 2.0,
              "dynamic cancellation returns before the hard branch finishes (wall " +
                  std::to_string(metrics.wall_seconds) + " s)");
        std::remove(cnf.c_str());
    }

    {
        const std::string cnf = writeStealInstance(8);
        bool stole = false;
        bool unsat = false;
        bool idle = false;
        int steals = 0;
        for (int attempt = 0; attempt < 8 && !stole; ++attempt) {
            Metrics metrics;
            const Minisat::lbool result =
                solve(Mode::Dynamic, 2, cnf, &metrics, DivisionHeuristic::Activity);
            unsat = result == Minisat::l_False;
            idle = metrics.idle_seconds > 0.0;
            steals = metrics.steals;
            stole = metrics.steals >= 1;
        }
        check(unsat, "stolen pigeonhole branch is still unsatisfiable");
        check(stole, "idle worker steals the long branch (steals " + std::to_string(steals) + ")");
        check(idle, "idle time is recorded");
        std::remove(cnf.c_str());
    }

    {
        // Interrupt a search that is still running, then ask for the flip-count
        // variable. A finished proof can leave every variable assigned at
        // decision level 0, and those are not candidates.
        const std::string cnf = writeStealInstance(10);
        Worker worker(0);
        worker.load(cnf);
        Minisat::lbool result = Minisat::l_True;
        std::thread solver([&] { result = worker.solve(Cube{}); });
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        worker.requestInterrupt();
        solver.join();
        check(result == Minisat::l_Undef, "flip-count sample was interrupted");
        const Minisat::Var chosen = worker.pickDivisionVar(DivisionHeuristic::FlipCount);
        uint64_t best = 0;
        uint64_t any = 0;
        for (Minisat::Var v = 0; v < worker.solver().nVars(); ++v) {
            const uint64_t flips = worker.solver().flipsOf(v);
            if (flips > any) any = flips;
            if (worker.solver().value(v) != Minisat::l_Undef) continue;
            if (flips > best) best = flips;
        }
        check(any > 0, "search recorded at least one polarity change");
        check(chosen != Minisat::var_Undef, "flip-count picks a free variable");
        check(chosen != Minisat::var_Undef && worker.solver().flipsOf(chosen) == best,
              "flip-count picks a free variable with the most polarity changes");
        std::remove(cnf.c_str());
    }

    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
