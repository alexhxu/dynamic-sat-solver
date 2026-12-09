#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

#include "Master.h"
#include "Metrics.h"
#include "SchedulerConfig.h"

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    std::cout << (ok ? "PASS " : "FAIL ") << what << "\n";
    if (!ok) ++failures;
}

Minisat::lbool solve(Mode mode, int workers, const std::string& cnf, Metrics* metrics = nullptr) {
    SchedulerConfig config;
    config.mode = mode;
    config.workers = workers;
    Metrics local;
    Metrics& out = metrics == nullptr ? local : *metrics;
    return Master(config).solve(cnf, out);
}

// Pigeonhole with one extra positive literal in every clause. Deciding that
// literal true is immediate SAT. Deciding it false leaves an unsatisfiable
// pigeonhole problem.
std::string writeSatWithHardBranch(int pigeons) {
    const int holes = pigeons - 1;
    auto php_var = [holes](int p, int h) { return 1 + p * holes + h + 1; };
    const int php_vars = pigeons * holes;
    const int clauses = pigeons + holes * pigeons * (pigeons - 1) / 2;
    const std::string path = "test_portfolio_sat_php.cnf";
    std::ofstream out(path);
    out << "p cnf " << 1 + php_vars << " " << clauses << "\n";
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

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: test_portfolio <smoke-sat.cnf> <smoke-unsat.cnf>\n";
        return EXIT_FAILURE;
    }
    const std::string sat_cnf = argv[1];
    const std::string unsat_cnf = argv[2];

    for (const char* name : {"smoke-sat", "smoke-unsat"}) {
        const std::string& cnf = name[6] == 's' ? sat_cnf : unsat_cnf;
        const Minisat::lbool sequential = solve(Mode::Sequential, 1, cnf);
        check(sequential == Minisat::l_True || sequential == Minisat::l_False,
              std::string(name) + " sequential decides SAT or UNSAT");
        for (int workers : {1, 2, 4}) {
            Metrics metrics;
            const Minisat::lbool result = solve(Mode::Portfolio, workers, cnf, &metrics);
            check(result == sequential,
                  std::string(name) + " portfolio/" + std::to_string(workers) +
                      " matches sequential");
            check(metrics.cubes_generated == 0,
                  std::string(name) + " portfolio/" + std::to_string(workers) +
                      " cuts no cubes");
            check(metrics.steals == 0,
                  std::string(name) + " portfolio/" + std::to_string(workers) + " does not steal");
            check(static_cast<int>(metrics.worker_seconds.size()) == workers,
                  std::string(name) + " portfolio/" + std::to_string(workers) +
                      " records one busy time per worker");
        }
    }

    {
        const std::string path = "test_portfolio_one_var.cnf";
        {
            std::ofstream out(path);
            out << "p cnf 1 2\n1 0\n-1 0\n";
        }
        bool threw = false;
        Minisat::lbool result = Minisat::l_Undef;
        try {
            result = solve(Mode::Portfolio, 4, path);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        check(!threw && result == Minisat::l_False,
              "portfolio accepts four workers on a one-variable contradiction");
        std::remove(path.c_str());
    }

    {
        const std::string cnf = writeSatWithHardBranch(10);
        Metrics metrics;
        const auto t0 = std::chrono::steady_clock::now();
        const Minisat::lbool result = solve(Mode::Portfolio, 4, cnf, &metrics);
        const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        check(result == Minisat::l_True, "portfolio returns SAT for the extended pigeonhole");
        check(wall < 2.0 && metrics.wall_seconds < 2.0,
              "a satisfiable portfolio worker cancels the rest (wall " +
                  std::to_string(metrics.wall_seconds) + " s)");
        std::remove(cnf.c_str());
    }

    {
        // UNSAT stops at the first proof. The workers it interrupts return
        // l_Undef, and that must never replace the l_False answer. Random
        // polarity makes the workers finish at different times, so repeat.
        const std::string path = "test_portfolio_php_unsat.cnf";
        const int pigeons = 8;
        const int holes = pigeons - 1;
        auto var = [holes](int p, int h) { return p * holes + h + 1; };
        {
            std::ofstream out(path);
            out << "p cnf " << pigeons * holes << " "
                << pigeons + holes * pigeons * (pigeons - 1) / 2 << "\n";
            for (int p = 0; p < pigeons; ++p) {
                for (int h = 0; h < holes; ++h) out << var(p, h) << " ";
                out << "0\n";
            }
            for (int h = 0; h < holes; ++h) {
                for (int p = 0; p < pigeons; ++p) {
                    for (int q = p + 1; q < pigeons; ++q) {
                        out << -var(p, h) << " " << -var(q, h) << " 0\n";
                    }
                }
            }
        }
        bool all_unsat = true;
        for (int trial = 0; trial < 5; ++trial) {
            for (int workers : {2, 4, 8}) {
                if (solve(Mode::Portfolio, workers, path) != Minisat::l_False) all_unsat = false;
            }
        }
        check(all_unsat, "portfolio returns UNSAT for pigeonhole when the winner interrupts the rest");
        std::remove(path.c_str());
    }

    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
