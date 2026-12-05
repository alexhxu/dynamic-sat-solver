#include "Clause.h"

#include <utility>

void ClauseStore::add(int worker, const Minisat::vec<Minisat::Lit>& clause) {

    // reject a clause if it is too long
    if (clause.size() > max_clause_size) {
        std::lock_guard<std::mutex> lock(mutex_);
        ++dropped_;
        return;
    }

    // copy the clause and record the worker that produced it
    Clause c;
    c.producer = worker;
    c.literals.reserve(static_cast<std::size_t>(clause.size()));

    for (int i = 0; i < clause.size(); ++i) c.literals.push_back(clause[i]);

    std::lock_guard<std::mutex> lock(mutex_);
    entries_.push_back(std::move(c));

}

void ClauseStore::copySince(int id, std::size_t& worker_ptr, std::vector<std::vector<Minisat::Lit>>& out) const {
    
    out.clear();
    std::lock_guard<std::mutex> lock(mutex_);

    for (std::size_t i = worker_ptr; i < entries_.size(); ++i) {
        if (entries_[i].producer == id) continue; // ignore own clauses
        out.push_back(entries_[i].literals);
    }

    // workers won't read previously examined entries
    worker_ptr = entries_.size(); 
}

std::size_t ClauseStore::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return entries_.size();
}

std::size_t ClauseStore::dropped() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return dropped_;
}
