"""The Python module passes fields, shapes and errors through unchanged."""

import numpy as np
import pytest

import aero


def channel(nx=16, ny=12, viscosity=0.1):
    c = aero.Config()
    c.nx, c.ny, c.viscosity = nx, ny, viscosity
    c.bottom.kind = c.top.kind = aero.EdgeKind.wall
    return c


def test_fields_are_indexed_row_then_column():
    c = channel()
    c.top.ux = 0.05
    s = aero.Solver(c)
    assert s.step(4000) == 4000
    u = s.velocity_x()
    assert u.shape == (12, 16)
    # Fastest next to the moving wall, which is the last row.
    assert u[-1, 3] > u[0, 3] > 0
    np.testing.assert_allclose(u[:, 3], 0.05 * (np.arange(12) + 0.5) / 12, atol=1e-6)


def test_fields_are_copies():
    s = aero.Solver(channel())
    rho = s.density()
    rho[:] = 5.0
    assert s.density().max() == pytest.approx(1.0)


def test_engine_errors_arrive_as_value_errors():
    c = channel()
    c.viscosity = -1.0
    with pytest.raises(ValueError, match="viscosity"):
        aero.Solver(c)
    s = aero.Solver(channel())
    with pytest.raises(ValueError, match="shape"):
        s.set_obstacles(np.zeros((16, 12), np.uint8))  # transposed
    with pytest.raises(ValueError, match="at least 3"):
        aero.fill_polygon(np.zeros((8, 8), np.uint8), np.array([[0.0, 0.0], [1.0, 1.0]]))


def test_mask_from_python_gives_a_force_on_the_body():
    c = channel(48, 24)
    c.force_x = 1e-5
    s = aero.Solver(c)
    mask = aero.fill_circle(np.zeros((24, 48), np.uint8), 12, 12, 4)
    assert mask.dtype == np.uint8 and 40 < mask.sum() < 60
    s.set_obstacles(mask)
    s.step(3000)
    fx, fy = s.force
    assert fx > 0 and abs(fy) < 1e-9 * fx
    assert s.fluid_cells == 48 * 24 - int(mask.sum())
    assert (s.velocity_x()[mask > 0] == 0).all()


def test_aerofoil_outline_can_be_placed_and_filled():
    outline = aero.naca4(0.02, 0.4, 0.12, 60.0)
    turned = aero.place(outline, np.radians(8.0), 15.0, 0.0, 20.0, 30.0)
    mask = aero.fill_polygon(np.zeros((60, 120), np.uint8), turned)
    assert mask.sum() == pytest.approx(abs(aero.polygon_area(outline)), rel=0.03)
    # Nose up: the leading edge is higher than the trailing edge.
    columns = np.flatnonzero(mask.any(axis=0))
    rows_at = lambda x: np.flatnonzero(mask[:, x]).mean()  # noqa: E731
    assert rows_at(columns[1]) > rows_at(columns[-2])


def test_scaling_and_warnings():
    s = aero.scale(0.1, 0.15, 1.5e-5, 1.2, 100.0, 0.05)
    assert s.reynolds == pytest.approx(1000.0)
    assert s.relaxation_time == pytest.approx(0.515)
    assert aero.check(s) == []
    codes = [code for code, _ in aero.check(aero.scale(1.0, 1.0, 1e-5, 1.0, 100.0, 0.2))]
    assert {"compressibility", "under-resolved", "no-turbulence-model"} <= set(codes)


def test_cuts_pass_through_python():
    mask = aero.fill_circle(np.zeros((24, 48), np.uint8), 12.3, 11.6, 4.2)
    cuts = aero.cut_circle(mask, 12.3, 11.6, 4.2)
    x, y, direction, fraction = cuts[0]
    assert mask[y, x] == 0 and 1 <= direction <= 8 and 0 < fraction <= 1
    s = aero.Solver(channel(48, 24))
    s.set_obstacles(mask)
    s.set_cuts(cuts)
    assert s.cut_links == sum(1 for c in cuts if c[3] != 0.5) > 30
    with pytest.raises(ValueError, match="fluid cell to a solid one"):
        s.set_cuts([(2, 2, 1, 0.3)])
    box = aero.rectangle(30.2, 12.4, 6.0, 5.0)
    both = aero.fill_polygon(mask, box)
    assert len(aero.cut_polygon(both, box)) > 20
