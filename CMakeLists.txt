cmake_minimum_required(VERSION 3.16)
project(dynamic-sat-solver LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

# MiniSat 2.2, vendored from https://github.com/niklasso/minisat
# commit 37dc6c67e2af26379d88ce349eb9c4c6160e8543
add_library(minisat STATIC
    third_party/minisat/minisat/utils/Options.cc
    third_party/minisat/minisat/utils/System.cc
    third_party/minisat/minisat/core/Solver.cc
    third_party/minisat/minisat/simp/SimpSolver.cc
)
target_include_directories(minisat SYSTEM PUBLIC third_party/minisat)
target_compile_definitions(minisat PUBLIC __STDC_FORMAT_MACROS __STDC_LIMIT_MACROS)
target_link_libraries(minisat PUBLIC ZLIB::ZLIB)
# MiniSat predates C++11 literal rules ("%"PRIi64). The flag is PUBLIC because
# our translation units include those headers. -w stays private so our code
# is still built with -Wall.
target_compile_options(minisat PRIVATE -w)
target_compile_options(minisat PUBLIC -Wno-reserved-user-defined-literal)

add_library(dss_core STATIC
    src/Clause.cpp
    src/Cube.cpp
    src/Worker.cpp
    src/Master.cpp
    src/Metrics.cpp
)
target_include_directories(dss_core PUBLIC src)
target_link_libraries(dss_core PUBLIC minisat Threads::Threads)
target_compile_options(dss_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(dssolver src/main.cpp)
target_link_libraries(dssolver PRIVATE dss_core)
target_compile_options(dssolver PRIVATE -Wall -Wextra -Wpedantic)

enable_testing()
add_executable(test_interrupt tests/test_interrupt.cpp)
target_link_libraries(test_interrupt PRIVATE dss_core)
target_compile_options(test_interrupt PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME interrupt COMMAND test_interrupt)

add_executable(test_static tests/test_static.cpp)
target_link_libraries(test_static PRIVATE dss_core)
target_compile_options(test_static PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME static_partition
    COMMAND test_static
        ${CMAKE_SOURCE_DIR}/benches/smoke-sat.cnf
        ${CMAKE_SOURCE_DIR}/benches/smoke-unsat.cnf)

add_executable(test_dynamic tests/test_dynamic.cpp)
target_link_libraries(test_dynamic PRIVATE dss_core)
target_compile_options(test_dynamic PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME dynamic_division
    COMMAND test_dynamic
        ${CMAKE_SOURCE_DIR}/benches/smoke-sat.cnf
        ${CMAKE_SOURCE_DIR}/benches/smoke-unsat.cnf)

add_executable(test_portfolio tests/test_portfolio.cpp)
target_link_libraries(test_portfolio PRIVATE dss_core)
target_compile_options(test_portfolio PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME portfolio
    COMMAND test_portfolio
        ${CMAKE_SOURCE_DIR}/benches/smoke-sat.cnf
        ${CMAKE_SOURCE_DIR}/benches/smoke-unsat.cnf)

add_executable(test_sharing tests/test_sharing.cpp)
target_link_libraries(test_sharing PRIVATE dss_core)
target_compile_options(test_sharing PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME clause_sharing
    COMMAND test_sharing
        ${CMAKE_SOURCE_DIR}/benches/smoke-sat.cnf
        ${CMAKE_SOURCE_DIR}/benches/smoke-unsat.cnf)