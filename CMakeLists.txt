cmake_minimum_required(VERSION 3.10)
project(CoWBTree VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)

include_directories(include)

enable_testing()

# ---------------------------------------------------------
# 1. main.cpp
# ---------------------------------------------------------
add_executable(db_app main.cpp)

# ---------------------------------------------------------
# 2. Unit Tests
# ---------------------------------------------------------
add_executable(unit_test tests/unit_test.cpp)
add_test(NAME UnitTest COMMAND unit_test)

# ---------------------------------------------------------
# 3. Integration Tests
# ---------------------------------------------------------
add_executable(integration_test tests/integration_test.cpp)
add_test(NAME IntegrationTest COMMAND integration_test)

# ---------------------------------------------------------
# 4. Concurrency & Space Reuse Tests
# ---------------------------------------------------------
add_executable(concurrency_test tests/concurrency_test.cpp)
target_link_libraries(concurrency_test PRIVATE Threads::Threads)
add_test(NAME ConcurrencyTest COMMAND concurrency_test)