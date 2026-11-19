#pragma once

// Поле параметра элемента с состоянием (D-020).
// Поле может быть: не задано, задано пользователем, рассчитано ядром.

namespace contour {

// Состояние значения поля.
enum class FieldState {
    Unset,     // значение не задано
    Given,     // задано пользователем (входное)
    Computed,  // рассчитано ядром, недоступно для редактирования
};

// Поле со значением double и состоянием.
struct Field {
    double value = 0.0;
    FieldState state = FieldState::Unset;

    // Значение задано (пользователем или вычислением).
    bool hasValue() const { return state != FieldState::Unset; }
};

}  // namespace contour
