#pragma once

#include "minisat/core/Solver.h"

// read protected activity variable
class DivisionSolver: public Minisat::Solver {
    public:
        double activityOf(Minisat::Var var) const { return activity[var]; }
};