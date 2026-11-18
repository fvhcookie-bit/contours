#pragma once

// Точка в координатах X/Z.
// X — диаметр по умолчанию; режим радиуса — отдельной настройкой (D-003).
// Координаты хранятся в double; требуемая точность хранения — 0,00001 мм (D-002).

namespace contour {

// Внутренняя точность хранения координат, мм (D-002).
inline constexpr double kStorageTolerance = 0.00001;

// Допуск для сравнения двух координат «примерно равно».
// Равен точности хранения: значения ближе этого порога считаются равными.
inline constexpr double kCompareTolerance = 0.00001;

struct Point {
    double x = 0.0;  // диаметр по умолчанию
    double z = 0.0;
};

// Проверяет, что две координаты равны в пределах допуска хранения.
bool nearlyEqual(double a, double b);

// Проверяет равенство двух точек в пределах допуска хранения.
bool nearlyEqual(Point a, Point b);

}  // namespace contour
