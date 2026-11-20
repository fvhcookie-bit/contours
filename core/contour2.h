// Цепочка блоков с доопределением предыдущего блока через новый (D-020, D-021).
// Имя временное: переименование в contour — задача 8 плана перестройки.
#pragma once

#include "block.h"
#include "block_solve.h"
#include "point.h"

#include <cstddef>
#include <vector>

namespace contour {

// Результат добавления блока в контур.
enum class AppendResult {
    Ok,                  // блок добавлен
    Empty,               // первый блок не точка (или без координат) — отклонён
    Ambiguous,           // предыдущий доопределился до двух вариантов — выбор за пользователем
    UnresolvedPrevious,  // предыдущий не доопределился — новый блок НЕ добавлен
    Contradiction,       // новый блок противоречив — НЕ добавлен
};

// Контур на единой модели блока. Хранит блоки, их начальные точки и статусы
// решения (D-020). Недоопределённый блок остаётся в контуре и доопределяется
// следующим шагом пользователя (механика SinuTrain, пример 5 examples.md).
class Contour2 {
public:
    Contour2() = default;

    AppendResult append(const Block &block);
    std::size_t size() const;

    // Статус блока index. Вне диапазона → BlockSolveStatus::Underdetermined.
    BlockSolveStatus statusOf(std::size_t index) const;

    // Копия блока с заполненными полями. Вне диапазона → блок по умолчанию (kind=Point).
    Block block(std::size_t index) const;

    // Начальная точка блока index (конец предыдущего). Для index 0 — точка первого блока.
    // Вне диапазона → {0,0}.
    Point startOf(std::size_t index) const;

private:
    std::vector<Block> blocks_;
    std::vector<Point> starts_;               // начальная точка каждого блока
    std::vector<BlockSolveStatus> statuses_;  // статус решения каждого блока
    std::vector<double> angles_;  // направление решённого блока (рад), для a2 следующего
};

}  // namespace contour
