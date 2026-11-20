// Тесты решателя линии на единой модели блока (D-020, D-021).
#include <gtest/gtest.h>

#include "core/line_solver.h"

#include <cmath>

using contour::Element;
using contour::ElementKind;
using contour::Field;
using contour::FieldState;
using contour::LineContext;
using contour::nearlyEqual;
using contour::Point;
using contour::solveLine;
using contour::SolveStatus;

namespace {

Field given(double value) {
    Field field;
    field.value = value;
    field.state = FieldState::Given;
    return field;
}

LineContext startAt(double x, double z) {
    LineContext context;
    context.start = Point{x, z};
    return context;
}

}  // namespace

TEST(Line, EndPointGiven) {
    Element block;
    block.kind = ElementKind::Line;
    block.x = given(30.0);
    block.z = given(-10.0);

    const auto result = solveLine(block, startAt(40.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.end, Point{30.0, -10.0}));
}

TEST(Line, LengthAndAngleA1) {
    Element block;
    block.kind = ElementKind::Line;
    block.line.length = given(20.0);
    block.line.a1 = given(30.0);

    const auto result = solveLine(block, startAt(10.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_NEAR(result.end.x, 20.0, 0.0001);
    EXPECT_NEAR(result.end.z, 17.3205, 0.0001);
}

TEST(Line, UnderdeterminedWithoutData) {
    Element block;

    const auto result = solveLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Underdetermined);
}

TEST(Line, OneCoordinateAndLengthGivesTwoSolutions) {
    Element block;
    block.kind = ElementKind::Line;
    block.x = given(20.0);
    block.line.length = given(20.0);

    const auto result = solveLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Multiple);
    ASSERT_EQ(result.solutions.size(), 2u);
}

TEST(Line, ContradictionWhenLengthCannotReach) {
    Element block;
    block.kind = ElementKind::Line;
    block.x = given(30.0);
    block.line.length = given(20.0);

    const auto result = solveLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Contradiction);
}

TEST(Line, BothA1AndA2IsContradiction) {
    Element block;
    block.kind = ElementKind::Line;
    block.line.a1 = given(30.0);
    block.line.a2 = given(10.0);

    const auto result = solveLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Contradiction);
}
