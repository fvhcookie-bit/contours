// Единая модель блока открытого непрерывного профиля (D-020, D-021).
// Блок хранит конечную точку и условия, по которым она может быть рассчитана.
#pragma once

#include "field.h"

namespace contour {

// Вид геометрического элемента блока.
enum class ElementKind { Point, Line, Arc };

// Условия линии. Координаты конечной точки P2 хранятся в самом Element,
// поэтому эти условия не дублируют поля x и z (D-020, D-021).
struct LineInput {
    Field length;  // длина L
    Field a1;      // угол от оси Z, градусы
    Field a2;      // угол от направления предыдущего элемента, градусы
};

// Направление обхода дуги.
enum class ArcDirection { CounterClockwise, Clockwise };

// Условия дуги. Координаты P2 и радиус хранятся в Element, поэтому эти условия
// не дублируют поля x, z и radius (D-020, D-021).
struct ArcInput {
    Field i;  // координата центра по X
    Field k;  // координата центра по Z
    // Касательная в конечной точке. Поле хранится, но решателем не
    // используется: знак и смысл уточняются в открытом вопросе 1 плана,
    // с учётом D-011.
    Field b1;
    Field b2;  // угол раскрытия, градусы, всегда положительный
    ArcDirection direction = ArcDirection::CounterClockwise;
};

// Блок открытого непрерывного профиля (D-020, D-021).
// P2 задаётся двумя независимыми полями x и z; частичная заданность допустима.
// Поля line и arc значимы только для соответствующего вида блока. Для Point
// они не заполняются, а radius не значим. Радиус дуги одновременно может быть
// входом и результатом решения.
enum class TransitionKind { None, Chamfer, Round };
struct Transition {
    TransitionKind kind = TransitionKind::None;
    double size = 0;
    int approach = 0;  // 0: +Z, 1: +X, 2: -Z, 3: -X
};

struct Element {
    Transition transition;
    bool tangentToPrevious = false;
    ElementKind kind = ElementKind::Point;
    Field x;         // конечная точка P2, X
    Field z;         // конечная точка P2, Z
    Field radius;    // радиус дуги (вход и результат)
    LineInput line;  // значимо для Line
    Field deltaX;    // приращение от начала текущего блока
    Field deltaZ;
    ArcInput arc;  // значимо для Arc
};

// Блок решён, если обе координаты P2 имеют значение. Состояние Computed,
// как и Given, считается заданным; Unset означает, что координата отсутствует
// (D-020).
inline bool elementSolved(const Element &b) {
    return b.x.hasValue() && b.z.hasValue();
}

}  // namespace contour
