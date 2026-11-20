// Тесты пересечения лучей по формулам P1–P4 (D-020, D-021).
#include <gtest/gtest.h>

#include "core/intersection.h"

#include <cmath>
#include <vector>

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
