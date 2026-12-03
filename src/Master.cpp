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

}  // namespace

Master::Master(SchedulerConfig config) : config_(config) {}

Minisat::lbool Master::solve(const std::string& cnf_path, Metrics& metrics) {
    if (config_.workers < 1) {
        throw std::runtime_error("workers must be at least 1");
    }
    if (config_.share_clauses) {
        throw std::runtime_error("clause sharing is not implemented");
    }
    if (config_.mode == Mode::Dynamic) {
        throw std::runtime_error("dynamic division is not implemented");
    }
    if (config_.mode == Mode::Sequential && config_.workers != 1) {
        throw std::runtime_error("sequential mode uses one worker");
    }
    if (config_.mode == Mode::Sequential) {
        return solveSequential(cnf_path, metrics);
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
    return result;
}

Minisat::lbool Master::solveStatic(const std::string& cnf_path, Metrics& metrics) {
    const int n = config_.workers;
    std::vector<std::unique_ptr<Worker>> workers;
    workers.reserve(n);
    for (int i = 0; i < n; ++i) {
        workers.push_back(std::make_unique<Worker>(i));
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
    if (pool.sat) return Minisat::l_True;
    if (pool.any_undef) return Minisat::l_Undef;
    return Minisat::l_False;

}
