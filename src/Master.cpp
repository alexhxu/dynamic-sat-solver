#include "Master.h"

#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

#include "Clause.h"
#include "Cube.h"
#include "Worker.h"

namespace {

// Split the shortest cube on the next variable index until there are exactly
// `workers` cubes. Powers of two come out balanced: workers 4 is every
// combination of variables 0 and 1. A formula without enough variables to
// cut that many ways throws.
std::vector<Cube> partition(int workers, int nvars) {
    std::vector<Cube> cubes(1);
    while (static_cast<int>(cubes.size()) < workers) {
        auto shortest = cubes.begin();
        for (auto it = cubes.begin() + 1; it != cubes.end(); ++it) {
            if (it->assumptions.size() < shortest->assumptions.size()) shortest = it;
        }
        const int var = static_cast<int>(shortest->assumptions.size());
        if (var >= nvars) {
            throw std::runtime_error("not enough variables to give each worker a cube");
        }
        auto children = shortest->divide(static_cast<Minisat::Var>(var));
        *shortest = std::move(children.first);
        cubes.push_back(std::move(children.second));
    }
    return cubes;
}

// pool struct
struct Pool {

    std::mutex mutex;
    // workers sleep until there is cube to take
    std::condition_variable work_ready;
    std::condition_variable results_ready; // workers report results

    std::deque<Cube> queue; // cubes not picked up yet
    int pending = 0; // all cubes unfinished (including currently solving)
    bool sat = false;
    bool done = false;
    bool any_undef = false; // at least one cube gave inconclusive result
};


// persistent worker thread (solve cube, reports, and waits instead of exiting)
void runWorker(Pool& pool, Worker& worker, double& busy, double& idle,
    const std::vector<std::unique_ptr<Worker>>& workers) {  
        using Clock = std::chrono::steady_clock;

        for (;;) {
            Cube cube;
            {
                std::unique_lock<std::mutex> lock(pool.mutex);

                // acquire the lock, wait for work
                const auto idle_start = Clock::now();

                // wait until pool is done or cube available
                pool.work_ready.wait(lock, [&] { 
                    return pool.done || !pool.queue.empty(); 
                });
                idle += std::chrono::duration<double>(Clock::now() - idle_start).count();

                if (pool.done) return;

                // take cube from queue
                cube = std::move(pool.queue.front());
                pool.queue.pop_front();
                worker.clearInterrupt();
            }   

            // lock released, solve the cube
            const auto busy_start = Clock::now();
            worker.importClauses();
            const Minisat::lbool result = worker.solve(cube);
            busy += std::chrono::duration<double>(Clock::now() - busy_start).count();

            // report result to pool
            {
                std::lock_guard<std::mutex> lock(pool.mutex);
                // found SAT
                if (result == Minisat::l_True) {
                    pool.sat = true;
                    pool.done = true;
                    pool.work_ready.notify_all(); // wake all sleeping workers
                } 
                else if (result == Minisat::l_Undef) {
                    pool.any_undef = true; 
                }
                --pool.pending;
                pool.results_ready.notify_one(); // wake master
            }

            // cancel workers outside lock solving a cube
            if (result == Minisat::l_True) {
                for (const std::unique_ptr<Worker>& other: workers) {
                    if (other.get() != &worker) other->requestInterrupt();
                }
            }

        }
}

    void SolverStats(
        const std::vector<std::unique_ptr<Worker>>& workers,
        const ClauseStore* store,
        Metrics& metrics) {

        for (const std::unique_ptr<Worker>& worker : workers) {
            metrics.conflicts += static_cast<long long>(worker->solver().conflicts);
            metrics.clauses_imported += worker->clausesImported();
        }

        if (store != nullptr) {
            metrics.clauses_shared = static_cast<long long>(store->size());
            metrics.clauses_dropped = static_cast<long long>(store->dropped());
        }
    }
}  // namespace

Master::Master(SchedulerConfig config) : config_(config) {}

Minisat::lbool Master::solve(const std::string& cnf_path, Metrics& metrics) {
    if (config_.workers < 1) {
        throw std::runtime_error("workers must be at least 1");
    }
    if (config_.share_clauses && config_.mode != Mode::Static &&
        config_.mode != Mode::Dynamic) {
        throw std::runtime_error("dynamic/static unspecified for clause sharing");
    }
    if (config_.mode == Mode::Sequential && config_.workers != 1) {
        throw std::runtime_error("sequential mode uses one worker");
    }
    if (config_.mode == Mode::Sequential) {
        return solveSequential(cnf_path, metrics);
    }
    if (config_.mode == Mode::Dynamic) {
        return solveDynamic(cnf_path, metrics);
    }
    if (config_.mode == Mode::Portfolio) {
        return solvePortfolio(cnf_path, metrics);
    }
    return solveStatic(cnf_path, metrics);
}

