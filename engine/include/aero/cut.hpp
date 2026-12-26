#pragma once

namespace aero {

// Where the link from a fluid cell to a solid neighbour meets the true surface of a body.
struct Cut {
    int x = 0;              // the fluid cell
    int y = 0;
    int direction = 0;      // 1 to 8: the lattice direction from that cell towards the solid
    double fraction = 0.5;  // distance to the surface along the link, as a share of the link
};

}  // namespace aero
