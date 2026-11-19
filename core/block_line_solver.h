// Решатель линии на единой модели блока (D-020, D-021).
#pragma once

#include "block.h"
#include "block_solve.h"

namespace contour {

// Начало отрезка и направление предыдущего элемента для угла a2.
// Направление хранится в радианах в плоскости X/Z.
struct BlockLineContext {
    Point start;                 // начало отрезка
    double previousAngle = 0.0;  // угол направления предыдущего элемента, рад
};

// Решает линию по условиям блока. Вид блока здесь намеренно не проверяется:
// контроль BlockKind выполняется уровнем контура.
BlockSolveResult solveBlockLine(const Block& block,
                                const BlockLineContext& context);

}  // namespace contour
