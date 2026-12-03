#include "Worker.h"

#include <cstddef>
#include <stdexcept>
#include <vector>

#include <zlib.h>

#include "minisat/core/Dimacs.h"

Worker::Worker(int id) : id_(id), solver_(std::make_unique<DivisionSolver>()) {}

void Worker::load(const std::string& cnf_path) {
    solver_ = std::make_unique<DivisionSolver>();
    solver_->verbosity = 0;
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
    
    // flip count (ignored for now)
    if (heuristic != DivisionHeuristic::Activity) return Minisat::var_Undef;

    const int var_count = solver_->nVars();

    /*
    mark variables that in the cube with true, init as false
    */
   std::vector<bool> in_cube(static_cast<std::size_t>(var_count), false);
   for (Minisat::Lit lit: current_cube_.assumptions) {
    const Minisat::Var v = Minisat::var(lit);
    if (v >= 0 && v < var_count) in_cube[static_cast<std::size_t>(v)] = true;
   }

   Minisat::Var best = Minisat::var_Undef; // highest activity seen so far
   double best_activity = 0.0;
   Minisat::Var lowest_index = Minisat::var_Undef; // lowest eligible index

   for (Minisat:: Var v = 0; v < var_count; ++v) {
        // skip vars in cube
        if (in_cube[static_cast<std::size_t>(v)]) continue;

        // skip vars at decision level 0 (only eval l_Undef)
        if (solver_->value(v) != Minisat::l_Undef) continue;

        // lowest eligible index
        if (lowest_index == Minisat::var_Undef) lowest_index  = v;

        // find highest activity
        const double a = solver_->activityOf(v);
        if (a > best_activity) {
            best_activity = a;
            best = v;
        }

   }

    // fallback to lowest eligible index if all candidates had 0 activity
    return best != Minisat::var_Undef ? best : lowest_index;


}
