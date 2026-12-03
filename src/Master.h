#pragma once

#include <string>

#include "Metrics.h"
#include "SchedulerConfig.h"
#include "minisat/core/SolverTypes.h"

// Owns the worker threads. Sequential mode solves the full formula on one
// worker. Static mode splits the root cube once and gives each worker one
// subspace. Dynamic mode keeps the workers alive and splits the longest-running
// cube when another worker is idle. Portfolio mode gives every worker the full
// formula and a different random seed, with no cubes.
class Master {
public:
    explicit Master(SchedulerConfig config);

    Minisat::lbool solve(const std::string& cnf_path, Metrics& metrics);

private:
    Minisat::lbool solveSequential(const std::string& cnf_path, Metrics& metrics);
    Minisat::lbool solveStatic(const std::string& cnf_path, Metrics& metrics);
    Minisat::lbool solveDynamic(const std::string& cnf_path, Metrics& metrics);
    Minisat::lbool solvePortfolio(const std::string& cnf_path, Metrics& metrics);

    SchedulerConfig config_;
};
