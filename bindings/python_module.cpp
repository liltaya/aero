// Python view of the engine. Fields are returned as copies shaped (ny, nx), so
// field[y, x] is cell (x, y) and row 0 is the bottom of the domain.
#include <pybind11/numpy.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <cstdint>
#include <span>
#include <stdexcept>
#include <tuple>
#include <vector>

#include "aero/geometry.hpp"
#include "aero/scaling.hpp"
#include "aero/solver.hpp"

namespace py = pybind11;
using namespace aero;

namespace {

using Array = py::array_t<double, py::array::c_style | py::array::forcecast>;
using MaskArray = py::array_t<std::uint8_t, py::array::c_style | py::array::forcecast>;

template <typename T>
py::array_t<T> grid(std::span<const T> values, int nx, int ny) {
    py::array_t<T> out({static_cast<py::ssize_t>(ny), static_cast<py::ssize_t>(nx)});
    std::copy(values.begin(), values.end(), out.mutable_data());
    return out;
}

template <typename A>
auto cells(const A& array, const Solver& solver, const char* name) {
    if (array.ndim() != 2 || array.shape(0) != solver.ny() || array.shape(1) != solver.nx()) {
        throw std::invalid_argument(std::string(name) + " must have the shape (ny, nx)");
    }
    return std::span(array.data(), static_cast<std::size_t>(array.size()));
}

Mask to_mask(const MaskArray& array) {
    if (array.ndim() != 2) throw std::invalid_argument("the mask must have the shape (ny, nx)");
    return Mask(array.data(), array.data() + array.size());
}

std::vector<Point> to_points(const Array& array) {
    if (array.ndim() != 2 || array.shape(1) != 2) {
        throw std::invalid_argument("points must have the shape (n, 2)");
    }
    std::vector<Point> points(static_cast<std::size_t>(array.shape(0)));
    for (std::size_t k = 0; k < points.size(); ++k) {
        points[k] = {array.at(k, 0), array.at(k, 1)};
    }
    return points;
}

py::array_t<double> from_points(const std::vector<Point>& points) {
    py::array_t<double> out({static_cast<py::ssize_t>(points.size()), py::ssize_t{2}});
    auto view = out.mutable_unchecked<2>();
    for (std::size_t k = 0; k < points.size(); ++k) {
        view(static_cast<py::ssize_t>(k), 0) = points[k].x;
        view(static_cast<py::ssize_t>(k), 1) = points[k].y;
    }
    return out;
}

}  // namespace

