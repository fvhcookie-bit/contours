// Пересечение геометрических носителей линий (D-020, D-021).
#pragma once

#include "point.h"

#include <vector>

namespace contour {

// Результат пересечения двух лучей.
enum class IntersectStatus {
    One,       // найдена одна общая точка
    Two,       // несколько точек (для линии × линии не используется)
    None,      // прямые пересекаются вне хотя бы одного луча
    Parallel,  // прямые параллельны или совпадают
};

// Пересекает два луча по формулам P1–P4 из docs/GEOMETRY_REFERENCE.md, §6.1.
// Луч A имеет вид A + s·uA, луч B — B + t·uB; u = (sin(a), cos(a)).
// Углы передаются в радианах. В out попадает точка, лежащая на обоих лучах;
// перед расчётом out очищается. Параметры допускают значение не меньше
// -kCompareTolerance. Статус Two оставлен для пересечений окружностей.
IntersectStatus intersectLineLine(Point startA, double angleARad, Point startB, double angleBRad,
                                  std::vector<Point> &out);

}  // namespace contour
