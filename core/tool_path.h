#pragma once

#include "output.h"

#include <cstddef>
#include <vector>

namespace contour {

// Builds the centre path of a round-nose tool and then moves it to the
// requested tool tip.  failedSource receives the source id of the first
// element whose offset cannot be represented unambiguously.
bool toolPath(const std::vector<ProfilePart> &stock, double radius, bool left, int tip,
              std::vector<ProfilePart> &out, std::size_t &failedSource);

}  // namespace contour