PYBIND11_MODULE(_engine, m) {
    m.doc() = "AERO flow solver: two-dimensional lattice Boltzmann engine";

    py::enum_<EdgeKind>(m, "EdgeKind")
        .value("periodic", EdgeKind::periodic)
        .value("wall", EdgeKind::wall)
        .value("velocity", EdgeKind::velocity)
        .value("pressure", EdgeKind::pressure);

    py::class_<Edge>(m, "Edge")
        .def(py::init<>())
        .def_readwrite("kind", &Edge::kind)
        .def_readwrite("ux", &Edge::ux)
        .def_readwrite("uy", &Edge::uy)
        .def_readwrite("profile_ux", &Edge::profile_ux)
        .def_readwrite("profile_uy", &Edge::profile_uy)
        .def_readwrite("density", &Edge::density);

    py::class_<Config>(m, "Config")
        .def(py::init<>())
        .def_readwrite("nx", &Config::nx)
        .def_readwrite("ny", &Config::ny)
        .def_readwrite("viscosity", &Config::viscosity)
        .def_readwrite("magic", &Config::magic)
        .def_readwrite("force_x", &Config::force_x)
        .def_readwrite("force_y", &Config::force_y)
        .def_readwrite("left", &Config::left)
        .def_readwrite("right", &Config::right)
        .def_readwrite("bottom", &Config::bottom)
        .def_readwrite("top", &Config::top)
        .def_readwrite("threads", &Config::threads);

    py::class_<Solver>(m, "Solver")
        .def(py::init<Config>())
        .def("set_obstacles", [](Solver& s, const MaskArray& mask) {
            s.set_obstacles(cells(mask, s, "the mask"));
        })
        .def("set_cuts", [](Solver& s, const std::vector<std::tuple<int, int, int, double>>& cuts) {
            std::vector<Cut> list;
            list.reserve(cuts.size());
            for (const auto& [x, y, direction, fraction] : cuts) {
                list.push_back({x, y, direction, fraction});
            }
            s.set_cuts(list);
        })
        .def_property_readonly("cut_links", &Solver::cut_links)
        .def("initialize", [](Solver& s, double density, double ux, double uy) {
            s.initialize(density, ux, uy);
        }, py::arg("density") = 1.0, py::arg("ux") = 0.0, py::arg("uy") = 0.0)
        .def("initialize_fields", [](Solver& s, const Array& rho, const Array& ux, const Array& uy) {
            s.initialize(cells(rho, s, "density"), cells(ux, s, "ux"), cells(uy, s, "uy"));
        })
        .def("step", [](Solver& s, std::int64_t steps) {
            py::gil_scoped_release release;
            return s.step(steps);
        }, py::arg("steps") = 1)
        .def_property("edge_scale", &Solver::edge_scale, &Solver::set_edge_scale)
        .def_property_readonly("nx", &Solver::nx)
        .def_property_readonly("ny", &Solver::ny)
        .def_property_readonly("steps", &Solver::steps)
        .def_property_readonly("diverged", &Solver::diverged)
        .def_property_readonly("relaxation_time", &Solver::relaxation_time)
        .def_property_readonly("fluid_cells", &Solver::fluid_cells)
        .def_property_readonly("force", [](const Solver& s) {
            return py::make_tuple(s.force().x, s.force().y);
        })
        .def("density", [](const Solver& s) { return grid<double>(s.density(), s.nx(), s.ny()); })
        .def("velocity_x", [](const Solver& s) { return grid<double>(s.velocity_x(), s.nx(), s.ny()); })
        .def("velocity_y", [](const Solver& s) { return grid<double>(s.velocity_y(), s.nx(), s.ny()); })
        .def("vorticity", [](const Solver& s) { return grid<double>(s.vorticity(), s.nx(), s.ny()); })
        .def("obstacles", [](const Solver& s) { return grid<std::uint8_t>(s.obstacles(), s.nx(), s.ny()); })
        .def("mass", &Solver::mass)
        .def("max_speed", &Solver::max_speed);

    m.def("fill_circle", [](MaskArray mask, double x, double y, double radius, int body) {
        Mask cells_ = to_mask(mask);
        fill_circle(cells_, static_cast<int>(mask.shape(1)), static_cast<int>(mask.shape(0)),
                    {x, y}, radius, static_cast<std::uint8_t>(body));
        return grid<std::uint8_t>(cells_, static_cast<int>(mask.shape(1)), static_cast<int>(mask.shape(0)));
    }, py::arg("mask"), py::arg("x"), py::arg("y"), py::arg("radius"), py::arg("body") = 1);
    m.def("fill_polygon", [](MaskArray mask, const Array& points, int body) {
        Mask cells_ = to_mask(mask);
        const auto vertices = to_points(points);
        fill_polygon(cells_, static_cast<int>(mask.shape(1)), static_cast<int>(mask.shape(0)),
                     vertices, static_cast<std::uint8_t>(body));
        return grid<std::uint8_t>(cells_, static_cast<int>(mask.shape(1)), static_cast<int>(mask.shape(0)));
    }, py::arg("mask"), py::arg("points"), py::arg("body") = 1);
    const auto tuples = [](const std::vector<Cut>& cuts) {
        py::list out;
        for (const Cut& c : cuts) out.append(py::make_tuple(c.x, c.y, c.direction, c.fraction));
        return out;
    };
    m.def("cut_circle", [tuples](const MaskArray& mask, double x, double y, double radius) {
        return tuples(cut_circle(to_mask(mask), static_cast<int>(mask.shape(1)),
                                 static_cast<int>(mask.shape(0)), {x, y}, radius));
    });
    m.def("cut_polygon", [tuples](const MaskArray& mask, const Array& points) {
        const auto vertices = to_points(points);
        return tuples(cut_polygon(to_mask(mask), static_cast<int>(mask.shape(1)),
                                  static_cast<int>(mask.shape(0)), vertices));
    });
    m.def("rectangle", [](double x, double y, double width, double height) {
        return from_points(rectangle({x, y}, width, height));
    });
    m.def("naca4", [](double camber, double position, double thickness, double chord, int points) {
        return from_points(naca4(camber, position, thickness, chord, points));
    }, py::arg("camber"), py::arg("camber_position"), py::arg("thickness"), py::arg("chord"),
       py::arg("points_per_side") = 100);
    m.def("place", [](const Array& points, double angle, double px, double py_, double sx, double sy) {
        const auto vertices = to_points(points);
        return from_points(place(vertices, angle, {px, py_}, {sx, sy}));
    });
    m.def("polygon_area", [](const Array& points) {
        const auto vertices = to_points(points);
        return polygon_area(vertices);
    });

    py::class_<Scales>(m, "Scales")
        .def_readonly("cell", &Scales::cell)
        .def_readonly("step", &Scales::step)
        .def_readonly("velocity_lb", &Scales::velocity_lb)
        .def_readonly("viscosity_lb", &Scales::viscosity_lb)
        .def_readonly("relaxation_time", &Scales::relaxation_time)
        .def_readonly("reynolds", &Scales::reynolds)
        .def_readonly("mach", &Scales::mach)
        .def_readonly("cell_reynolds", &Scales::cell_reynolds);
    m.def("scale", [](double length, double velocity, double viscosity, double density,
                      double cells_per_length, double velocity_lb) {
        return scale({length, velocity, viscosity, density}, cells_per_length, velocity_lb);
    });
    m.def("check", [](const Scales& s) {
        py::list out;
        for (const Warning& w : check(s)) out.append(py::make_tuple(w.code, w.text));
        return out;
    });
}
