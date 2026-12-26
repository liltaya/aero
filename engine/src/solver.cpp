#include "aero/solver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <stdexcept>
#include <string>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "aero/lattice.hpp"

namespace aero {

namespace {

using namespace d2q9;

enum CellKind : std::uint8_t { interior = 0, boundary = 1, solid = 2 };
enum Side : int { none = -1, left = 0, right = 1, bottom = 2, top = 3 };

constexpr std::size_t max_cells = 64'000'000;  // about 10 GB, far beyond a workstation run

void require(bool ok, const std::string& message) {
    if (!ok) throw std::invalid_argument(message);
}

void check_edge(const Edge& edge, int length, const std::string& name) {
    const auto n = static_cast<std::size_t>(length);
    require(
        edge.profile_ux.empty() || edge.profile_ux.size() == n,
        name + " edge: profile_ux needs one value per cell along the edge"
    );
    require(
        edge.profile_uy.empty() || edge.profile_uy.size() == n,
        name + " edge: profile_uy needs one value per cell along the edge"
    );
    require(
        edge.profile_ux.empty() == edge.profile_uy.empty(),
        name + " edge: give both velocity profiles or neither"
    );
    const auto subsonic = [](double ux, double uy) {
        return std::isfinite(ux) && std::isfinite(uy)
            && ux * ux + uy * uy < sound_speed_squared;
    };
    require(subsonic(edge.ux, edge.uy), name + " edge: velocity must be below the speed of sound");
    for (std::size_t k = 0; k < edge.profile_ux.size(); ++k) {
        require(
            subsonic(edge.profile_ux[k], edge.profile_uy[k]),
            name + " edge: velocity must be below the speed of sound"
        );
    }
    require(
        std::isfinite(edge.density) && edge.density > 0.0,
        name + " edge: density must be positive"
    );
}

// Index of the cell next to k along an edge of n cells.
int along(int k, int n, bool periodic) {
    if (periodic) return (k + n) % n;
    return std::clamp(k, 0, n - 1);
}

}  // namespace

Solver::Solver(Config config)
    : config_(std::move(config)), nx_(config_.nx), ny_(config_.ny) {
    require(nx_ >= 3 && ny_ >= 3, "the grid needs at least 3 cells in each direction");
    cells_ = static_cast<std::size_t>(nx_) * static_cast<std::size_t>(ny_);
    require(cells_ <= max_cells, "the grid has more than 64 million cells");
    require(
        std::isfinite(config_.viscosity) && config_.viscosity > 0.0,
        "viscosity must be positive"
    );
    require(std::isfinite(config_.magic) && config_.magic > 0.0, "magic must be positive");
    require(
        std::isfinite(config_.force_x) && std::isfinite(config_.force_y),
        "the body force must be finite"
    );
    require(config_.threads >= 0, "threads cannot be negative");
    require(
        (config_.left.kind == EdgeKind::periodic) == (config_.right.kind == EdgeKind::periodic),
        "left and right edges must both be periodic or neither"
    );
    require(
        (config_.bottom.kind == EdgeKind::periodic) == (config_.top.kind == EdgeKind::periodic),
        "bottom and top edges must both be periodic or neither"
    );
    check_edge(config_.left, ny_, "left");
    check_edge(config_.right, ny_, "right");
    check_edge(config_.bottom, nx_, "bottom");
    check_edge(config_.top, nx_, "top");

    // The even moments relax with the viscosity. The odd ones follow from the magic
    // parameter, which fixes where a bounce-back wall sits whatever the viscosity is.
    tau_plus_ = 3.0 * config_.viscosity + 0.5;
    const double tau_minus = config_.magic / (tau_plus_ - 0.5) + 0.5;
    omega_plus_ = 1.0 / tau_plus_;
    omega_minus_ = 1.0 / tau_minus;

    for (auto& f : f_) f.assign(q * cells_, 0.0);
    rho_.assign(cells_, 1.0);
    ux_.assign(cells_, 0.0);
    uy_.assign(cells_, 0.0);
    solid_.assign(cells_, 0);
    kind_.assign(cells_, interior);
    cut_index_.assign(cells_, -1);
    fill_edge_velocities();
    classify();
    initialize();
}

void Solver::fill_edge_velocities() {
    const std::array<const Edge*, 4> edges{
        &config_.left, &config_.right, &config_.bottom, &config_.top
    };
    for (int side = 0; side < 4; ++side) {
        const auto n = static_cast<std::size_t>(side < bottom ? ny_ : nx_);
        const Edge& edge = *edges[static_cast<std::size_t>(side)];
        auto& ux = edge_ux_[static_cast<std::size_t>(side)];
        auto& uy = edge_uy_[static_cast<std::size_t>(side)];
        if (edge.profile_ux.empty()) {
            ux.assign(n, edge.ux);
            uy.assign(n, edge.uy);
        } else {
            ux = edge.profile_ux;
            uy = edge.profile_uy;
        }
        outlet_ux_[static_cast<std::size_t>(side)].assign(n, 0.0);
        outlet_uy_[static_cast<std::size_t>(side)].assign(n, 0.0);
    }
}

void Solver::classify() {
    const bool periodic_x = config_.left.kind == EdgeKind::periodic;
    const bool periodic_y = config_.bottom.kind == EdgeKind::periodic;
    fluid_cells_ = 0;
    for (int y = 0; y < ny_; ++y) {
        for (int x = 0; x < nx_; ++x) {
            const std::size_t c = static_cast<std::size_t>(y) * static_cast<std::size_t>(nx_)
                + static_cast<std::size_t>(x);
            if (solid_[c]) {
                kind_[c] = solid;
                continue;
            }
            ++fluid_cells_;
            bool plain = x > 0 && x < nx_ - 1 && y > 0 && y < ny_ - 1;
            for (int i = 1; i < q && plain; ++i) {
                const int xs = along(x - cx[static_cast<std::size_t>(i)], nx_, periodic_x);
                const int ys = along(y - cy[static_cast<std::size_t>(i)], ny_, periodic_y);
                plain = !solid_[static_cast<std::size_t>(ys) * static_cast<std::size_t>(nx_)
                    + static_cast<std::size_t>(xs)];
            }
            kind_[c] = plain ? interior : boundary;
        }
    }
}

void Solver::set_obstacles(std::span<const std::uint8_t> mask) {
    require(mask.size() == cells_, "the obstacle mask needs one value per cell");
    std::copy(mask.begin(), mask.end(), solid_.begin());
    cut_index_.assign(cells_, -1);
    cut_fraction_.clear();
    cut_links_ = 0;
    classify();
    require(fluid_cells_ > 0, "the obstacles leave no fluid");
    for (std::size_t c = 0; c < cells_; ++c) {
        if (solid_[c]) {
            rho_[c] = 1.0;
            ux_[c] = 0.0;
            uy_[c] = 0.0;
        }
    }
    write_equilibrium();
}

void Solver::set_cuts(std::span<const Cut> cuts) {
    const bool periodic_x = config_.left.kind == EdgeKind::periodic;
    const bool periodic_y = config_.bottom.kind == EdgeKind::periodic;
    std::vector<std::int32_t> index(cells_, -1);
    std::vector<double> fraction;
    std::size_t links = 0;
    for (const Cut& cut : cuts) {
        require(
            cut.x >= 0 && cut.x < nx_ && cut.y >= 0 && cut.y < ny_,
            "a cut names a cell outside the grid"
        );
        require(cut.direction >= 1 && cut.direction < q, "a cut needs a direction from 1 to 8");
        require(
            std::isfinite(cut.fraction) && cut.fraction > 0.0 && cut.fraction <= 1.0,
            "the fraction of a cut must be above 0 and at most 1"
        );
        const auto d = static_cast<std::size_t>(cut.direction);
        int xs = cut.x + cx[d];
        int ys = cut.y + cy[d];
        if (periodic_x) xs = (xs + nx_) % nx_;
        if (periodic_y) ys = (ys + ny_) % ny_;
        const auto c = static_cast<std::size_t>(cut.y) * static_cast<std::size_t>(nx_)
            + static_cast<std::size_t>(cut.x);
        require(
            xs >= 0 && xs < nx_ && ys >= 0 && ys < ny_ && !solid_[c]
                && solid_[static_cast<std::size_t>(ys) * static_cast<std::size_t>(nx_)
                    + static_cast<std::size_t>(xs)],
            "a cut must lead from a fluid cell to a solid one"
        );
        if (index[c] < 0) {
            index[c] = static_cast<std::int32_t>(fraction.size() / 8);
            fraction.insert(fraction.end(), 8, 0.5);
        }
        // Stored under the direction in which the population comes back.
        const auto arriving = static_cast<std::size_t>(opposite[d]);
        double& slot = fraction[static_cast<std::size_t>(index[c]) * 8 + arriving - 1];
        if (slot == 0.5 && cut.fraction != 0.5) ++links;
        slot = cut.fraction;
    }
    cut_index_ = std::move(index);
    cut_fraction_ = std::move(fraction);
    cut_links_ = links;
}

void Solver::set_edge_scale(double scale) {
    require(std::isfinite(scale) && scale >= 0.0, "the edge scale must be zero or positive");
    for (const Edge* e : {&config_.left, &config_.right, &config_.bottom, &config_.top}) {
        const auto fast = [&](double ux, double uy) {
            return scale * scale * (ux * ux + uy * uy) >= sound_speed_squared;
        };
        bool too_fast = fast(e->ux, e->uy);
        for (std::size_t k = 0; k < e->profile_ux.size(); ++k) {
            too_fast = too_fast || fast(e->profile_ux[k], e->profile_uy[k]);
        }
        require(!too_fast, "the scaled edge velocity must be below the speed of sound");
    }
    edge_scale_ = scale;
}

void Solver::initialize(double density, double ux, double uy) {
    require(std::isfinite(density) && density > 0.0, "density must be positive");
    require(
        std::isfinite(ux) && std::isfinite(uy) && ux * ux + uy * uy < sound_speed_squared,
        "the initial velocity must be below the speed of sound"
    );
    for (std::size_t c = 0; c < cells_; ++c) {
        const bool fluid = !solid_[c];
        rho_[c] = fluid ? density : 1.0;
        ux_[c] = fluid ? ux : 0.0;
        uy_[c] = fluid ? uy : 0.0;
    }
    write_equilibrium();
}

void Solver::initialize(
    std::span<const double> density, std::span<const double> ux, std::span<const double> uy
) {
    require(
        density.size() == cells_ && ux.size() == cells_ && uy.size() == cells_,
        "initial fields need one value per cell"
    );
    for (std::size_t c = 0; c < cells_; ++c) {
        if (solid_[c]) continue;
        require(std::isfinite(density[c]) && density[c] > 0.0, "density must be positive");
        require(
            std::isfinite(ux[c]) && std::isfinite(uy[c])
                && ux[c] * ux[c] + uy[c] * uy[c] < sound_speed_squared,
            "the initial velocity must be below the speed of sound"
        );
    }
    for (std::size_t c = 0; c < cells_; ++c) {
        const bool fluid = !solid_[c];
        rho_[c] = fluid ? density[c] : 1.0;
        ux_[c] = fluid ? ux[c] : 0.0;
        uy_[c] = fluid ? uy[c] : 0.0;
    }
    write_equilibrium();
}

void Solver::write_equilibrium() {
    for (std::size_t c = 0; c < cells_; ++c) {
        for (int i = 0; i < q; ++i) {
            const double value = equilibrium(i, rho_[c], ux_[c], uy_[c]);
            f_[0][static_cast<std::size_t>(i) * cells_ + c] = value;
            f_[1][static_cast<std::size_t>(i) * cells_ + c] = value;
        }
    }
    current_ = 0;
    steps_ = 0;
    diverged_ = false;
    force_ = {};
}

std::int64_t Solver::step(std::int64_t steps) {
    const std::array<const Edge*, 4> edges{
        &config_.left, &config_.right, &config_.bottom, &config_.top
    };
    const bool periodic_x = config_.left.kind == EdgeKind::periodic;
    const bool periodic_y = config_.bottom.kind == EdgeKind::periodic;
    const std::size_t n = cells_;
    const auto row = static_cast<std::ptrdiff_t>(nx_);
    const double gx = config_.force_x;
    const double gy = config_.force_y;
    const double wp = omega_plus_;
    const double wm = omega_minus_;
    const double ramp = edge_scale_;
#ifdef _OPENMP
    const int threads = config_.threads > 0 ? config_.threads : omp_get_max_threads();
#endif

    std::int64_t done = 0;
    while (done < steps && !diverged_) {
        const double* a = f_[static_cast<std::size_t>(current_)].data();
        double* b = f_[static_cast<std::size_t>(1 - current_)].data();

        // Velocity on each pressure edge, extrapolated from the two cells next to it.
        for (int side = 0; side < 4; ++side) {
            if (edges[static_cast<std::size_t>(side)]->kind != EdgeKind::pressure) continue;
            const int length = side < bottom ? ny_ : nx_;
            for (int k = 0; k < length; ++k) {
                const int x = side == left ? 0 : side == right ? nx_ - 1 : k;
                const int y = side == bottom ? 0 : side == top ? ny_ - 1 : k;
                const int xi = side == left ? 1 : side == right ? nx_ - 2 : k;
                const int yi = side == bottom ? 1 : side == top ? ny_ - 2 : k;
                const auto c = static_cast<std::size_t>(y * row + x);
                const auto inner = static_cast<std::size_t>(yi * row + xi);
                const double weight_inner = solid_[c] || solid_[inner] ? 0.0 : 0.5;
                outlet_ux_[static_cast<std::size_t>(side)][static_cast<std::size_t>(k)] =
                    ux_[c] + weight_inner * (ux_[c] - ux_[inner]);
                outlet_uy_[static_cast<std::size_t>(side)][static_cast<std::size_t>(k)] =
                    uy_[c] + weight_inner * (uy_[c] - uy_[inner]);
            }
        }

        double fx = 0.0;
        double fy = 0.0;
        int bad = 0;
#pragma omp parallel for schedule(static) reduction(+ : fx, fy) reduction(| : bad) \
    num_threads(threads)
        for (int y = 0; y < ny_; ++y) {
            for (int x = 0; x < nx_; ++x) {
                const auto c = static_cast<std::size_t>(y * row + x);
                const std::uint8_t kind = kind_[c];
                if (kind == solid) continue;

                // Streaming: each direction arrives from the cell it left one step ago.
                double f[q];
                if (kind == interior) {
                    for (int i = 0; i < q; ++i) {
                        const auto ii = static_cast<std::size_t>(i);
                        const auto source = static_cast<std::size_t>(
                            static_cast<std::ptrdiff_t>(c) - cx[ii] - cy[ii] * row
                        );
                        f[i] = a[ii * n + source];
                    }
                } else {
                    for (int i = 0; i < q; ++i) {
                        const auto ii = static_cast<std::size_t>(i);
                        int xs = x - cx[ii];
                        int ys = y - cy[ii];
                        int side_x = none;
                        int side_y = none;
                        if (xs < 0) {
                            if (periodic_x) xs = nx_ - 1; else side_x = left;
                        } else if (xs >= nx_) {
                            if (periodic_x) xs = 0; else side_x = right;
                        }
                        if (ys < 0) {
                            if (periodic_y) ys = ny_ - 1; else side_y = bottom;
                        } else if (ys >= ny_) {
                            if (periodic_y) ys = 0; else side_y = top;
                        }

                        // What left this cell towards the place the direction comes from.
                        const auto back = static_cast<std::size_t>(opposite[ii]);
                        const double out = a[back * n + c];

                        if (side_x == none && side_y == none) {
                            const auto source = static_cast<std::size_t>(ys * row + xs);
                            if (!solid_[source]) {
                                f[i] = a[ii * n + source];
                            } else {
                                // Bounce-back from a body: half-way, or interpolated
                                // where the link has a cut. With the surface nearer than
                                // half a link the returning value is taken between this
                                // cell and the one behind it, otherwise between what left
                                // and what stayed.
                                double returned = out;
                                const std::int32_t cut = cut_index_[c];
                                if (cut >= 0) {
                                    const double share =
                                        cut_fraction_[static_cast<std::size_t>(cut) * 8 + ii - 1];
                                    if (share > 0.5) {
                                        returned = (out + (2.0 * share - 1.0) * a[ii * n + c])
                                            / (2.0 * share);
                                    } else if (share < 0.5) {
                                        int xb = x + cx[ii];
                                        int yb = y + cy[ii];
                                        if (periodic_x) xb = (xb + nx_) % nx_;
                                        if (periodic_y) yb = (yb + ny_) % ny_;
                                        if (xb >= 0 && xb < nx_ && yb >= 0 && yb < ny_) {
                                            const auto behind =
                                                static_cast<std::size_t>(yb * row + xb);
                                            if (!solid_[behind]) {
                                                returned = 2.0 * share * out
                                                    + (1.0 - 2.0 * share) * a[back * n + behind];
                                            }
                                        }
                                    }
                                }
                                // The body receives the momentum of the population that
                                // left and of the one that returns.
                                f[i] = returned;
                                fx += (out + returned) * cx[back];
                                fy += (out + returned) * cy[back];
                            }
                            continue;
                        }

                        // A diagonal that leaves through two edges at a corner. Walls and
                        // velocity edges come before a pressure edge. Between two of them the
                        // corner moves with the part of each edge's velocity that runs along
                        // that edge, which keeps the mass of a box with sliding walls constant.
                        int side = side_x != none ? side_x : side_y;
                        bool corner = false;
                        if (side_x != none && side_y != none) {
                            const bool open_x =
                                edges[static_cast<std::size_t>(side_x)]->kind == EdgeKind::pressure;
                            const bool open_y =
                                edges[static_cast<std::size_t>(side_y)]->kind == EdgeKind::pressure;
                            if (open_x && !open_y) side = side_y;
                            corner = !open_x && !open_y;
                        }
                        const auto s = static_cast<std::size_t>(side);
                        const Edge& edge = *edges[s];
                        if (edge.kind == EdgeKind::pressure) {
                            // Anti-bounce-back: fixes the density half-way to the ghost cell
                            // and leaves the edge free of shear stress.
                            const auto k = static_cast<std::size_t>(side < bottom ? y : x);
                            const double wx = outlet_ux_[s][k];
                            const double wy = outlet_uy_[s][k];
                            const double cu = cx[ii] * wx + cy[ii] * wy;
                            f[i] = -out + 2.0 * weight[ii] * edge.density
                                * (1.0 + 4.5 * cu * cu - 1.5 * (wx * wx + wy * wy));
                        } else {
                            // Bounce-back from a wall that may move. The wall velocity is
                            // taken where the link crosses the edge.
                            double wx = 0.0;
                            double wy = 0.0;
                            if (corner) {
                                wx = edge_ux_[static_cast<std::size_t>(side_y)]
                                    [static_cast<std::size_t>(x)];
                                wy = edge_uy_[static_cast<std::size_t>(side_x)]
                                    [static_cast<std::size_t>(y)];
                            } else {
                                const bool vertical = side < bottom;
                                const int k0 = vertical ? y : x;
                                const int k1 = vertical
                                    ? along(y - cy[ii], ny_, periodic_y)
                                    : along(x - cx[ii], nx_, periodic_x);
                                wx = 0.5 * (edge_ux_[s][static_cast<std::size_t>(k0)]
                                    + edge_ux_[s][static_cast<std::size_t>(k1)]);
                                wy = 0.5 * (edge_uy_[s][static_cast<std::size_t>(k0)]
                                    + edge_uy_[s][static_cast<std::size_t>(k1)]);
                            }
                            f[i] = out
                                + 6.0 * weight[ii] * rho_[c] * (cx[ii] * wx + cy[ii] * wy) * ramp;
                        }
                    }
                }

                // Moments. Half of the body force belongs to the velocity (Guo et al. 2002).
                const double rho = f[0] + f[1] + f[2] + f[3] + f[4] + f[5] + f[6] + f[7] + f[8];
                const double ux = (f[1] - f[3] + f[5] - f[6] - f[7] + f[8] + 0.5 * gx) / rho;
                const double uy = (f[2] - f[4] + f[5] + f[6] - f[7] - f[8] + 0.5 * gy) / rho;
                const double uu = ux * ux + uy * uy;
                if (!(uu < sound_speed_squared) || !(rho > 0.0)) bad |= 1;
                rho_[c] = rho;
                ux_[c] = ux;
                uy_[c] = uy;

                // Collision with two relaxation rates: one for the part of each pair of
                // opposite directions that is even in the velocity, one for the odd part.
                double eq[q];
                double src[q];
                const double ug = ux * gx + uy * gy;
                for (int i = 0; i < q; ++i) {
                    const auto ii = static_cast<std::size_t>(i);
                    const double cu = cx[ii] * ux + cy[ii] * uy;
                    const double cg = cx[ii] * gx + cy[ii] * gy;
                    eq[i] = weight[ii] * rho * (1.0 + 3.0 * cu + 4.5 * cu * cu - 1.5 * uu);
                    src[i] = weight[ii] * (3.0 * (cg - ug) + 9.0 * cu * cg);
                }
                b[c] = f[0] - wp * (f[0] - eq[0]) + (1.0 - 0.5 * wp) * src[0];
                for (const int i : {1, 2, 5, 6}) {
                    const int j = opposite[static_cast<std::size_t>(i)];
                    const double even = 0.5 * (f[i] + f[j]) - 0.5 * (eq[i] + eq[j]);
                    const double odd = 0.5 * (f[i] - f[j]) - 0.5 * (eq[i] - eq[j]);
                    const double even_source = (1.0 - 0.5 * wp) * 0.5 * (src[i] + src[j]);
                    const double odd_source = (1.0 - 0.5 * wm) * 0.5 * (src[i] - src[j]);
                    b[static_cast<std::size_t>(i) * n + c] =
                        f[i] - wp * even - wm * odd + even_source + odd_source;
                    b[static_cast<std::size_t>(j) * n + c] =
                        f[j] - wp * even + wm * odd + even_source - odd_source;
                }
            }
        }

        current_ = 1 - current_;
        force_ = {fx, fy};
        ++steps_;
        ++done;
        if (bad) diverged_ = true;
    }
    return done;
}

std::vector<double> Solver::vorticity() const {
    const bool periodic_x = config_.left.kind == EdgeKind::periodic;
    const bool periodic_y = config_.bottom.kind == EdgeKind::periodic;
    std::vector<double> curl(cells_, 0.0);
    const auto cell = [&](int x, int y) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(nx_)
            + static_cast<std::size_t>(x);
    };
    // Derivative of `field` along one axis from the fluid neighbours that exist.
    const auto slope = [&](const std::vector<double>& field, int x, int y, bool along_x) {
        const int n = along_x ? nx_ : ny_;
        const bool periodic = along_x ? periodic_x : periodic_y;
        const int k = along_x ? x : y;
        double value[2];
        bool usable[2];
        for (int d = 0; d < 2; ++d) {
            int kk = k + (d == 0 ? -1 : 1);
            if (periodic) kk = (kk + n) % n;
            usable[d] = kk >= 0 && kk < n;
            const std::size_t other = usable[d] ? (along_x ? cell(kk, y) : cell(x, kk)) : 0;
            usable[d] = usable[d] && !solid_[other];
            value[d] = usable[d] ? field[other] : field[cell(x, y)];
        }
        const double span = static_cast<double>(usable[0]) + static_cast<double>(usable[1]);
        return span > 0.0 ? (value[1] - value[0]) / span : 0.0;
    };
    for (int y = 0; y < ny_; ++y) {
        for (int x = 0; x < nx_; ++x) {
            if (solid_[cell(x, y)]) continue;
            curl[cell(x, y)] = slope(uy_, x, y, true) - slope(ux_, x, y, false);
        }
    }
    return curl;
}

double Solver::mass() const {
    double total = 0.0;
    for (std::size_t c = 0; c < cells_; ++c) {
        if (!solid_[c]) total += rho_[c];
    }
    return total;
}

double Solver::max_speed() const {
    double largest = 0.0;
    for (std::size_t c = 0; c < cells_; ++c) {
        if (!solid_[c]) largest = std::max(largest, ux_[c] * ux_[c] + uy_[c] * uy_[c]);
    }
    return std::sqrt(largest);
}

}  // namespace aero
