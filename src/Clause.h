/*
clause.cpp - every worker can publish/retrieve learned clauses
*/

#pragma once

#include <cstddef>
#include <mutex>
#include <vector>

#include "minisat/core/SolverTypes.h"

class ClauseStore {
    public:
        static constexpr int max_clause_size = 8;

        // publish a cluase
        void add(int worker, const Minisat::vec<Minisat::Lit>& clause);

        // copy clauses worker hasn't seen yet
        void copySince(int id, std::size_t& worker_ptr, std::vector<std::vector<Minisat::Lit>>& out) const;

        std::size_t size() const; // num accepted clauses
        std::size_t dropped() const; // num rejected clauses
    
    private:
        struct Clause {
            int producer;
            std::vector<Minisat::Lit> literals;
        };
        
        mutable std::mutex mutex_;
        std::vector<Clause> entries_; // accepted clauses
        std::size_t dropped_ = 0;
};