#pragma once

#include "line.h"
#include "point.h"

#include <vector>

// Решатель линии: по заданным полям находит конечную точку.
// Различает исходы согласно D-007 и D-020.

namespace contour {

// Исход решения линии.
enum class SolveStatus {
    Solved,          // конечная точка найдена однозначно
    Multiple,        // несколько решений — нужен выбор (варианты в solutions)
    Underdetermined, // данных пока мало — можно доопределить
    Contradiction,   // данные противоречивы — решения нет
};

// Результат решения линии.
struct LineSolveResult {
    SolveStatus status = SolveStatus::Underdetermined;
    Point end;                         // конечная точка (при Solved)
    std::vector<Point> solutions;      // варианты (при Multiple)
};

// Начало отрезка (конец предыдущего элемента) и его направление
// (для угла a2, отсчитываемого от направления предыдущего элемента).
// Направление задаётся углом в радианах в плоскости X(диаметр)/Z.
struct LineContext {
    Point start{0.0, 0.0};
    double previousAngle = 0.0;  // угол направления предыдущего элемента, рад
};

// Решает линию. Заполняет вычисленные поля в line, если они были пустыми.
LineSolveResult solveLine(Line line, LineContext context);

}  // namespace contour
