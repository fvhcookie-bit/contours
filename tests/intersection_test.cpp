// Тесты пересечения лучей по формулам P1–P4 (D-020, D-021).
#include <gtest/gtest.h>

#include "core/intersection.h"

#include <cmath>
#include <vector>

using contour::intersectArcLine;
using contour::intersectCircleCircle;
using contour::intersectLineArc;
using contour::intersectLineCircle;
using contour::intersectLineLine;
using contour::IntersectStatus;
using contour::nearlyEqual;
using contour::Point;

namespace {

constexpr double kPi = 3.14159265358979323846;

double degrees(double value) {
    return value * kPi / 180.0;
}

}  // namespace

TEST(Intersect, PerpendicularRays) {
    std::vector<Point> intersections;

    const auto status = intersectLineLine(Point{0.0, 0.0}, degrees(0.0), Point{10.0, 5.0},
                                          degrees(270.0), intersections);

    ASSERT_EQ(status, IntersectStatus::One);
    ASSERT_EQ(intersections.size(), 1u);
    EXPECT_TRUE(nearlyEqual(intersections[0], Point{0.0, 5.0}));
}

TEST(Intersect, RayAgainstReverseRay) {
    std::vector<Point> intersections;

    const auto status = intersectLineLine(Point{0.0, 0.0}, degrees(45.0), Point{10.0, 0.0},
                                          degrees(315.0), intersections);

    ASSERT_EQ(status, IntersectStatus::One);
    ASSERT_EQ(intersections.size(), 1u);
    EXPECT_TRUE(nearlyEqual(intersections[0], Point{5.0, 5.0}));
}

TEST(Intersect, ParallelDistinct) {
    std::vector<Point> intersections;

    const auto status = intersectLineLine(Point{0.0, 0.0}, degrees(0.0), Point{10.0, 5.0},
                                          degrees(0.0), intersections);

    EXPECT_EQ(status, IntersectStatus::Parallel);
    EXPECT_TRUE(intersections.empty());
}

TEST(Intersect, CollinearOverlapping) {
    std::vector<Point> intersections;

    const auto status = intersectLineLine(Point{0.0, 0.0}, degrees(0.0), Point{0.0, 7.0},
                                          degrees(0.0), intersections);

    EXPECT_EQ(status, IntersectStatus::Parallel);
    EXPECT_TRUE(intersections.empty());
}

TEST(Intersect, IntersectionBehindStart) {
    std::vector<Point> intersections;

    const auto status = intersectLineLine(Point{0.0, 0.0}, degrees(0.0), Point{0.0, -5.0},
                                          degrees(270.0), intersections);

    EXPECT_EQ(status, IntersectStatus::None);
    EXPECT_TRUE(intersections.empty());
}

TEST(Intersect, SameOrigin) {
    std::vector<Point> intersections;

    const auto status = intersectLineLine(Point{5.0, 5.0}, degrees(0.0), Point{5.0, 5.0},
                                          degrees(90.0), intersections);

    ASSERT_EQ(status, IntersectStatus::One);
    ASSERT_EQ(intersections.size(), 1u);
    EXPECT_TRUE(nearlyEqual(intersections[0], Point{5.0, 5.0}));
}

TEST(IntersectArc, TwoPoints) {
    std::vector<Point> intersections;

    const auto status =
        intersectLineArc(Point{0.0, 0.0}, degrees(45.0), Point{10.0, -2.0}, 10.0, intersections);

    ASSERT_EQ(status, IntersectStatus::Two);
    ASSERT_EQ(intersections.size(), 2u);
    EXPECT_NEAR(intersections[0].x, 0.2583, 0.001);
    EXPECT_NEAR(intersections[0].z, 0.2583, 0.001);
    EXPECT_NEAR(intersections[1].x, 7.7417, 0.001);
    EXPECT_NEAR(intersections[1].z, 7.7417, 0.001);
}

TEST(IntersectArc, Tangent) {
    std::vector<Point> intersections;

    const auto status =
        intersectLineArc(Point{0.0, 0.0}, degrees(0.0), Point{5.0, 5.0}, 5.0, intersections);

    ASSERT_EQ(status, IntersectStatus::One);
    ASSERT_EQ(intersections.size(), 1u);
    EXPECT_TRUE(nearlyEqual(intersections[0], Point{0.0, 5.0}));
}

TEST(IntersectArc, Miss) {
    std::vector<Point> intersections;

    const auto status =
        intersectLineArc(Point{0.0, 0.0}, degrees(0.0), Point{5.0, 5.0}, 3.0, intersections);

    EXPECT_EQ(status, IntersectStatus::None);
    EXPECT_TRUE(intersections.empty());
}

TEST(IntersectArc, BothRootsBehind) {
    std::vector<Point> intersections;

    const auto status =
        intersectLineArc(Point{0.0, 0.0}, degrees(0.0), Point{5.0, -10.0}, 6.0, intersections);

    EXPECT_EQ(status, IntersectStatus::None);
    EXPECT_TRUE(intersections.empty());
}

TEST(IntersectArc, OneRootBehind) {
    std::vector<Point> intersections;

    const auto status =
        intersectLineArc(Point{0.0, 0.0}, degrees(0.0), Point{0.5, -5.0}, 5.2, intersections);

    ASSERT_EQ(status, IntersectStatus::One);
    ASSERT_EQ(intersections.size(), 1u);
    EXPECT_NEAR(intersections[0].x, 0.0, 0.001);
    EXPECT_NEAR(intersections[0].z, 0.1759, 0.001);
}

