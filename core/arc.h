#pragma once

#include "field.h"

// Модель дуги с расширенными условиями задания (D-021).
// Задаётся свободным набором полей: заполнять можно любые,
// при решении пустые поля заполняются рассчитанными значениями.

namespace contour {

// Направление обхода дуги.
enum class ArcDirection {
    CounterClockwise,  // против часовой
    Clockwise,         // по часовой
};

// Поля дуги. I и K — координаты центра (I по X, K по Z).
struct Arc {
    Field radius;      // радиус R
    Field x;           // конечная X
    Field z;           // конечная Z
    Field i;           // центр I (X-координата центра)
    Field k;           // центр K (Z-координата центра)
    Field b1;          // угол касательной к дуге относительно оси Z
    Field b2;          // угол раскрытия дуги
    ArcDirection direction = ArcDirection::CounterClockwise;
};

}  // namespace contour
