#include <gtest/gtest.h>

#include "core/point.h"

using contour::Point;
using contour::kCompareTolerance;
using contour::nearlyEqual;

// Точность хранения и сравнения (D-002, пример 8 из docs/examples.md).

TEST(Point, NearlyEqualWithinTolerance) {
    // Разница меньше допуска — точки равны.
    Point a{12.75743, -3.14159};
    Point b{12.757431, -3.141591};
    EXPECT_TRUE(nearlyEqual(a, b));
}

TEST(Point, NotEqualBeyondTolerance) {
    // Разница заметно больше допуска — точки различны.
    Point a{12.75743, -3.14159};
    Point b{12.76, -3.14};
    EXPECT_FALSE(nearlyEqual(a, b));
}

TEST(Point, NearlyEqualScalarTolerance) {
    // Проверка допуска на скалярных значениях.
    EXPECT_TRUE(nearlyEqual(0.000005, 0.0));
    EXPECT_FALSE(nearlyEqual(0.00002, 0.0));
}

TEST(Point, ToleranceIsOneHundredthMm) {
    // Допуск сравнения равен точности хранения 0,00001 мм.
    EXPECT_DOUBLE_EQ(kCompareTolerance, 0.00001);
}
