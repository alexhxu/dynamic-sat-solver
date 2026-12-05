#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "Clause.h"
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

Minisat::lbool solve(Mode mode, int workers, const std::string& cnf, bool share,
                     Metrics* metrics = nullptr) {
    SchedulerConfig config;
    config.mode = mode;
    config.workers = workers;
    config.heuristic = DivisionHeuristic::Activity;
    config.min_runtime_sec = 0.0;
    config.share_clauses = share;
    Metrics local;
    Metrics& out = metrics == nullptr ? local : *metrics;
    return Master(config).solve(cnf, out);
}

// Variable 1 satisfies every pigeonhole clause, so the formula is SAT. With
// variable 1 false what is left is plain pigeonhole, which is UNSAT and costs
// many conflicts to refute. A worker handed the cube {not 1} therefore learns
// a pile of clauses under an assumption no model of the formula agrees with.
std::string writeSatWithHardBranch(int pigeons) {
    const int holes = pigeons - 1;
    auto php_var = [holes](int p, int h) { return 1 + p * holes + h + 1; };
    const int clauses = pigeons + holes * pigeons * (pigeons - 1) / 2;
    const std::string path = "test_sharing_php.cnf";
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

// One side of variable 1 is a unit contradiction, so that worker finishes at
// once and goes looking for work. The other side is pigeonhole, long enough to
// be worth stealing, which forces a cube split and a second import.
std::string writeStealInstance(int pigeons) {
    const int holes = pigeons - 1;
    auto php_var = [holes](int p, int h) { return 1 + p * holes + h + 1; };
    const int php_clauses = pigeons + holes * pigeons * (pigeons - 1) / 2;
    const std::string path = "test_sharing_steal.cnf";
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
        std::cerr << "usage: test_sharing <smoke-sat.cnf> <smoke-unsat.cnf>\n";
        return EXIT_FAILURE;
    }
    const std::string sat_cnf = argv[1];
    const std::string unsat_cnf = argv[2];

    // ---- the eight-literal restriction, and the cursor ----
    {
        ClauseStore store;
        Minisat::vec<Minisat::Lit> clause;
        for (int i = 0; i < ClauseStore::max_clause_size; ++i) {
            clause.push(Minisat::mkLit(i, false));
        }
        store.add(0, clause);
        check(store.size() == 1 && store.dropped() == 0,
              "a clause of exactly 8 literals is shared");

        clause.push(Minisat::mkLit(ClauseStore::max_clause_size, false));
        store.add(0, clause);
        check(store.size() == 1 && store.dropped() == 1,
              "a clause of 9 literals is dropped");

        std::size_t cursor = 0;
        std::vector<std::vector<Minisat::Lit>> taken;
        store.copySince(0, cursor, taken);
        check(taken.empty() && cursor == 1, "a worker does not import its own clause");

        cursor = 0;
        store.copySince(1, cursor, taken);
        check(taken.size() == 1 && taken.front().size() == 8,
              "another worker imports the shared clause");

        store.copySince(1, cursor, taken);
        check(taken.empty(), "the cursor prevents a second import of the same clause");
    }

    // ---- exported clauses are implied by the formula, not by the cube ----
    {
        const std::string cnf = writeSatWithHardBranch(9);

        ClauseStore store;
        Worker producer(0);
        producer.setClauseStore(&store);
        producer.load(cnf);
        Cube hard;
        hard.assumptions.push_back(Minisat::mkLit(0, true));  // variable 1, negated
        const Minisat::lbool branch = producer.solve(hard);
        check(branch == Minisat::l_False, "the hard cube is unsatisfiable");
        check(store.size() > 0, "refuting a cube exports short clauses");
        check(producer.solver().conflicts > 0, "the producer hit conflicts");

        // A second worker takes all of them and then solves the WHOLE formula,
        // which is satisfiable. It must stay satisfiable: if the cube literal
        // had leaked in as a global fact, this would come back UNSAT.
        Worker consumer(1);
        consumer.setClauseStore(&store);
        consumer.load(cnf);
        const int imported = consumer.importClauses();
        check(imported > 0, "a second worker imports the exported clauses");
        check(imported == consumer.clausesImported(), "the worker counts its imports");
        check(consumer.importClauses() == 0, "nothing is imported twice");
        check(consumer.solve(Cube{}) == Minisat::l_True,
              "clauses learnt under a cube keep the full formula satisfiable");

        std::remove(cnf.c_str());
    }

    // ---- sharing does not change the answer, and off means off ----
    for (const auto& item : {std::make_pair("smoke-sat", sat_cnf),
                             std::make_pair("smoke-unsat", unsat_cnf)}) {
        const Minisat::lbool expected = solve(Mode::Sequential, 1, item.second, false);
        for (int workers : {2, 4}) {
            const std::string tag = std::string(item.first) + "/" + std::to_string(workers);
            Metrics off;
            const Minisat::lbool without = solve(Mode::Dynamic, workers, item.second, false, &off);
            Metrics on;
            const Minisat::lbool with = solve(Mode::Dynamic, workers, item.second, true, &on);
            check(without == expected, tag + " dynamic without sharing matches sequential");
            check(with == expected, tag + " dynamic with sharing matches sequential");
            check(off.clauses_shared == 0 && off.clauses_imported == 0 &&
                      off.clauses_dropped == 0,
                  tag + " shares nothing when sharing is disabled");

            Metrics stat;
            check(solve(Mode::Static, workers, item.second, true, &stat) == expected,
                  tag + " static with sharing matches sequential");
        }
    }

    // ---- a real run moves clauses between workers ----
    {
        const std::string cnf = writeStealInstance(8);
        bool stole = false;
        Metrics metrics;
        Minisat::lbool result = Minisat::l_Undef;
        for (int attempt = 0; attempt < 8 && !stole; ++attempt) {
            metrics = Metrics();
            result = solve(Mode::Dynamic, 2, cnf, true, &metrics);
            stole = metrics.steals >= 1;
        }
        check(result == Minisat::l_False, "the stolen branch is still unsatisfiable with sharing");
        check(stole, "the idle worker steals the long branch");
        check(metrics.clauses_shared > 0, "the run fills the shared pool");
        check(metrics.clauses_imported > 0, "a worker imports at a cube handoff");
        check(metrics.conflicts > 0, "conflicts are counted across workers");
        std::remove(cnf.c_str());
    }

    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}