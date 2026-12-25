cmake_minimum_required(VERSION 3.22)

project(
    Aero
    VERSION 0.1.0
    DESCRIPTION "Lattice Boltzmann flow solver for a virtual wind tunnel"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(ENABLE_SANITIZERS "Enable AddressSanitizer and UBSan" OFF)
option(AERO_PYTHON "Build the Python module" OFF)
option(AERO_OPENMP "Run the solver on several cores with OpenMP" ON)

include(CTest)

add_subdirectory(engine)

if(AERO_PYTHON)
    add_subdirectory(bindings)
endif()
