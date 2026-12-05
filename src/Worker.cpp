#include "Worker.h"

#include <cstddef>
#include <stdexcept>
#include <vector>

#include <zlib.h>

#include "minisat/core/Dimacs.h"

Worker::Worker(int id) : id_(id), solver_(std::make_unique<DivisionSolver>()) {}

void Worker::setRandomSeed(double seed) {
    diversify_ = true;
    random_seed_ = seed;
}

void Worker::load(const std::string& cnf_path) {
    solver_ = std::make_unique<DivisionSolver>();
    solver_->verbosity = 0;

    solver_->shareTo(store_, id_);

    if (diversify_) {
        solver_->random_seed = random_seed_;
        solver_->rnd_pol = true;
    }
    gzFile in = gzopen(cnf_path.c_str(), "rb");
    if (in == nullptr) {
        throw std::runtime_error("cannot open CNF: " + cnf_path);
    }
    Minisat::parse_DIMACS(in, *solver_);
    gzclose(in);
}

Minisat::lbool Worker::solve(const Cube& cube) {
    current_cube_ = cube;
    Minisat::vec<Minisat::Lit> assumps;
    for (Minisat::Lit lit : cube.assumptions) {
        assumps.push(lit);
    }
    return solver_->solveLimited(assumps);
}

void Worker::requestInterrupt() { solver_->interrupt(); }

void Worker::clearInterrupt() { solver_->clearInterrupt(); }

DivisionSolver& Worker::solver() { return *solver_; }

Minisat::Var Worker::pickDivisionVar(DivisionHeuristic heuristic) const {
    const int var_count = solver_->nVars();
    std::vector<char> in_cube(static_cast<std::size_t>(var_count), 0);
    for (Minisat::Lit lit : current_cube_.assumptions) {
        const Minisat::Var v = Minisat::var(lit);
        if (v >= 0 && v < var_count) in_cube[static_cast<std::size_t>(v)] = 1;
    }

    Minisat::Var best = Minisat::var_Undef;
    double best_score = 0.0;
    Minisat::Var lowest_index = Minisat::var_Undef;
    for (Minisat::Var v = 0; v < var_count; ++v) {
        if (in_cube[static_cast<std::size_t>(v)]) continue;
        if (solver_->value(v) != Minisat::l_Undef) continue;
        if (lowest_index == Minisat::var_Undef) lowest_index = v;
        const double score = heuristic == DivisionHeuristic::FlipCount
                                 ? static_cast<double>(solver_->flipsOf(v))
                                 : solver_->activityOf(v);
        if (score > best_score) {
            best_score = score;
            best = v;
        }
    }
    // No variable has been touched yet. Split on the lowest index that is still free.
    return best != Minisat::var_Undef ? best : lowest_index;
}

void Worker::setClauseStore(ClauseStore* store) {
    store_ = store;
    if (solver_) solver_->shareTo(store_, id_);
}

int Worker::importClauses() {

    // enabled sharing
    if (store_ == nullptr) return 0;

    store_->copySince(id_, import_examined_, import_buffer_);

    Minisat::vec<Minisat::Lit> clause;
    int added = 0;

    for (const std::vector<Minisat::Lit>& shared : import_buffer_) {
        clause.clear();
        bool known_vars = true;

        // validate the vars
        for (Minisat::Lit lit : shared) {
            if (Minisat::var(lit) >= solver_->nVars()) {
                known_vars = false;
                break;
            }
            clause.push(lit);
        }

        if (!known_vars) continue;

        // insert clause into minisat
        if (!solver_->addClause_(clause)) break; // if false, need to report UNSAT

        ++added;
    }

    clauses_imported_ += added;
    return added;
}
