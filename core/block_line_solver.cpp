// Решатель линии на единой модели блока (D-020, D-021).
#include "block_line_solver.h"

#include <cmath>

namespace contour {

namespace {

constexpr double kPi = 3.14159265358979323846;

double toRadians(double degrees) {
    return degrees * kPi / 180.0;
}

bool lineAngle(const Block& block, const BlockLineContext& context,
               double& out) {
    if (block.line.a1.hasValue()) {
        out = toRadians(block.line.a1.value);
        return true;
    }
    if (block.line.a2.hasValue()) {
        out = context.previousAngle + toRadians(block.line.a2.value);
        return true;
    }
    return false;
}

bool contradictsEndpoint(const Block& block, const BlockLineContext& context) {
    if (!block.line.length.hasValue()) {
        return false;
    }

    double angleRad = 0.0;
    if (!lineAngle(block, context, angleRad)) {
        return false;
    }

    if (block.x.hasValue() || block.z.hasValue()) {
        const double dx = block.line.length.value * std::sin(angleRad);
        const double dz = block.line.length.value * std::cos(angleRad);
        const double endX = context.start.x + dx;
        const double endZ = context.start.z + dz;
        if (block.x.hasValue() && !nearlyEqual(endX, block.x.value)) {
            return true;
        }
        if (block.z.hasValue() && !nearlyEqual(endZ, block.z.value)) {
            return true;
        }
    }
    return false;
}

}  // namespace

BlockSolveResult solveBlockLine(const Block& block,
                                const BlockLineContext& context) {
    BlockSolveResult result;

    const bool hasX = block.x.hasValue();
    const bool hasZ = block.z.hasValue();
    const bool hasLength = block.line.length.hasValue();
    const bool hasA1 = block.line.a1.hasValue();
    const bool hasA2 = block.line.a2.hasValue();
    const bool hasAngle = hasA1 || hasA2;

    // D-024 запрещает задавать оба угла одновременно.
    if (hasA1 && hasA2) {
        result.status = BlockSolveStatus::Contradiction;
        return result;
    }

    // Противоречие проверяется первым: длина и угол не сходятся с P2.
    if (contradictsEndpoint(block, context)) {
        result.status = BlockSolveStatus::Contradiction;
        return result;
    }

    // Задана конечная точка — решено сразу.
    if (hasX && hasZ) {
        result.status = BlockSolveStatus::Solved;
        result.end = Point{block.x.value, block.z.value};
        return result;
    }

    // Заданы длина и угол — конечная точка вычисляется однозначно.
    if (hasLength && hasAngle) {
        double angleRad = 0.0;
        lineAngle(block, context, angleRad);
        const double dx = block.line.length.value * std::sin(angleRad);
        const double dz = block.line.length.value * std::cos(angleRad);
        result.status = BlockSolveStatus::Solved;
        result.end = Point{context.start.x + dx, context.start.z + dz};
        return result;
    }

    // Одна координата и длина дают два возможных направления.
    if (hasLength && (hasX != hasZ)) {
        const double length = block.line.length.value;
        if (length <= 0.0) {
            result.status = BlockSolveStatus::Contradiction;
            return result;
        }

        double ratio = 0.0;
        if (hasX) {
            ratio = (block.x.value - context.start.x) / length;
        } else {
            ratio = (block.z.value - context.start.z) / length;
        }
        if (ratio < -1.0 || ratio > 1.0) {
            result.status = BlockSolveStatus::Contradiction;
            return result;
        }

        result.status = BlockSolveStatus::Multiple;
        if (hasX) {
            const double angle1 = std::asin(ratio);
            const double angle2 = kPi - angle1;
            result.solutions.push_back(
                Point{block.x.value,
                      context.start.z + length * std::cos(angle1)});
            result.solutions.push_back(
                Point{block.x.value,
                      context.start.z + length * std::cos(angle2)});
        } else {
            const double angle1 = std::acos(ratio);
            const double angle2 = -angle1;
            result.solutions.push_back(
                Point{context.start.x + length * std::sin(angle1),
                      block.z.value});
            result.solutions.push_back(
                Point{context.start.x + length * std::sin(angle2),
                      block.z.value});
        }
        return result;
    }

    // Одна координата и угол дают вторую координату однозначно.
    if (hasAngle && (hasX != hasZ)) {
        double angleRad = 0.0;
        lineAngle(block, context, angleRad);
        if (hasX) {
            const double sine = std::sin(angleRad);
            if (nearlyEqual(sine, 0.0)) {
                result.status = BlockSolveStatus::Contradiction;
                return result;
            }
            const double dx = block.x.value - context.start.x;
            const double length = dx / sine;
            result.status = BlockSolveStatus::Solved;
            result.end = Point{block.x.value,
                               context.start.z + length * std::cos(angleRad)};
            return result;
        }

        const double cosine = std::cos(angleRad);
        if (nearlyEqual(cosine, 0.0)) {
            result.status = BlockSolveStatus::Contradiction;
            return result;
        }
        const double dz = block.z.value - context.start.z;
        const double length = dz / cosine;
        result.status = BlockSolveStatus::Solved;
        result.end = Point{context.start.x + length * std::sin(angleRad),
                           block.z.value};
        return result;
    }

    result.status = BlockSolveStatus::Underdetermined;
    return result;
}

}  // namespace contour
