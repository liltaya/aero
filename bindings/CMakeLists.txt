find_package(pybind11 CONFIG REQUIRED)

pybind11_add_module(_engine python_module.cpp)
target_link_libraries(_engine PRIVATE aero_engine)
install(TARGETS _engine LIBRARY DESTINATION aero)
