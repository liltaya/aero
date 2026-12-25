add_library(
    aero_engine STATIC
    src/geometry.cpp
    src/scaling.cpp
    src/solver.cpp
)

target_include_directories(aero_engine PUBLIC include)

# Contracted multiply-adds would make results depend on the compiler's choices.
target_compile_options(
    aero_engine
    PUBLIC
        -ffp-contract=off
    PRIVATE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion
)

# OpenMP is used when it is there. Apple's compiler ships without it, so the engine
# then runs on one thread; `brew install libomp` adds it.
if(AERO_OPENMP)
    if(APPLE AND NOT DEFINED OpenMP_ROOT)
        foreach(prefix /opt/homebrew/opt/libomp /usr/local/opt/libomp)
            if(EXISTS ${prefix}/include/omp.h)
                set(OpenMP_ROOT ${prefix})
            endif()
        endforeach()
    endif()
    find_package(OpenMP COMPONENTS CXX)
    if(OpenMP_CXX_FOUND)
        target_link_libraries(aero_engine PUBLIC OpenMP::OpenMP_CXX)
        message(STATUS "AERO: OpenMP ${OpenMP_CXX_VERSION} found, the solver uses all cores")
    else()
        message(STATUS "AERO: OpenMP not found, the solver runs on one thread")
    endif()
endif()

if(ENABLE_SANITIZERS)
    target_compile_options(
        aero_engine PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer -g
    )
    target_link_options(aero_engine PUBLIC -fsanitize=address,undefined)
endif()

add_executable(aero_benchmark benchmarks/throughput.cpp)
target_link_libraries(aero_benchmark PRIVATE aero_engine)

if(NOT BUILD_TESTING)
    return()
endif()

include(FetchContent)

FetchContent_Declare(
    googletest
    URL
        https://github.com/google/googletest/archive/refs/tags/v1.18.0.zip
    URL_HASH
        SHA256=63b9c77751a5b8f492486005f67533fdc58682b67476fcb91650be5958d5195a
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(
    aero_engine_tests
    tests/analytic_test.cpp
    tests/boundary_test.cpp
    tests/conservation_test.cpp
    tests/geometry_test.cpp
    tests/lattice_test.cpp
    tests/scaling_test.cpp
)
target_link_libraries(aero_engine_tests PRIVATE aero_engine GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(aero_engine_tests DISCOVERY_TIMEOUT 60)
