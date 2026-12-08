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

// Пересекает луч с окружностью по формулам L1–L5 из
// docs/GEOMETRY_REFERENCE.md, §6.2. Радиус должен быть положительным;
// в out попадают только корни, лежащие на луче, в порядке параметра s.
IntersectStatus intersectLineArc(Point startA, double angleARad, Point center, double radius,
                                 std::vector<Point> &out);

// Та же геометрия с дугой-носителем первым аргументом.
IntersectStatus intersectArcLine(Point center, double radius, Point startA, double angleARad,
                                 std::vector<Point> &out);

// Пересекает БЕЗГРАНИЧНУЮ прямую с окружностью по формулам L1–L5 из
// docs/GEOMETRY_REFERENCE.md, §6.2. В отличие от intersectLineArc параметр
// вдоль прямой любого знака; в out попадают корни в порядке параметра s.
// Радиус должен быть положительным.
IntersectStatus intersectLineCircle(Point startA, double angleARad, Point center, double radius,
                                    std::vector<Point> &out);

// Пересекает две окружности по формулам O1–O4 из docs/GEOMETRY_REFERENCE.md,
// §6.3. Радиусы должны быть положительными. Совпадающие окружности дают
// Parallel (общие точки — вся окружность, K7), концентрические без совпадения
// радиусов — None. Из двух точек первая лежит влево от оси центров A→B (O4).
IntersectStatus intersectCircleCircle(Point centerA, double radiusA, Point centerB, double radiusB,
                                      std::vector<Point> &out);

}  // namespace contour
