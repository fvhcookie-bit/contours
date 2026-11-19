#include "arc_geom.h"

#include <cmath>

namespace contour {

namespace {

// Половина расстояния между двумя точками.
double halfChord(Point a, Point b) {
    const double dx = b.x - a.x;
    const double dz = b.z - a.z;
    return std::sqrt(dx * dx + dz * dz) / 2.0;
}

constexpr double kPi = 3.14159265358979323846;

}  // namespace

ArcCase arcCase(Point start, Point end, double radius) {
    // Совпадающие точки не задают направление — дуга не определена.
    if (nearlyEqual(start, end)) {
        return ArcCase::Impossible;
    }
    const double half = halfChord(start, end);

    if (radius < half) {
        return ArcCase::Impossible;
    }
    if (nearlyEqual(radius, half)) {
        return ArcCase::One;
    }
    return ArcCase::Two;
}

Point arcCenter(Point start, Point end, double radius, bool centerOnLeft) {
    const double dx = end.x - start.x;
    const double dz = end.z - start.z;
    const double half = halfChord(start, end);
    const double d = half * 2.0;

    // Середина хорды.
    const double midX = start.x + dx / 2.0;
    const double midZ = start.z + dz / 2.0;

    // Высота от середины хорды до центра (0 для полуокружности).
    const double height = std::sqrt(radius * radius - half * half);

    // Единичная нормаль «влево» от направления (dx, dz): (-dz, dx) / d.
    const double nx = -dz / d;
    const double nz = dx / d;

    // Центр слева или справа от хорды.
    const double sign = centerOnLeft ? 1.0 : -1.0;
    return Point{midX + sign * nx * height, midZ + sign * nz * height};
}

double arcSweep(Point start, Point end, Point center) {
    const double sx = start.x - center.x;
    const double sz = start.z - center.z;
    const double ex = end.x - center.x;
    const double ez = end.z - center.z;

    const double a1 = std::atan2(sz, sx);
    const double a2 = std::atan2(ez, ex);

    double sweep = a2 - a1;
    if (sweep < 0.0) {
        sweep += 2.0 * kPi;
    }
    return sweep;
}

}  // namespace contour
