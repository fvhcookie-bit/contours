#include <gtest/gtest.h>

#include "core/arc_geom.h"

#include <cmath>

using contour::ArcCase;
using contour::Point;
using contour::arcCase;
using contour::arcCenter;
using contour::arcSweep;
using contour::nearlyEqual;

// Дуга: расчёт по конечной точке и радиусу (примеры 2–4 из docs/examples.md).

TEST(Arc, ImpossibleWhenRadiusTooSmall) {
    // Пример 4: расстояние 20, радиус 8 < 10 — дуги нет.
    EXPECT_EQ(arcCase(Point{0.0, 0.0}, Point{20.0, 0.0}, 8.0), ArcCase::Impossible);
}

TEST(Arc, ImpossibleWhenPointsCoincide) {
    // Совпадающие точки не задают направление.
    EXPECT_EQ(arcCase(Point{10.0, 0.0}, Point{10.0, 0.0}, 15.0), ArcCase::Impossible);
}

TEST(Arc, OneCenterForHalfCircle) {
    // Пример 2: точки на одной вертикали, расстояние 20, радиус 10 — полуокружность.
    EXPECT_EQ(arcCase(Point{20.0, 0.0}, Point{20.0, -20.0}, 10.0), ArcCase::One);

    Point center = arcCenter(Point{20.0, 0.0}, Point{20.0, -20.0}, 10.0, true);
    EXPECT_TRUE(nearlyEqual(center, Point{20.0, -10.0}));
}

TEST(Arc, TwoCentersForValidRadius) {
    // Пример 3: расстояние 20, радиус 15 > 10 — два центра.
    EXPECT_EQ(arcCase(Point{0.0, 0.0}, Point{20.0, 0.0}, 15.0), ArcCase::Two);
}

TEST(Arc, TwoCentersAreSymmetric) {
    // Оба центра лежат по разные стороны хорды, симметрично.
    Point start{0.0, 0.0};
    Point end{20.0, 0.0};
    double radius = 15.0;

    Point left = arcCenter(start, end, radius, true);
    Point right = arcCenter(start, end, radius, false);

    // Центры на одной вертикали (хорда горизонтальна), по разные стороны.
    EXPECT_TRUE(nearlyEqual(left.x, 10.0));
    EXPECT_TRUE(nearlyEqual(right.x, 10.0));
    // Высота = sqrt(15^2 - 10^2) = sqrt(125) ≈ 11.1803.
    const double height = std::sqrt(125.0);
    EXPECT_NEAR(left.z, height, 0.0001);
    EXPECT_NEAR(right.z, -height, 0.0001);
}

TEST(Arc, SweepForHalfCircleIsPi) {
    // Полуокружность: размах 180° = π.
    Point start{20.0, 0.0};
    Point end{20.0, -20.0};
    Point center{20.0, -10.0};
    EXPECT_NEAR(arcSweep(start, end, center), 3.14159265358979323846, 0.00001);
}
