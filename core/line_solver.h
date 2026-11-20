// Решатель линии на единой модели блока (D-020, D-021).
#pragma once

#include "element.h"
#include "point.h"
#include "solve.h"

namespace contour {

// Начало отрезка и направление предыдущего элемента для угла a2.
// Направление хранится в радианах в плоскости X/Z.
struct LineContext {
    Point start;                 // начало отрезка
    double previousAngle = 0.0;  // угол направления предыдущего элемента, рад
};

// Решает линию по условиям блока. Вид блока здесь намеренно не проверяется:
// контроль ElementKind выполняется уровнем контура.
SolveResult solveLine(const Element &element, const LineContext &context);

}  // namespace contour
