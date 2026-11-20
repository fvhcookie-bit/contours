// Пересечение двух лучей по формулам P1–P4 (D-020, D-021).
#include "intersection.h"

#include <cmath>

namespace contour {

IntersectStatus intersectLineLine(Point startA, double angleARad, Point startB, double angleBRad,
                                  std::vector<Point> &out) {
    out.clear();

    // P1–P4: u задаётся как (sin(a), cos(a)), затем параметры s и t
    // находятся правилом Крамера для A + s*uA = B + t*uB.
    const Point directionA{std::sin(angleARad), std::cos(angleARad)};
    const Point directionB{std::sin(angleBRad), std::cos(angleBRad)};
    const double determinant = directionA.x * directionB.z - directionB.x * directionA.z;
    if (nearlyEqual(determinant, 0.0)) {
        return IntersectStatus::Parallel;
    }

    const Point w{startB.x - startA.x, startB.z - startA.z};
    const double parameterA = (w.x * directionB.z - directionB.x * w.z) / determinant;
    const double parameterB = (w.x * directionA.z - directionA.x * w.z) / determinant;

    if (parameterA < -kCompareTolerance || parameterB < -kCompareTolerance) {
        return IntersectStatus::None;
    }

    out.push_back(
        Point{startA.x + parameterA * directionA.x, startA.z + parameterA * directionA.z});
    return IntersectStatus::One;
}

}  // namespace contour
