// Решатель дуги на единой модели блока (D-020, D-021).
#pragma once

#include "element.h"
#include "point.h"
#include "solve.h"

namespace contour {

// Контекст дуги: начальная точка, являющаяся концом предыдущего элемента.
struct ArcContext {
    Point start{0.0, 0.0};
};

// Решает дугу по условиям блока. Вид блока здесь намеренно не проверяется:
// контроль ElementKind выполняется уровнем контура. Поле arc.b1 не читается
// (открытый вопрос 1 плана, D-011).
SolveResult solveArc(const Element &element, const ArcContext &context);

}  // namespace contour
