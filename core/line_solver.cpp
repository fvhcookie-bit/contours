#include "line_solver.h"

#include <cmath>

namespace contour {

namespace {

constexpr double kPi = 3.14159265358979323846;

double toRadians(double degrees) {
    return degrees * kPi / 180.0;
}

// Направление линии в радианах: угол от оси Z, против часовой — положительный.
// Если задан a1 — берём его. Если задан a2 — складываем с углом предыдущего элемента.
// Возвращает false, если направление определить нельзя.
bool lineAngle(const Line& line, const LineContext& ctx, double& out) {
    if (line.a1.hasValue()) {
        out = toRadians(line.a1.value);
        return true;
    }
    if (line.a2.hasValue()) {
        out = ctx.previousAngle + toRadians(line.a2.value);
        return true;
    }
    return false;
}

// Проверяет противоречие: заданы длина и угол, но конечная точка тоже задана
// и не совпадает с вычисленной.
bool contradictions(const Line& line, const LineContext& ctx) {
    if (!line.length.hasValue()) {
        return false;
    }
    double angle = 0.0;
    if (!lineAngle(line, ctx, angle)) {
        return false;
    }
    if (line.x.hasValue() || line.z.hasValue()) {
        const double dx = line.length.value * std::sin(angle);
        const double dz = line.length.value * std::cos(angle);
        const double ex = ctx.start.x + dx;
        const double ez = ctx.start.z + dz;
        if (line.x.hasValue() && !nearlyEqual(ex, line.x.value)) {
            return true;
        }
        if (line.z.hasValue() && !nearlyEqual(ez, line.z.value)) {
            return true;
        }
    }
    return false;
}

}  // namespace

LineSolveResult solveLine(Line line, LineContext context) {
    LineSolveResult result;

    const bool hasX = line.x.hasValue();
    const bool hasZ = line.z.hasValue();
    const bool hasLen = line.length.hasValue();
    const bool hasAngle = line.a1.hasValue() || line.a2.hasValue();

    // Противоречие проверяем первым: заданные длина и угол не сходятся
    // с заданной конечной точкой.
    if (contradictions(line, context)) {
        result.status = SolveStatus::Contradiction;
        return result;
    }

    // Случай 1: задана конечная точка (обе координаты) — решено сразу.
    if (hasX && hasZ) {
        result.status = SolveStatus::Solved;
        result.end = Point{line.x.value, line.z.value};
        return result;
    }

    // Случай 2: задана длина и угол — вычислить точку однозначно.
    if (hasLen && hasAngle) {
        double angle = 0.0;
        lineAngle(line, context, angle);
        const double dx = line.length.value * std::sin(angle);
        const double dz = line.length.value * std::cos(angle);
        result.status = SolveStatus::Solved;
        result.end = Point{context.start.x + dx, context.start.z + dz};
        return result;
    }

    // Случай 3: задана одна координата и длина — два возможных направления.
    // dX = L*sin(a), dZ = L*cos(a). Одна координата фиксирует sin или cos,
    // что даёт два угла (симметричных), то есть две возможные точки.
    if (hasLen && (hasX != hasZ)) {
        const double L = line.length.value;
        if (L <= 0.0) {
            result.status = SolveStatus::Contradiction;
            return result;
        }
        double ratio = 0.0;
        if (hasX) {
            const double dx = line.x.value - context.start.x;
            ratio = dx / L;  // sin(a) = dx / L
        } else {
            const double dz = line.z.value - context.start.z;
            ratio = dz / L;  // cos(a) = dz / L
        }
        if (ratio < -1.0 || ratio > 1.0) {
            // Нельзя достичь такой координаты с такой длиной.
            result.status = SolveStatus::Contradiction;
            return result;
        }
        // Два угла: a и (π - a) для sin, либо ±a для cos.
        result.status = SolveStatus::Multiple;
        if (hasX) {
            const double a1 = std::asin(ratio);
            const double a2 = kPi - a1;
            result.solutions.push_back(
                Point{line.x.value,
                      context.start.z + L * std::cos(a1)});
            result.solutions.push_back(
                Point{line.x.value,
                      context.start.z + L * std::cos(a2)});
        } else {
            const double a1 = std::acos(ratio);
            const double a2 = -a1;
            result.solutions.push_back(
                Point{context.start.x + L * std::sin(a1),
                      line.z.value});
            result.solutions.push_back(
                Point{context.start.x + L * std::sin(a2),
                      line.z.value});
        }
        return result;
    }

    // Случай 4: задана одна координата и угол — вторая координата
    // вычисляется однозначно, если угол не нулевой относительно оси.
    if (hasAngle && (hasX != hasZ)) {
        double angle = 0.0;
        lineAngle(line, context, angle);
        if (hasX) {
            // dX = L*sin(a) → L = dX/sin(a), затем dZ = L*cos(a).
            const double s = std::sin(angle);
            if (nearlyEqual(s, 0.0)) {
                // Угол вдоль Z: X не меняется, заданный X противоречит.
                result.status = SolveStatus::Contradiction;
                return result;
            }
            const double dx = line.x.value - context.start.x;
            const double L = dx / s;
            result.status = SolveStatus::Solved;
            result.end = Point{line.x.value,
                               context.start.z + L * std::cos(angle)};
            return result;
        }
        // hasZ
        const double c = std::cos(angle);
        if (nearlyEqual(c, 0.0)) {
            result.status = SolveStatus::Contradiction;
            return result;
        }
        const double dz = line.z.value - context.start.z;
        const double L = dz / c;
        result.status = SolveStatus::Solved;
        result.end = Point{context.start.x + L * std::sin(angle),
                           line.z.value};
        return result;
    }

    // Недостаточно данных.
    result.status = SolveStatus::Underdetermined;
    return result;
}

}  // namespace contour
