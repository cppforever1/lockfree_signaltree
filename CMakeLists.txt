cmake_minimum_required(VERSION 3.10.0)
project(lockfree_signaltree VERSION 0.1.0 LANGUAGES C CXX)

# Set C++20 standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_CXX_EXTENSIONS OFF)

# Header-only library interface
add_library(lockfree_signaltree INTERFACE)
target_include_directories(lockfree_signaltree INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

find_package(spdlog REQUIRED)
target_link_libraries(lockfree_signaltree INTERFACE spdlog::spdlog)

include(CTest)
enable_testing()

find_package(Threads REQUIRED)

add_executable(test_lockfree_signaltree test_lockfree_signaltree.cpp)
target_compile_features(test_lockfree_signaltree PRIVATE cxx_std_20)
target_link_libraries(test_lockfree_signaltree PRIVATE Threads::Threads spdlog::spdlog)
add_test(NAME test_lockfree_signaltree COMMAND test_lockfree_signaltree)

set(CPACK_PROJECT_NAME ${PROJECT_NAME})
set(CPACK_PROJECT_VERSION ${PROJECT_VERSION})
include(CPack)
