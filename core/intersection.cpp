// Пересечение двух лучей по формулам P1–P4 (D-020, D-021).
#include "intersection.h"

#include <algorithm>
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

IntersectStatus intersectLineArc(Point startA, double angleARad, Point center, double radius,
                                 std::vector<Point> &out) {
    out.clear();
    if (radius <= 0.0) {
        return IntersectStatus::None;
    }

    // L1–L5: подстановка луча A + s*u в уравнение окружности с центром C
    // даёт s^2 + 2*b*s + c = 0, где b = w·u, c = |w|^2 - R^2.
    const Point direction{std::sin(angleARad), std::cos(angleARad)};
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

IntersectStatus intersectLineCircle(Point startA, double angleARad, Point center, double radius,
                                    std::vector<Point> &out) {
    out.clear();
    if (radius <= 0.0) {
        return IntersectStatus::None;
    }

    // L1–L5: та же подстановка, что в intersectLineArc, но параметр вдоль
    // прямой любого знака — у прямой нет начала.
    const Point direction{std::sin(angleARad), std::cos(angleARad)};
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
    out.push_back(Point{startA.x + root1 * direction.x, startA.z + root1 * direction.z});
    out.push_back(Point{startA.x + root2 * direction.x, startA.z + root2 * direction.z});
    if (nearlyEqual(root1, root2)) {
        out.resize(1);
    }
    return out.size() == 1 ? IntersectStatus::One : IntersectStatus::Two;
}

IntersectStatus intersectCircleCircle(Point centerA, double radiusA, Point centerB, double radiusB,
                                      std::vector<Point> &out) {
    out.clear();
    if (radiusA <= 0.0 || radiusB <= 0.0) {
        return IntersectStatus::None;
    }
    const Point delta{centerB.x - centerA.x, centerB.z - centerA.z};
    const double distance = std::hypot(delta.x, delta.z);
    // Совпадающие окружности — общие точки составляют всю окружность (K7):
    // уникального пересечения нет.
    if (nearlyEqual(distance, 0.0)) {
        return nearlyEqual(radiusA, radiusB) ? IntersectStatus::Parallel : IntersectStatus::None;
    }

    // O1: классификация по расстоянию между центрами.
    const double sum = radiusA + radiusB;
    const double difference = std::abs(radiusA - radiusB);
    if (distance > sum + kCompareTolerance || distance < difference - kCompareTolerance) {
        return IntersectStatus::None;
    }
    // O2: абсцисса общей хорды вдоль оси центров; O3: полухорда.
    const double along =
        (distance * distance - radiusB * radiusB + radiusA * radiusA) / (2.0 * distance);
    const double halfChordSquared = radiusA * radiusA - along * along;
    if (halfChordSquared < -kCompareTolerance * kCompareTolerance) {
        return IntersectStatus::None;
    }
    const double halfChord = std::sqrt(std::max(halfChordSquared, 0.0));
    const bool tangent =
        nearlyEqual(distance, sum) || nearlyEqual(distance, difference) || halfChord <= 0.0;

    // O4: точки относительно оси центров; влево от A→B — поворот на +90°.
    const Point axis{delta.x / distance, delta.z / distance};
    const Point left{axis.z, -axis.x};
    const Point foot{centerA.x + along * axis.x, centerA.z + along * axis.z};
    out.push_back(Point{foot.x + halfChord * left.x, foot.z + halfChord * left.z});
    if (!tangent) {
        out.push_back(Point{foot.x - halfChord * left.x, foot.z - halfChord * left.z});
        if (nearlyEqual(out.front(), out.back())) {
            out.resize(1);
        }
    }
    return out.size() == 1 ? IntersectStatus::One : IntersectStatus::Two;
}

}  // namespace contour
