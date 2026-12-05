#pragma once

#include "Clause.h"
#include "minisat/core/Solver.h"

// read protected activity variable
class DivisionSolver: public Minisat::Solver {
    public:
        double activityOf(Minisat::Var var) const { return activity[var]; }

        // connect MiniSat solver to shared clause storage
        void shareTo(ClauseStore* store, int worker_id) {
            store_ = store;
            worker_id_ = worker_id;
        }

        // override and publish clause to shared storage
        void onLearnt(const Minisat::vec<Minisat::Lit>& learnt) override {
            if (store_ != nullptr)
                store_->add(worker_id_, learnt);
        }

    private:
        ClauseStore* store_ = nullptr;
        int worker_id_ = -1;
};