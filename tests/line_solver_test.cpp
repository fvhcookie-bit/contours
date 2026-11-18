#include <gtest/gtest.h>

#include "core/line_solver.h"

#include <cmath>

using contour::Field;
using contour::FieldState;
using contour::Line;
using contour::LineContext;
using contour::LineSolveResult;
using contour::Point;
using contour::SolveStatus;
using contour::nearlyEqual;
using contour::solveLine;

// Решатель линии (примеры 5–6 из docs/examples.md).

namespace {

Field given(double v) {
    Field f;
    f.value = v;
    f.state = FieldState::Given;
    return f;
}

LineContext startAt(double x, double z) {
    LineContext ctx;
    ctx.start = Point{x, z};
    ctx.previousAngle = 0.0;
    return ctx;
}

}  // namespace

TEST(LineSolver, EndPointGiven) {
    // Задана конечная точка — решено сразу.
    Line line;
    line.x = given(30.0);
    line.z = given(-10.0);
    auto r = solveLine(line, startAt(40.0, 0.0));
    EXPECT_EQ(r.status, SolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(r.end, Point{30.0, -10.0}));
}

TEST(LineSolver, LengthAndAngleA1) {
    // Длина 20, угол a1 = 30° от оси Z (против часовой — в сторону +X).
    // dX = 20*sin(30°) = 10, dZ = 20*cos(30°) ≈ 17.3205.
    Line line;
    line.length = given(20.0);
    line.a1 = given(30.0);
    auto r = solveLine(line, startAt(10.0, 0.0));
    EXPECT_EQ(r.status, SolveStatus::Solved);
    EXPECT_NEAR(r.end.x, 20.0, 0.0001);
    EXPECT_NEAR(r.end.z, 17.3205, 0.0001);
}

TEST(LineSolver, UnderdeterminedWithoutData) {
    // Ничего не задано — данных недостаточно.
    Line line;
    auto r = solveLine(line, startAt(0.0, 0.0));
    EXPECT_EQ(r.status, SolveStatus::Underdetermined);
}

TEST(LineSolver, OneCoordinateAndLengthGivesTwoSolutions) {
    // Задана X и длина: два возможных направления.
    Line line;
    line.x = given(20.0);
    line.length = given(20.0);
    auto r = solveLine(line, startAt(0.0, 0.0));
    EXPECT_EQ(r.status, SolveStatus::Multiple);
    ASSERT_EQ(r.solutions.size(), 2u);
}

TEST(LineSolver, ContradictionWhenLengthCannotReach) {
    // X = 30 при длине 20 — недостижимо (sin > 1).
    Line line;
    line.x = given(30.0);
    line.length = given(20.0);
    auto r = solveLine(line, startAt(0.0, 0.0));
    EXPECT_EQ(r.status, SolveStatus::Contradiction);
}
