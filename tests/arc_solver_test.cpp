// Тесты решателя дуги на единой модели блока (D-020, D-021).
#include <gtest/gtest.h>

#include "core/arc_solver.h"

using contour::ArcContext;
using contour::ArcDirection;
using contour::Element;
using contour::ElementKind;
using contour::Field;
using contour::FieldState;
using contour::nearlyEqual;
using contour::Point;
using contour::solveArc;
using contour::SolveStatus;

namespace {

Field given(double value) {
    Field field;
    field.value = value;
    field.state = FieldState::Given;
    return field;
}

ArcContext startAt(double x, double z) {
    ArcContext context;
    context.start = Point{x, z};
    return context;
}

}  // namespace

TEST(Arc, EndPointAndRadiusHalfCircle) {
    Element block;
    block.kind = ElementKind::Arc;
    block.x = given(20.0);
    block.z = given(-20.0);
    block.radius = given(10.0);

    const auto result = solveArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.center, Point{20.0, -10.0}));
    EXPECT_DOUBLE_EQ(result.radius, 10.0);
}

TEST(Arc, EndPointAndRadiusImpossible) {
    Element block;
    block.kind = ElementKind::Arc;
    block.x = given(20.0);
    block.z = given(0.0);
    block.radius = given(8.0);

    const auto result = solveArc(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Contradiction);
}

TEST(Arc, EndPointAndRadiusMultiple) {
    Element block;
    block.kind = ElementKind::Arc;
    block.x = given(20.0);
    block.z = given(0.0);
    block.radius = given(15.0);

    const auto result = solveArc(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Multiple);
    ASSERT_EQ(result.centerSolutions.size(), 2u);
    EXPECT_NEAR(result.centerSolutions[0].x, 10.0, 0.001);
    EXPECT_NEAR(result.centerSolutions[0].z, 11.1803399, 0.001);
    EXPECT_NEAR(result.centerSolutions[1].x, 10.0, 0.001);
    EXPECT_NEAR(result.centerSolutions[1].z, -11.1803399, 0.001);
}

TEST(Arc, GivenCenterCoordinateFiltersAlternative) {
    Element block;
    block.kind = ElementKind::Arc;
    block.x = given(6.0);
    block.z = given(0.0);
    block.radius = given(5.0);
    block.arc.k = given(4.0);
    const auto result = solveArc(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_NEAR(result.center.x, 3.0, 0.001);
}

TEST(Arc, EndPointAndCenter) {
    Element block;
    block.kind = ElementKind::Arc;
    block.x = given(20.0);
    block.z = given(-20.0);
    block.arc.i = given(20.0);
    block.arc.k = given(-10.0);

    const auto result = solveArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.center, Point{20.0, -10.0}));
    EXPECT_NEAR(result.radius, 10.0, 0.0001);
}

TEST(Arc, EndPointAndCenterContradiction) {
    Element block;
    block.kind = ElementKind::Arc;
    block.x = given(20.0);
    block.z = given(-20.0);
    block.arc.i = given(40.0);
    block.arc.k = given(-5.0);

    const auto result = solveArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Contradiction);
}

TEST(Arc, CenterAndRadiusUnderdetermined) {
    Element block;
    block.kind = ElementKind::Arc;
    block.arc.i = given(20.0);
    block.arc.k = given(-10.0);
    block.radius = given(10.0);

    const auto result = solveArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Underdetermined);
}

TEST(Arc, FullCircle) {
    Element block;
    block.kind = ElementKind::Arc;
    block.x = given(20.0);
    block.z = given(0.0);
    block.arc.i = given(20.0);
    block.arc.k = given(-10.0);
    block.radius = given(10.0);

    const auto result = solveArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.center, Point{20.0, -10.0}));
    EXPECT_TRUE(nearlyEqual(result.end, Point{20.0, 0.0}));
    EXPECT_NEAR(result.radius, 10.0, 0.0001);
}

TEST(Arc, FullCircleRadiusMismatch) {
    Element block;
    block.kind = ElementKind::Arc;
    block.x = given(20.0);
    block.z = given(0.0);
    block.arc.i = given(20.0);
    block.arc.k = given(-10.0);
    block.radius = given(25.0);

    const auto result = solveArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Contradiction);
}

TEST(Arc, CenterAndB2) {
    Element block;
    block.kind = ElementKind::Arc;
    block.arc.i = given(0.0);
    block.arc.k = given(0.0);
    block.arc.b2 = given(90.0);
    block.arc.direction = ArcDirection::CounterClockwise;

    const auto result = solveArc(block, startAt(10.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_NEAR(result.end.x, 0.0, 0.0001);
    EXPECT_NEAR(result.end.z, -10.0, 0.0001);
    EXPECT_NEAR(result.radius, 10.0, 0.0001);
}

TEST(Arc, CenterAndB2Clockwise) {
    Element block;
    block.kind = ElementKind::Arc;
    block.arc.i = given(0.0);
    block.arc.k = given(0.0);
    block.arc.b2 = given(90.0);
    block.arc.direction = ArcDirection::Clockwise;

    const auto result = solveArc(block, startAt(10.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_NEAR(result.end.x, 0.0, 0.0001);
    EXPECT_NEAR(result.end.z, 10.0, 0.0001);
}

TEST(Arc, CenterAndB2RadiusMismatch) {
    Element block;
    block.kind = ElementKind::Arc;
    block.arc.i = given(0.0);
    block.arc.k = given(0.0);
    block.arc.b2 = given(90.0);
    block.radius = given(25.0);

    const auto result = solveArc(block, startAt(10.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Contradiction);
}

TEST(Arc, SolvedFillsCenterAndRadius) {
    Element block;
    block.kind = ElementKind::Arc;
    block.x = given(20.0);
    block.z = given(-20.0);
    block.arc.i = given(20.0);
    block.arc.k = given(-10.0);

    const auto result = solveArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.center, Point{20.0, -10.0}));
    EXPECT_DOUBLE_EQ(result.radius, 10.0);
}

TEST(Arc, MultipleHasEmptySolutions) {
    Element block;
    block.kind = ElementKind::Arc;
    block.x = given(20.0);
    block.z = given(0.0);
    block.radius = given(15.0);

    const auto result = solveArc(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Multiple);
    EXPECT_TRUE(result.solutions.empty());
}
