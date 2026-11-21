// Пересечение двух лучей по формулам P1–P4 (D-020, D-021).
#include "intersection.h"

#include "point.h"

#include <algorithm>
#include <cmath>

namespace contour {

IntersectStatus intersectLineLine(Point startA, double angleARad, Point startB, double angleBRad,
                                  std::vector<Point> &out) {
    out.clear();

    // P1–P4: u задаётся как (sin(a), cos(a)), затем параметры s и t
    // находятся правилом Крамера для A + s*uA = B + t*uB.
    // directionOf содержит снап (U9/D-028): осевые направления — точные 0/±1.
    const Point directionA = directionOf(angleARad);
    const Point directionB = directionOf(angleBRad);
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

IntersectStatus intersectLineArc(Point startA, double angleARad, Point center, double radius,
                                 std::vector<Point> &out) {
    out.clear();
    if (radius <= 0.0) {
        return IntersectStatus::None;
    }

    // L1–L5: подстановка луча A + s*u в уравнение окружности с центром C
    // даёт s^2 + 2*b*s + c = 0, где b = w·u, c = |w|^2 - R^2.
    const Point direction = directionOf(angleARad);
    const Point offset{startA.x - center.x, startA.z - center.z};
    const double b = offset.x * direction.x + offset.z * direction.z;
    const double c = offset.x * offset.x + offset.z * offset.z - radius * radius;
    const double discriminant = b * b - c;
    const double toleranceSquared = kCompareTolerance * kCompareTolerance;
    if (discriminant < -toleranceSquared) {
        return IntersectStatus::None;
    }

    const double rootDistance = std::sqrt(std::max(discriminant, 0.0));
    const double root1 = -b - rootDistance;
    const double root2 = -b + rootDistance;
    const auto appendIfOnRay = [&](double root) {
        if (root >= -kCompareTolerance) {
            out.push_back(Point{startA.x + root * direction.x, startA.z + root * direction.z});
        }
    };
    appendIfOnRay(root1);
    appendIfOnRay(root2);

    if (out.empty()) {
        return IntersectStatus::None;
    }
    if (out.size() == 1) {
        return IntersectStatus::One;
    }
    if (nearlyEqual(root1, root2)) {
        out.resize(1);
        return IntersectStatus::One;
    }
    return IntersectStatus::Two;
}

IntersectStatus intersectArcLine(Point center, double radius, Point startA, double angleARad,
                                 std::vector<Point> &out) {
    return intersectLineArc(startA, angleARad, center, radius, out);
}

}  // namespace contour
