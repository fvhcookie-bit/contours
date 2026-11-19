#pragma once

#include "element.h"

// Низкоуровневая геометрия дуги: расчёт по начальной точке, конечной точке
// и радиусу. Ядро сообщает, сколько решений существует, и не выбирает молча
// (D-007/D-008): при двух центрах вызывающий обязан выбрать сторону.

namespace contour {

// Число возможных центров дуги для заданных точек и радиуса.
enum class ArcCase {
    Impossible,   // радиус меньше половины расстояния — дуги нет
    One,          // радиус равен половине расстояния — полуокружность
    Two,          // два различных центра (по разные стороны хорды)
};

// Определяет число решений, не вычисляя центр.
ArcCase arcCase(Point start, Point end, double radius);

// Считает центр дуги для заданной стороны.
// centerOnLeft: true — центр слева от направления «start → end».
// Вызывать только после arcCase, вернувшего One или Two.
// При arcCase == Two выбор стороны обязателен.
Point arcCenter(Point start, Point end, double radius, bool centerOnLeft);

// Угловой размах дуги, радианы (0..2π), от start к end вокруг center.
double arcSweep(Point start, Point end, Point center);

}  // namespace contour
