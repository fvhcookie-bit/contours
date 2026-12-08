// Решатель линии на единой модели блока (D-020, D-021).
#include "line_solver.h"

#include <array>
#include <cmath>

namespace contour {

namespace {

constexpr double kPi = 3.14159265358979323846;

double toRadians(double degrees) {
    return degrees * kPi / 180.0;
}

bool lineAngle(const Element &block, const LineContext &context, double &out) {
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

}  // namespace

SolveResult solveLine(const Element &block, const LineContext &context) {
    SolveResult result;

    const bool hasX = block.x.hasValue();
    const bool hasZ = block.z.hasValue();
    const bool hasLength = block.line.length.hasValue();
    const bool hasA1 = block.line.a1.hasValue();
    const bool hasA2 = block.line.a2.hasValue();
    const bool hasAngle = hasA1 || hasA2;

    // D-024 запрещает задавать оба угла одновременно.
    if (hasA1 && hasA2) {
        result.status = SolveStatus::Contradiction;
        return result;
    }

    // Длина + угол задают отрезок на прямой обоих направлений. Координаты
    // P2, если заданы, фильтруют два возможных конца.
    if (hasLength && hasAngle) {
        if (block.line.length.value <= 0.0) {
            result.status = SolveStatus::Contradiction;
            return result;
        }
        double angleRad = 0.0;
        lineAngle(block, context, angleRad);
        const double dx = block.line.length.value * std::sin(angleRad);
        const double dz = block.line.length.value * std::cos(angleRad);
        const std::array<Point, 2> candidates = {Point{context.start.x + dx, context.start.z + dz},
                                                 {context.start.x - dx, context.start.z - dz}};
        for (const Point &candidate : candidates) {
            if ((!hasX || nearlyEqual(candidate.x, block.x.value)) &&
                (!hasZ || nearlyEqual(candidate.z, block.z.value))) {
                result.solutions.push_back(candidate);
            }
        }
        if (result.solutions.empty()) {
            result.status = SolveStatus::Contradiction;
        } else if (result.solutions.size() == 1) {
            result.status = SolveStatus::Solved;
            result.end = result.solutions.front();
        } else {
            result.status = SolveStatus::Multiple;
        }
        return result;
    }

    // Задана конечная точка — решено сразу. Заданная длина обязана
    // согласовываться с координатами (F-02, аудит 2026-12-07): иначе
    // загрузка файла принимает противоречивый ввод, который отклоняет
    // мобильная правка, — оба пути идут через один решатель.
    if (hasX && hasZ) {
        if (hasLength) {
            const double distance =
                std::hypot(block.x.value - context.start.x, block.z.value - context.start.z);
            // Сравнение как в мобильной проверке: допуск точности хранения.
            if (!nearlyEqual(distance, block.line.length.value)) {
                result.status = SolveStatus::Contradiction;
                return result;
            }
        }
        result.status = SolveStatus::Solved;
        result.end = Point{block.x.value, block.z.value};
        return result;
    }

    // Одна координата и длина дают два возможных направления.
    if (hasLength && (hasX != hasZ)) {
        const double length = block.line.length.value;
        if (length <= 0.0) {
            result.status = SolveStatus::Contradiction;
            return result;
        }

        double ratio = 0.0;
        if (hasX) {
            ratio = (block.x.value - context.start.x) / length;
        } else {
            ratio = (block.z.value - context.start.z) / length;
        }
        if (ratio < -1.0 || ratio > 1.0) {
            result.status = SolveStatus::Contradiction;
            return result;
        }

        result.status = SolveStatus::Multiple;
        if (hasX) {
            const double angle1 = std::asin(ratio);
            const double angle2 = kPi - angle1;
            result.solutions.push_back(
                Point{block.x.value, context.start.z + length * std::cos(angle1)});
            result.solutions.push_back(
                Point{block.x.value, context.start.z + length * std::cos(angle2)});
        } else {
            const double angle1 = std::acos(ratio);
            const double angle2 = -angle1;
            result.solutions.push_back(
                Point{context.start.x + length * std::sin(angle1), block.z.value});
            result.solutions.push_back(
                Point{context.start.x + length * std::sin(angle2), block.z.value});
        }
        return result;
    }

    // Одна координата и угол дают вторую координату однозначно.
    if (hasAngle && (hasX != hasZ)) {
        double angleRad = 0.0;
        lineAngle(block, context, angleRad);
        if (hasX) {
            const double sine = std::sin(angleRad);
            // Угол вдоль Z + заданный X: координата либо избыточна (линия
            // вдоль Z не меняет X — «мало данных», D-031 якорь-прямая),
            // либо противоречива (X не совпадает с началом).
            if (nearlyEqual(sine, 0.0)) {
                result.status = nearlyEqual(context.start.x, block.x.value)
                                    ? SolveStatus::Underdetermined
                                    : SolveStatus::Contradiction;
                return result;
            }
            const double dx = block.x.value - context.start.x;
            const double length = dx / sine;
            // Длина вычислена из проекции — записывается как Computed
            // (запрос владельца: на чертеже часто известна проекция на ось,
            // а не длина элемента). Положительность — из геометрии проекции.
            result.status = SolveStatus::Solved;
            result.end = Point{block.x.value, context.start.z + length * std::cos(angleRad)};
            if (!block.line.length.hasValue()) {
                result.computedLength = length;
            }
            return result;
        }

        const double cosine = std::cos(angleRad);
        // Угол вдоль X + заданный Z: аналогично (D-031).
        if (nearlyEqual(cosine, 0.0)) {
            result.status = nearlyEqual(context.start.z, block.z.value)
                                ? SolveStatus::Underdetermined
                                : SolveStatus::Contradiction;
            return result;
        }
        const double dz = block.z.value - context.start.z;
        const double length = dz / cosine;
        result.status = SolveStatus::Solved;
        result.end = Point{context.start.x + length * std::sin(angleRad), block.z.value};
        if (!block.line.length.hasValue()) {
            result.computedLength = length;
        }
        return result;
    }

    result.status = SolveStatus::Underdetermined;
    return result;
}

}  // namespace contour