Minisat::lbool Master::solveSequential(const std::string& cnf_path, Metrics& metrics) {
    Worker worker(0);
    worker.load(cnf_path);

    const auto start = std::chrono::steady_clock::now();
    const Minisat::lbool result = worker.solve(Cube{});
    const auto stop = std::chrono::steady_clock::now();

    metrics.wall_seconds = std::chrono::duration<double>(stop - start).count();
    metrics.worker_seconds = {metrics.wall_seconds};
    metrics.cubes_generated = 1;
    metrics.conflicts = static_cast<long long>(worker.solver().conflicts);
    return result;
}

Minisat::lbool Master::solveStatic(const std::string& cnf_path, Metrics& metrics) {
    const int n = config_.workers;

    ClauseStore store;

    std::vector<std::unique_ptr<Worker>> workers;
    workers.reserve(n);

    for (int i = 0; i < n; ++i) {
        workers.push_back(std::make_unique<Worker>(i));

        if (config_.share_clauses) workers.back()->setClauseStore(&store);

        workers.back()->load(cnf_path);
    }

    // init pool and work queue
    Pool pool;
    for (Cube & cube: partition(n, workers.front()->solver().nVars())) {
        pool.queue.push_back(std::move(cube));
    }
    pool.pending = static_cast<int>(pool.queue.size());

    // init metrics
    metrics.worker_seconds.assign(n, 0.0);
    metrics.worker_idle_seconds.assign(n, 0.0);
    const auto start = std::chrono::steady_clock::now();

    // launch persistent workers
    std::vector<std::thread> threads;
    threads.reserve(n);
    for (int i = 0; i < n; ++i) {
        threads.emplace_back(runWorker, std::ref(pool), std::ref(*workers[i]),
            std::ref(metrics.worker_seconds[i]),
            std::ref(metrics.worker_idle_seconds[i]), 
            std::cref(workers));
    }
    
    {
        std::unique_lock<std::mutex> lock(pool.mutex);
        // master waits until a worker reports SAT or no more cubes
        pool.results_ready.wait(lock, [&] {
            return pool.sat || pool.pending == 0;
        });
        pool.done = true;
        pool.work_ready.notify_all();
    }

    for (std::thread& thread: threads) thread.join();
    const auto stop = std::chrono::steady_clock::now();

    // calculate metrics
    metrics.wall_seconds = std::chrono::duration<double>(stop - start).count();
    metrics.cubes_generated = n;
    metrics.idle_seconds = 0.0;
    for (double seconds:metrics.worker_idle_seconds) metrics.idle_seconds += seconds;

    // return SAT result
    SolverStats(workers, config_.share_clauses ? &store : nullptr, metrics);
    if (pool.sat) return Minisat::l_True;
    if (pool.any_undef) return Minisat::l_Undef;
    return Minisat::l_False;

}

