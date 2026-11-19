// Решатель дуги на единой модели блока (D-020, D-021).
#include "block_arc_solver.h"

#include "arc_geom.h"

#include <cmath>

namespace contour {

namespace {

constexpr double kPi = 3.14159265358979323846;

}  // namespace

BlockSolveResult solveBlockArc(const Block& block,
                               const BlockArcContext& context) {
    BlockSolveResult result;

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
            result.status = BlockSolveStatus::Contradiction;
            return result;
        }
        if (hasRadius && !nearlyEqual(endRadius, block.radius.value)) {
            result.status = BlockSolveStatus::Contradiction;
            return result;
        }
        result.status = BlockSolveStatus::Solved;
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
                result.status = BlockSolveStatus::Contradiction;
                return result;
            }
            result.status = BlockSolveStatus::Solved;
            result.center = center;
            result.end = context.start;
            result.radius = radius;
            return result;
        }

        const ArcCase arcCaseResult =
            arcCase(context.start, end, block.radius.value);
        if (arcCaseResult == ArcCase::Impossible) {
            result.status = BlockSolveStatus::Contradiction;
            return result;
        }
        if (arcCaseResult == ArcCase::One) {
            const Point center = arcCenter(context.start, end,
                                           block.radius.value, true);
            result.status = BlockSolveStatus::Solved;
            result.center = center;
            result.end = end;
            result.radius = block.radius.value;
            return result;
        }

        // Два центра отличаются стороной хорды; варианты P2 не нужны.
        result.status = BlockSolveStatus::Multiple;
        return result;
    }

    // Случай 3: задан центр и угол раскрытия b2.
    if (hasCenter && block.arc.b2.hasValue()) {
        const Point center{block.arc.i.value, block.arc.k.value};
        const double sx = context.start.x - center.x;
        const double sz = context.start.z - center.z;
        const double radius = std::sqrt(sx * sx + sz * sz);

        if (hasRadius && !nearlyEqual(radius, block.radius.value)) {
            result.status = BlockSolveStatus::Contradiction;
            return result;
        }

        const double sign = (block.arc.direction == ArcDirection::Clockwise)
                                ? -1.0
                                : 1.0;
        const double sweep = sign * block.arc.b2.value * kPi / 180.0;
        const double cosSweep = std::cos(sweep);
        const double sinSweep = std::sin(sweep);
        const double endX = center.x + sx * cosSweep - sz * sinSweep;
        const double endZ = center.z + sx * sinSweep + sz * cosSweep;

        result.status = BlockSolveStatus::Solved;
        result.center = center;
        result.end = Point{endX, endZ};
        result.radius = radius;
        return result;
    }

    // Случай 4: центр и радиус известны, но конечная точка ещё нет.
    if (hasCenter && hasRadius) {
        result.status = BlockSolveStatus::Underdetermined;
        return result;
    }

    result.status = BlockSolveStatus::Underdetermined;
    return result;
}

}  // namespace contour
