#pragma once

#include "arc.h"
#include "point.h"

#include <vector>

// Решатель дуги: по заданным полям находит центр, радиус и конечную точку.
// Различает исходы согласно D-007 и D-020.

namespace contour {

// Исход решения дуги.
enum class ArcSolveStatus {
    Solved,          // дуга определена однозначно
    Multiple,        // несколько решений — нужен выбор
    Underdetermined, // данных пока мало — можно доопределить
    Contradiction,   // данные противоречивы — решения нет
};

// Результат решения дуги.
struct ArcSolveResult {
    ArcSolveStatus status = ArcSolveStatus::Underdetermined;
    Point center;                     // центр дуги (при Solved)
    Point end;                        // конечная точка (при Solved)
    double radius = 0.0;              // радиус (при Solved)
};

// Контекст дуги: начальная точка (конец предыдущего элемента).
struct ArcContext {
    Point start{0.0, 0.0};
};

// Решает дугу. Заполняет вычисленные поля в arc, если они были пустыми.
ArcSolveResult solveArc(Arc arc, ArcContext context);

}  // namespace contour
