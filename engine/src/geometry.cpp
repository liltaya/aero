#include "aero/geometry.hpp"

#include "aero/lattice.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace aero {

namespace {

void check_grid(const Mask& mask, int nx, int ny) {
    if (nx <= 0 || ny <= 0
        || mask.size() != static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny)) {
        throw std::invalid_argument("the mask does not match the grid");
    }
}

}  // namespace

void fill_circle(Mask& mask, int nx, int ny, Point centre, double radius, std::uint8_t body) {
    check_grid(mask, nx, ny);
    if (!std::isfinite(centre.x) || !std::isfinite(centre.y) || !(radius > 0.0)
        || !std::isfinite(radius)) {
        throw std::invalid_argument("a circle needs a finite centre and a positive radius");
    }
    if (body == 0) throw std::invalid_argument("body 0 is the fluid");
    const int y0 = std::max(0, static_cast<int>(std::floor(centre.y - radius - 1.0)));
    const int y1 = std::min(ny - 1, static_cast<int>(std::ceil(centre.y + radius + 1.0)));
    const int x0 = std::max(0, static_cast<int>(std::floor(centre.x - radius - 1.0)));
    const int x1 = std::min(nx - 1, static_cast<int>(std::ceil(centre.x + radius + 1.0)));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const double dx = x + 0.5 - centre.x;
            const double dy = y + 0.5 - centre.y;
            if (dx * dx + dy * dy <= radius * radius) {
                mask[static_cast<std::size_t>(y) * static_cast<std::size_t>(nx)
                    + static_cast<std::size_t>(x)] = body;
            }
        }
    }
}

double polygon_area(std::span<const Point> vertices) {
    double twice = 0.0;
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        const Point& a = vertices[i];
        const Point& b = vertices[(i + 1) % vertices.size()];
        twice += a.x * b.y - b.x * a.y;
    }
    return 0.5 * twice;
}

void fill_polygon(
    Mask& mask, int nx, int ny, std::span<const Point> vertices, std::uint8_t body
) {
    check_grid(mask, nx, ny);
    if (body == 0) throw std::invalid_argument("body 0 is the fluid");
    if (vertices.size() < 3) throw std::invalid_argument("a polygon needs at least 3 vertices");
    for (const Point& p : vertices) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) {
            throw std::invalid_argument("a polygon vertex is not finite");
        }
    }
    if (!(std::abs(polygon_area(vertices)) > 1e-12)) {
        throw std::invalid_argument("the polygon has no area");
    }

    std::vector<double> crossings;
    for (int y = 0; y < ny; ++y) {
        const double line = y + 0.5;
        crossings.clear();
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            const Point& a = vertices[i];
            const Point& b = vertices[(i + 1) % vertices.size()];
            // Half-open in y, so a vertex on the line is counted for one of its edges.
            if ((a.y <= line) == (b.y <= line)) continue;
            crossings.push_back(a.x + (line - a.y) / (b.y - a.y) * (b.x - a.x));
        }
        std::sort(crossings.begin(), crossings.end());
        for (std::size_t k = 0; k + 1 < crossings.size(); k += 2) {
            const int x0 = std::max(0, static_cast<int>(std::ceil(crossings[k] - 0.5)));
            const int x1 = std::min(nx - 1, static_cast<int>(std::floor(crossings[k + 1] - 0.5)));
            for (int x = x0; x <= x1; ++x) {
                mask[static_cast<std::size_t>(y) * static_cast<std::size_t>(nx)
                    + static_cast<std::size_t>(x)] = body;
            }
        }
    }
}

namespace {

// Calls crossing(px, py, dx, dy) for every link from a fluid cell centre to a solid
// neighbour. It returns the fraction of the link at which the surface is met, or a
// value outside (0, 1] if this shape is not what the link runs into.
template <typename Crossing>
std::vector<Cut> cut_links(const Mask& mask, int nx, int ny, Crossing crossing) {
    check_grid(mask, nx, ny);
    std::vector<Cut> cuts;
    const auto at = [&](int x, int y) {
        return mask[static_cast<std::size_t>(y) * static_cast<std::size_t>(nx)
            + static_cast<std::size_t>(x)];
    };
    for (int y = 0; y < ny; ++y) {
        for (int x = 0; x < nx; ++x) {
            if (at(x, y)) continue;
            for (int d = 1; d < d2q9::q; ++d) {
                const int dx = d2q9::cx[static_cast<std::size_t>(d)];
                const int dy = d2q9::cy[static_cast<std::size_t>(d)];
                const int xs = x + dx;
                const int ys = y + dy;
                if (xs < 0 || xs >= nx || ys < 0 || ys >= ny || !at(xs, ys)) continue;
                const double t = crossing(x + 0.5, y + 0.5, dx, dy);
                if (t > 0.0 && t <= 1.0) cuts.push_back({x, y, d, t});
            }
        }
    }
    return cuts;
}

}  // namespace

