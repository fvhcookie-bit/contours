// Решатель дуги на единой модели блока (D-020, D-021).
#pragma once

#include "block.h"
#include "block_solve.h"
#include "point.h"

namespace contour {

// Контекст дуги: начальная точка, являющаяся концом предыдущего элемента.
struct BlockArcContext {
    Point start{0.0, 0.0};
};

// Решает дугу по условиям блока. Вид блока здесь намеренно не проверяется:
// контроль BlockKind выполняется уровнем контура. Поле arc.b1 не читается
// (открытый вопрос 1 плана, D-011).
BlockSolveResult solveBlockArc(const Block& block,
                               const BlockArcContext& context);

}  // namespace contour