Minisat::lbool Master::solveDynamic(const std::string& cnf_path, Metrics& metrics) {
    using clock = std::chrono::steady_clock;
    const int n = config_.workers;

    ClauseStore store;

    std::vector<std::unique_ptr<Worker>> workers;
    workers.reserve(n);

    for (int i = 0; i < n; ++i) {
        workers.push_back(std::make_unique<Worker>(i));

        if (config_.share_clauses) workers.back()->setClauseStore(&store);

        workers.back()->load(cnf_path);
    }
    const std::vector<Cube> initial = partition(n, workers.front()->solver().nVars());

    struct Shared {
        std::mutex mu;
        std::condition_variable cv;
        std::vector<char> has_job;
        std::vector<Cube> job;
        std::vector<char> running;
        std::vector<char> idle;
        std::vector<char> reserved;
        std::vector<char> splittable;
        std::vector<char> steal_sent;
        std::vector<int> steal_for;
        std::vector<clock::time_point> run_since;
        std::vector<clock::time_point> idle_since;
        std::vector<clock::time_point> interrupt_sent;
        std::vector<double> busy;
        std::vector<double> idle_acc;
        bool stop = false;
        struct Event {
            int id;
            Minisat::lbool result;
            clock::time_point returned;
        };
        std::vector<Event> events;
    } shared;

    const auto start_time = clock::now();
    shared.has_job.assign(n, 1);
    shared.job = initial;
    shared.running.assign(n, 0);
    shared.idle.assign(n, 0);
    shared.reserved.assign(n, 0);
    shared.splittable.assign(n, 1);
    shared.steal_sent.assign(n, 0);
    shared.steal_for.assign(n, -1);
    shared.run_since.assign(n, start_time);
    shared.idle_since.assign(n, start_time);
    shared.interrupt_sent.assign(n, start_time);
    shared.busy.assign(n, 0.0);
    shared.idle_acc.assign(n, 0.0);

    std::vector<std::thread> threads;
    threads.reserve(n);
    for (int i = 0; i < n; ++i) {
        threads.emplace_back([&, i] {
            while (true) {
                Cube cube;
                {
                    std::unique_lock<std::mutex> lock(shared.mu);
                    shared.cv.wait(lock, [&] { return shared.stop || shared.has_job[i]; });
                    if (shared.stop && !shared.has_job[i]) {
                        if (shared.idle[i]) {
                            shared.idle_acc[i] += std::chrono::duration<double>(
                                                      clock::now() - shared.idle_since[i])
                                                      .count();
                            shared.idle[i] = 0;
                        }
                        return;
                    }
                    cube = shared.job[i];
                    shared.has_job[i] = 0;
                    if (shared.idle[i]) {
                        shared.idle_acc[i] += std::chrono::duration<double>(
                                                  clock::now() - shared.idle_since[i])
                                                  .count();
                        shared.idle[i] = 0;
                    }
                    workers[i]->clearInterrupt();
                    shared.running[i] = 1;
                    shared.run_since[i] = clock::now();
                }

                const auto began = clock::now();
                workers[i]->importClauses();
                const Minisat::lbool result = workers[i]->solve(cube);
                const auto ended = clock::now();
                {
                    std::unique_lock<std::mutex> lock(shared.mu);
                    shared.busy[i] += std::chrono::duration<double>(ended - began).count();
                    shared.running[i] = 0;
                    if (shared.stop) return;
                    shared.events.push_back({i, result, ended});
                    shared.cv.notify_all();
                }
            }
        });
    }

    int outstanding = n;
    int steals = 0;
    int cubes = n;
    double latency_sum = 0.0;
    double latency_max = 0.0;
    int latency_n = 0;
    bool sat = false;

    auto assign_job = [&](int id, Cube cube, bool can_split) {
        if (shared.idle[id]) {
            shared.idle_acc[id] +=
                std::chrono::duration<double>(clock::now() - shared.idle_since[id]).count();
            shared.idle[id] = 0;
        }
        shared.job[id] = std::move(cube);
        shared.has_job[id] = 1;
        shared.reserved[id] = 0;
        shared.splittable[id] = can_split ? 1 : 0;
        shared.steal_sent[id] = 0;
        shared.cv.notify_all();
    };

    {
        std::unique_lock<std::mutex> lock(shared.mu);
        while (outstanding > 0 && !sat) {
            if (shared.events.empty()) {
                bool launched = false;
                double soonest = -1.0;
                const auto now = clock::now();
                for (int idle_id = 0; idle_id < n; ++idle_id) {
                    if (!shared.idle[idle_id] || shared.reserved[idle_id]) continue;
                    int victim = -1;
                    double longest = -1.0;
                    for (int j = 0; j < n; ++j) {
                        if (!shared.running[j] || shared.steal_sent[j] || !shared.splittable[j]) continue;
                        const double ran =
                            std::chrono::duration<double>(now - shared.run_since[j]).count();
                        if (ran < config_.min_runtime_sec) {
                            const double remain = config_.min_runtime_sec - ran;
                            if (soonest < 0.0 || remain < soonest) soonest = remain;
                            continue;
                        }
                        if (ran > longest) {
                            longest = ran;
                            victim = j;
                        }
                    }
                    if (victim < 0) continue;
                    shared.steal_sent[victim] = 1;
                    shared.steal_for[victim] = idle_id;
                    shared.reserved[idle_id] = 1;
                    shared.interrupt_sent[victim] = clock::now();
                    workers[victim]->requestInterrupt();
                    launched = true;
                }
                if (!launched) {
                    if (soonest > 0.0) {
                        shared.cv.wait_for(lock, std::chrono::duration<double>(soonest));
                    } else {
                        shared.cv.wait(lock, [&] { return !shared.events.empty() || shared.stop; });
                    }
                }
                continue;
            }

            while (!shared.events.empty() && !sat) {
                const Shared::Event ev = shared.events.back();
                shared.events.pop_back();
                if (ev.result == Minisat::l_True) {
                    sat = true;
                    break;
                }
                if (ev.result == Minisat::l_False) {
                    if (shared.steal_for[ev.id] >= 0) {
                        shared.reserved[shared.steal_for[ev.id]] = 0;
                    }
                    shared.steal_sent[ev.id] = 0;
                    shared.steal_for[ev.id] = -1;
                    shared.idle[ev.id] = 1;
                    shared.reserved[ev.id] = 0;
                    shared.idle_since[ev.id] = ev.returned;
                    outstanding--;
                    continue;
                }

                if (!shared.steal_sent[ev.id]) {
                    assign_job(ev.id, workers[ev.id]->currentCube(), true);
                    continue;
                }

                const double latency = std::chrono::duration<double>(ev.returned - shared.interrupt_sent[ev.id])
                                   .count();
                latency_sum += latency;
                latency_n++;

                // update max
                if (latency > latency_max) latency_max = latency;

                const int idle_id = shared.steal_for[ev.id];
                shared.steal_sent[ev.id] = 0;
                shared.steal_for[ev.id] = -1;
                const Minisat::Var var = workers[ev.id]->pickDivisionVar(config_.heuristic);
                const Cube base = workers[ev.id]->currentCube();
                if (var == Minisat::var_Undef || idle_id < 0 || !shared.idle[idle_id]) {
                    shared.reserved[idle_id < 0 ? ev.id : idle_id] = 0;
                    assign_job(ev.id, base, false);
                    continue;
                }
                auto children = base.divide(var);
                assign_job(ev.id, std::move(children.first), true);
                assign_job(idle_id, std::move(children.second), true);
                steals++;
                cubes++;
                outstanding++;
            }
        }

        shared.stop = true;
        for (int i = 0; i < n; ++i) {
            shared.has_job[i] = 0;
            workers[i]->requestInterrupt();
        }
        shared.cv.notify_all();
    }

    for (std::thread& thread : threads) thread.join();

    metrics.wall_seconds = std::chrono::duration<double>(clock::now() - start_time).count();
    metrics.worker_seconds = shared.busy;
    metrics.worker_idle_seconds = shared.idle_acc;
    metrics.idle_seconds = 0.0;
    for (double t : shared.idle_acc) metrics.idle_seconds += t;
    metrics.cubes_generated = cubes;
    metrics.steals = steals;
    metrics.interrupt_latency_seconds = latency_n == 0 ? 0.0 : latency_sum / latency_n;
    metrics.max_interrupt_latency_seconds = latency_max;

    SolverStats(workers, config_.share_clauses ? &store : nullptr, metrics);

    return sat ? Minisat::l_True : Minisat::l_False;
}

