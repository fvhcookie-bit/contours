// Решатель дуги на единой модели блока (D-020, D-021).
#include "arc_solver.h"

#include <cmath>

namespace contour {

namespace {

constexpr double kPi = 3.14159265358979323846;

enum class ArcCase {
    Impossible,
    One,
    Two,
};

double halfChord(Point start, Point end) {
    const double dx = end.x - start.x;
    const double dz = end.z - start.z;
    return std::sqrt(dx * dx + dz * dz) / 2.0;
}

ArcCase arcCase(Point start, Point end, double radius) {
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
    const double distance = half * 2.0;
    const double midX = start.x + dx / 2.0;
    const double midZ = start.z + dz / 2.0;
    const double height = std::sqrt(radius * radius - half * half);
    const double nx = -dz / distance;
    const double nz = dx / distance;
    const double sign = centerOnLeft ? 1.0 : -1.0;
    return Point{midX + sign * nx * height, midZ + sign * nz * height};
}

}  // namespace

SolveResult solveArc(const Element &block, const ArcContext &context) {
    SolveResult result;

    const bool hasX = block.x.hasValue();
    const bool hasZ = block.z.hasValue();
    const bool hasRadius = block.radius.hasValue();
    const bool hasI = block.arc.i.hasValue();
    const bool hasK = block.arc.k.hasValue();
    const bool hasEnd = hasX && hasZ;
    const bool hasCenter = hasI && hasK;

    // Случай 1: заданы конечная точка и центр.
    if (hasEnd && hasCenter) {
        const Point center{block.arc.i.value, block.arc.k.value};
        const double dx = block.x.value - center.x;
        const double dz = block.z.value - center.z;
        const double endRadius = std::sqrt(dx * dx + dz * dz);
        const double sx = context.start.x - center.x;
        const double sz = context.start.z - center.z;
        const double startRadius = std::sqrt(sx * sx + sz * sz);
        if (!nearlyEqual(endRadius, startRadius)) {
            result.status = SolveStatus::Contradiction;
            return result;
        }
        if (hasRadius && !nearlyEqual(endRadius, block.radius.value)) {
            result.status = SolveStatus::Contradiction;
            return result;
        }
        result.status = SolveStatus::Solved;
        result.center = center;
        result.end = Point{block.x.value, block.z.value};
        result.radius = endRadius;
        return result;
    }

    // Случай 2: заданы конечная точка и радиус.
    if (hasEnd && hasRadius) {
        const Point end{block.x.value, block.z.value};

        // Полный круг требует совпадения P2 с P1 и заданного центра.
        if (nearlyEqual(end, context.start) && hasCenter) {
            const Point center{block.arc.i.value, block.arc.k.value};
            const double dx = context.start.x - center.x;
            const double dz = context.start.z - center.z;
            const double radius = std::sqrt(dx * dx + dz * dz);
            if (!nearlyEqual(radius, block.radius.value)) {
                result.status = SolveStatus::Contradiction;
                return result;
            }
            result.status = SolveStatus::Solved;
            result.center = center;
            result.end = context.start;
            result.radius = radius;
            return result;
        }

        const ArcCase arcCaseResult = arcCase(context.start, end, block.radius.value);
        if (arcCaseResult == ArcCase::Impossible) {
            result.status = SolveStatus::Contradiction;
            return result;
        }
        if (arcCaseResult == ArcCase::One) {
            const Point center = arcCenter(context.start, end, block.radius.value, true);
            if ((hasI && !nearlyEqual(center.x, block.arc.i.value)) ||
                (hasK && !nearlyEqual(center.z, block.arc.k.value))) {
                result.status = SolveStatus::Contradiction;
                return result;
            }
            result.status = SolveStatus::Solved;
            result.center = center;
            result.end = end;
            result.radius = block.radius.value;
            return result;
        }

        // Центры выдаются отдельно: старые решения alternatives остаются точками конца.
        result.status = SolveStatus::Multiple;
        const Point first = arcCenter(context.start, end, block.radius.value, true);
        const Point second = arcCenter(context.start, end, block.radius.value, false);
        for (const Point center : {first, second}) {
            if ((hasI && !nearlyEqual(center.x, block.arc.i.value)) ||
                (hasK && !nearlyEqual(center.z, block.arc.k.value))) {
                continue;
            }
            result.centerSolutions.push_back(center);
        }
        if (result.centerSolutions.size() == 1) {
            result.status = SolveStatus::Solved;
            result.center = result.centerSolutions.front();
            result.end = end;
            result.radius = block.radius.value;
            result.centerSolutions.clear();
        } else if (result.centerSolutions.empty()) {
            result.status = SolveStatus::Contradiction;
        }
        return result;
    }

    // Случай 3: задан центр и угол раскрытия b2.
    if (hasCenter && block.arc.b2.hasValue()) {
        const Point center{block.arc.i.value, block.arc.k.value};
        const double sx = context.start.x - center.x;
        const double sz = context.start.z - center.z;
        const double radius = std::sqrt(sx * sx + sz * sz);

        if (hasRadius && !nearlyEqual(radius, block.radius.value)) {
            result.status = SolveStatus::Contradiction;
            return result;
        }

        const double sign = (block.arc.direction == ArcDirection::Clockwise) ? 1.0 : -1.0;
        const double sweep = sign * block.arc.b2.value * kPi / 180.0;
        const double cosSweep = std::cos(sweep);
        const double sinSweep = std::sin(sweep);
        const double endX = center.x + sx * cosSweep - sz * sinSweep;
        const double endZ = center.z + sx * sinSweep + sz * cosSweep;

        if ((hasX && !nearlyEqual(endX, block.x.value)) ||
            (hasZ && !nearlyEqual(endZ, block.z.value))) {
            result.status = SolveStatus::Contradiction;
            return result;
        }

        result.status = SolveStatus::Solved;
        result.center = center;
        result.end = Point{endX, endZ};
        result.radius = radius;
        return result;
    }

    // C3: пересечение окружности с прямой X=const или Z=const.
    if (hasCenter && hasX != hasZ) {
        const Point center{block.arc.i.value, block.arc.k.value};
        const double radius = std::hypot(context.start.x - center.x, context.start.z - center.z);
        const double delta = std::abs(hasX ? block.x.value - center.x : block.z.value - center.z);
        if (radius <= 0 || (hasRadius && !nearlyEqual(radius, block.radius.value)) ||
            delta > radius + kStorageTolerance) {
            result.status = SolveStatus::Contradiction;
            return result;
        }
        const Point base = hasX ? Point{block.x.value, center.z} : Point{center.x, block.z.value};
        result.center = center;
        result.radius = radius;
        if (delta >= radius) {
            result.end = base;
            result.status = SolveStatus::Solved;
            return result;
        }
        const double offset = std::sqrt((radius - delta) * (radius + delta));
        for (const double sign : {-1.0, 1.0})
            result.solutions.push_back(hasX ? Point{base.x, base.z + sign * offset}
                                            : Point{base.x + sign * offset, base.z});
        result.status = SolveStatus::Multiple;
        return result;
    }

    // Случай 4: центр и радиус известны, но конечная точка ещё нет.
    if (hasCenter && hasRadius) {
        result.status = SolveStatus::Underdetermined;
        return result;
    }

    result.status = SolveStatus::Underdetermined;
    return result;
}

}  // namespace contour
