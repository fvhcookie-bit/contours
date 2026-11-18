#include "point.h"

#include <cmath>

namespace contour {

bool nearlyEqual(double a, double b) {
    return std::abs(a - b) <= kCompareTolerance;
}

bool nearlyEqual(Point a, Point b) {
    return nearlyEqual(a.x, b.x) && nearlyEqual(a.z, b.z);
}

}  // namespace contour