TEST(IntersectArc, ArcLineSymmetry) {
    std::vector<Point> intersections;

    const auto status =
        intersectArcLine(Point{10.0, -2.0}, 10.0, Point{0.0, 0.0}, degrees(45.0), intersections);

    ASSERT_EQ(status, IntersectStatus::Two);
    ASSERT_EQ(intersections.size(), 2u);
    EXPECT_NEAR(intersections[0].x, 0.2583, 0.001);
    EXPECT_NEAR(intersections[0].z, 0.2583, 0.001);
    EXPECT_NEAR(intersections[1].x, 7.7417, 0.001);
    EXPECT_NEAR(intersections[1].z, 7.7417, 0.001);
}

// --- Пересечения для переходов на дугах (D-053): безграничная прямая ×
// окружность (§6.2) и окружность × окружность (§6.3, O1–O4). ---

TEST(IntersectCircle, UnboundedLineBothRootsAnySign) {
    std::vector<Point> points;

    // Прямая через (−3, −1) под 45° против окружности (0,0) R5: корни по
    // обоим знакам параметра, упорядочены по s.
    const auto status =
        intersectLineCircle(Point{-3.0, -1.0}, degrees(45.0), Point{0.0, 0.0}, 5.0, points);

    ASSERT_EQ(status, IntersectStatus::Two);
    ASSERT_EQ(points.size(), 2u);
    EXPECT_TRUE(nearlyEqual(points[0], Point{-1.0 - std::sqrt(11.5), 1.0 - std::sqrt(11.5)}));
    EXPECT_TRUE(nearlyEqual(points[1], Point{-1.0 + std::sqrt(11.5), 1.0 + std::sqrt(11.5)}));
}

TEST(IntersectCircle, UnboundedLineNoneAndTangent) {
    std::vector<Point> points;

    // Мимо: вертикальная прямая x = 6 не достаёт до окружности R5.
    EXPECT_EQ(intersectLineCircle(Point{6.0, 0.0}, degrees(0.0), Point{0.0, 0.0}, 5.0, points),
              IntersectStatus::None);
    EXPECT_TRUE(points.empty());
    // Касание: прямая x = 5 касается в (5, 0) единственной точкой.
    const auto tangent =
        intersectLineCircle(Point{5.0, 0.0}, degrees(0.0), Point{0.0, 0.0}, 5.0, points);
    ASSERT_EQ(tangent, IntersectStatus::One);
    ASSERT_EQ(points.size(), 1u);
    EXPECT_TRUE(nearlyEqual(points[0], Point{5.0, 0.0}));
}

TEST(IntersectCircles, TwoSymmetricPoints) {
    std::vector<Point> points;

    // R5 в начале координат и R5 в (0, 3): общая хорда на x = ±√22.75, z = 1.5.
    const auto status = intersectCircleCircle(Point{0.0, 0.0}, 5.0, Point{0.0, 3.0}, 5.0, points);

    ASSERT_EQ(status, IntersectStatus::Two);
    ASSERT_EQ(points.size(), 2u);
    EXPECT_TRUE(nearlyEqual(points[0], Point{std::sqrt(22.75), 1.5}));
    EXPECT_TRUE(nearlyEqual(points[1], Point{-std::sqrt(22.75), 1.5}));
}

TEST(IntersectCircles, TangenciesAndDegenerateCases) {
    std::vector<Point> points;

    // Внешнее касание: d = R + r, точка на оси центров между ними.
    auto status = intersectCircleCircle(Point{0.0, 0.0}, 2.0, Point{0.0, 4.0}, 2.0, points);
    ASSERT_EQ(status, IntersectStatus::One);
    ASSERT_EQ(points.size(), 1u);
    EXPECT_TRUE(nearlyEqual(points[0], Point{0.0, 2.0}));

    // Внутреннее касание: d = |R − r|, точка за меньшей окружностью.
    status = intersectCircleCircle(Point{0.0, 0.0}, 5.0, Point{0.0, 2.0}, 3.0, points);
    ASSERT_EQ(status, IntersectStatus::One);
    ASSERT_EQ(points.size(), 1u);
    EXPECT_TRUE(nearlyEqual(points[0], Point{0.0, 5.0}));

    // Разрозненные и концентрические без общих точек; совпадающие дают
    // Parallel — общие точки составляют всю окружность (K7).
    EXPECT_EQ(intersectCircleCircle(Point{0.0, 0.0}, 1.0, Point{0.0, 10.0}, 1.0, points),
              IntersectStatus::None);
    EXPECT_EQ(intersectCircleCircle(Point{0.0, 0.0}, 1.0, Point{0.0, 5.0}, 2.0, points),
              IntersectStatus::None);
    EXPECT_EQ(intersectCircleCircle(Point{0.0, 0.0}, 1.0, Point{0.0, 0.0}, 2.0, points),
              IntersectStatus::None);
    EXPECT_EQ(intersectCircleCircle(Point{0.0, 0.0}, 1.0, Point{0.0, 0.0}, 1.0, points),
              IntersectStatus::Parallel);
}
