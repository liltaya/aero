#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "aero/cut.hpp"

// Shapes are given in cell units with the origin at the lower left corner of the domain,
// so the centre of cell (x, y) is at (x + 0.5, y + 0.5). A cell is solid when its centre
// lies inside the shape. Curved and inclined surfaces therefore become staircases.
namespace aero {

struct Point {
    double x = 0.0;
    double y = 0.0;
};

using Mask = std::vector<std::uint8_t>;

void fill_circle(Mask& mask, int nx, int ny, Point centre, double radius, std::uint8_t body = 1);

// Even-odd fill of a closed polygon. Throws std::invalid_argument for fewer than three
// vertices, a vertex that is not finite or a polygon without area.
void fill_polygon(
    Mask& mask, int nx, int ny, std::span<const Point> vertices, std::uint8_t body = 1
);

std::vector<Point> rectangle(Point centre, double width, double height);

// Outline of a NACA four-digit aerofoil with a closed trailing edge, leading edge at the
// origin and chord along +x. `camber` and `camber_position` are fractions of the chord
// (the first two digits divided by 100 and 10), `thickness` the last two divided by 100.
std::vector<Point> naca4(
    double camber, double camber_position, double thickness, double chord, int points_per_side = 100
);

// Turns the points clockwise by `angle` radians about `pivot`, then moves them by `shift`.
// Clockwise is nose up for a flow in +x, so the angle is the angle of attack.
std::vector<Point> place(std::span<const Point> points, double angle, Point pivot, Point shift);

double polygon_area(std::span<const Point> vertices);

// Cuts for every link that leads from a fluid cell of the mask into a solid cell and
// crosses the surface of the given shape on the way. Pass the result to Solver::set_cuts.
// Links into solid cells of other bodies are left out.
std::vector<Cut> cut_circle(const Mask& mask, int nx, int ny, Point centre, double radius);
std::vector<Cut> cut_polygon(const Mask& mask, int nx, int ny, std::span<const Point> vertices);

}  // namespace aero
