#include "point.h"

#include <cmath>

namespace contour {

bool nearlyEqual(double a, double b) {
    return std::abs(a - b) <= kCompareTolerance;
}

bool nearlyEqual(Point a, Point b) {
    return nearlyEqual(a.x, b.x) && nearlyEqual(a.z, b.z);
}

double snappedAngle(double radians) {
    constexpr double kPi = 3.14159265358979323846;
    // Приведение в диапазон (-180°, 180°]: любой осевой угол имеет
    // эквивалент в нём, а допуск снапа — машинная точность, не kCompareTolerance:
    // снап ловит погрешность тригонометрии (~1e-16), а не «почти осевые» углы
    // пользователя (их порог — допуск хранения, применяемый решателем отдельно).
    double angle = std::fmod(radians + kPi, 2.0 * kPi) - kPi;
    if (angle <= -kPi) {
        angle += 2.0 * kPi;
    }
    constexpr double kQuarter = kPi / 2.0;
    const double quarters = angle / kQuarter;
    if (std::abs(quarters - std::round(quarters)) > 1e-9) {
        return radians;  // не близко к оси — угол без изменений
    }
    return std::round(quarters) * kQuarter;
}

Point directionOf(double angleRadians) {
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kQuarter = kPi / 2.0;
    const double angle = snappedAngle(angleRadians);
    const double quarters = angle / kQuarter;
    if (std::abs(quarters - std::round(quarters)) > 1e-9) {
        return Point{std::sin(angle), std::cos(angle)};  // не осевой угол
    }
    // Точные направления осей (U9): целое число четвертей оборота.
    switch (((static_cast<long>(std::round(quarters)) % 4) + 4) % 4) {
    case 1:
        return Point{1.0, 0.0};  // 90°: вдоль +X
    case 2:
        return Point{0.0, -1.0};  // 180°: вдоль −Z
    case 3:
        return Point{-1.0, 0.0};  // 270°: вдоль −X
    default:
        return Point{0.0, 1.0};  // 0°: вдоль +Z
    }
}

}  // namespace contour