std::vector<Cut> cut_circle(const Mask& mask, int nx, int ny, Point centre, double radius) {
    if (!std::isfinite(centre.x) || !std::isfinite(centre.y) || !(radius > 0.0)
        || !std::isfinite(radius)) {
        throw std::invalid_argument("a circle needs a finite centre and a positive radius");
    }
    return cut_links(mask, nx, ny, [&](double px, double py, int dx, int dy) {
        // |P + t D - C|^2 = R^2, first root.
        const double ox = px - centre.x;
        const double oy = py - centre.y;
        const double a = dx * dx + dy * dy;
        const double b = 2.0 * (dx * ox + dy * oy);
        const double c = ox * ox + oy * oy - radius * radius;
        const double discriminant = b * b - 4.0 * a * c;
        if (c <= 0.0 || discriminant < 0.0) return -1.0;
        return (-b - std::sqrt(discriminant)) / (2.0 * a);
    });
}

std::vector<Cut> cut_polygon(const Mask& mask, int nx, int ny, std::span<const Point> vertices) {
    if (vertices.size() < 3) throw std::invalid_argument("a polygon needs at least 3 vertices");
    return cut_links(mask, nx, ny, [&](double px, double py, int dx, int dy) {
        double first = 2.0;
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            const Point& a = vertices[i];
            const Point& b = vertices[(i + 1) % vertices.size()];
            const double ex = b.x - a.x;
            const double ey = b.y - a.y;
            const double denominator = dx * ey - dy * ex;
            if (std::abs(denominator) < 1e-14) continue;  // link parallel to this edge
            const double t = ((a.x - px) * ey - (a.y - py) * ex) / denominator;
            const double s = ((a.x - px) * dy - (a.y - py) * dx) / denominator;
            if (s >= 0.0 && s <= 1.0 && t > 0.0 && t < first) first = t;
        }
        return first;
    });
}

std::vector<Point> rectangle(Point centre, double width, double height) {
    if (!(width > 0.0) || !(height > 0.0)) {
        throw std::invalid_argument("a rectangle needs a positive width and height");
    }
    const double w = 0.5 * width;
    const double h = 0.5 * height;
    return {
        {centre.x - w, centre.y - h}, {centre.x + w, centre.y - h},
        {centre.x + w, centre.y + h}, {centre.x - w, centre.y + h},
    };
}

std::vector<Point> naca4(
    double camber, double camber_position, double thickness, double chord, int points_per_side
) {
    if (!(thickness > 0.0) || thickness > 0.4 || camber < 0.0 || camber > 0.095
        || !(chord > 0.0) || points_per_side < 8
        || (camber > 0.0 && (camber_position < 0.1 || camber_position > 0.9))) {
        throw std::invalid_argument("not a NACA four-digit aerofoil");
    }
    const auto surface = [&](double xi, double sign) {
        // Thickness with the closed trailing edge (last coefficient 0.1036).
        const double half = 5.0 * thickness
            * (0.2969 * std::sqrt(xi) - 0.1260 * xi - 0.3516 * xi * xi
                + 0.2843 * xi * xi * xi - 0.1036 * xi * xi * xi * xi);
        double mean = 0.0;
        double slope = 0.0;
        if (camber > 0.0) {
            const double p = camber_position;
            if (xi < p) {
                mean = camber / (p * p) * (2.0 * p * xi - xi * xi);
                slope = 2.0 * camber / (p * p) * (p - xi);
            } else {
                mean = camber / ((1.0 - p) * (1.0 - p)) * (1.0 - 2.0 * p + 2.0 * p * xi - xi * xi);
                slope = 2.0 * camber / ((1.0 - p) * (1.0 - p)) * (p - xi);
            }
        }
        const double angle = std::atan(slope);
        return Point{
            chord * (xi - sign * half * std::sin(angle)),
            chord * (mean + sign * half * std::cos(angle)),
        };
    };
    // Cosine spacing puts more points on the curved nose. Upper side from the trailing
    // edge to the nose, then the lower side back.
    std::vector<Point> outline;
    const int n = points_per_side;
    for (int k = n; k >= 0; --k) {
        const double xi = 0.5 * (1.0 - std::cos(std::numbers::pi * k / n));
        outline.push_back(surface(xi, 1.0));
    }
    for (int k = 1; k < n; ++k) {
        const double xi = 0.5 * (1.0 - std::cos(std::numbers::pi * k / n));
        outline.push_back(surface(xi, -1.0));
    }
    return outline;
}

std::vector<Point> place(std::span<const Point> points, double angle, Point pivot, Point shift) {
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    std::vector<Point> moved;
    moved.reserve(points.size());
    for (const Point& p : points) {
        const double dx = p.x - pivot.x;
        const double dy = p.y - pivot.y;
        moved.push_back({
            pivot.x + dx * c + dy * s + shift.x,
            pivot.y - dx * s + dy * c + shift.y,
        });
    }
    return moved;
}

}  // namespace aero
