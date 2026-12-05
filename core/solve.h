// Общий результат решения геометрического блока (D-007, D-020, D-021).
#pragma once

#include "point.h"

#include <vector>

namespace contour {

// Статус решения блока (D-007, D-020).
enum class SolveStatus {
    Solved,           // решение однозначно
    Multiple,         // несколько решений — нужен выбор (solutions или centerSolutions)
    Underdetermined,  // данных пока мало — можно доопределить
    Contradiction,    // данные противоречивы — решения нет
};

// Результат решения блока. Поля center и radius предназначены для решателя
// дуги; решатель линии их не заполняет (D-020, D-021).
struct SolveResult {
    SolveStatus status = SolveStatus::Underdetermined;
    Point end;                           // конечная точка P2 (при Solved)
    std::vector<Point> solutions;        // варианты P2 (при Multiple)
    std::vector<Point> centerSolutions;  // варианты центра дуги I/K (при Multiple)
    Point center;                        // центр дуги (при Solved, для дуги)
    double radius = 0.0;                 // радиус дуги (при Solved, для дуги)
    double computedLength = 0.0;         // длина линии из проекции (Solved, если
                                         // длина не была задана — записывает
                                         // контур как Computed; D-022 — §6.1/P3)
};

}  // namespace contour