Minisat::lbool Master::solvePortfolio(const std::string& cnf_path, Metrics& metrics) {
    using clock = std::chrono::steady_clock;
    const int n = config_.workers;
    // MiniSat's stock seed, shifted per worker. Distinct positive values.
    constexpr double k_base_seed = 91648253.0;
    constexpr double k_seed_stride = 1000003.0;

    std::vector<std::unique_ptr<Worker>> workers;
    workers.reserve(n);
    for (int i = 0; i < n; ++i) {
        workers.push_back(std::make_unique<Worker>(i));
        workers.back()->setRandomSeed(k_base_seed + static_cast<double>(i) * k_seed_stride);
        workers.back()->load(cnf_path);
    }

    struct Sync {
        std::mutex mutex;
        std::condition_variable cv;
        int finished = 0;
        bool sat = false;
        bool unsat = false;
        bool undef = false;
    } sync;

    metrics.worker_seconds.assign(n, 0.0);
    metrics.worker_idle_seconds.assign(n, 0.0);
    const auto start = clock::now();

    std::vector<std::thread> threads;
    threads.reserve(n);
    for (int i = 0; i < n; ++i) {
        threads.emplace_back([&, i] {
            Worker& worker = *workers[i];
            const auto t0 = clock::now();
            const Minisat::lbool result = worker.solve(Cube{});
            const double busy = std::chrono::duration<double>(clock::now() - t0).count();
            bool won = false;
            {
                std::lock_guard<std::mutex> lock(sync.mutex);
                metrics.worker_seconds[i] = busy;
                if (result == Minisat::l_True) {
                    sync.sat = true;
                    won = true;
                } else if (result == Minisat::l_False) {
                    // Every worker holds the whole formula and an empty cube,
                    // so one UNSAT is already a complete proof.
                    sync.unsat = true;
                    won = true;
                } else {
                    sync.undef = true;
                }
                ++sync.finished;
                sync.cv.notify_one();
            }
            if (won) {
                for (const std::unique_ptr<Worker>& other : workers) {
                    if (other.get() != &worker) other->requestInterrupt();
                }
            }
        });
    }

    {
        std::unique_lock<std::mutex> lock(sync.mutex);
        sync.cv.wait(lock, [&] { return sync.sat || sync.unsat || sync.finished == n; });
    }
    for (const std::unique_ptr<Worker>& worker : workers) worker->requestInterrupt();
    for (std::thread& thread : threads) thread.join();

    metrics.wall_seconds = std::chrono::duration<double>(clock::now() - start).count();
    metrics.cubes_generated = 0;
    metrics.steals = 0;
    metrics.idle_seconds = 0.0;
    SolverStats(workers, nullptr, metrics);

    // A finished worker's answer beats the l_Undef returned by workers that
    // the winner interrupted.
    if (sync.sat) return Minisat::l_True;
    if (sync.unsat) return Minisat::l_False;
    return Minisat::l_Undef;
}
