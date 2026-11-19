#include <gtest/gtest.h>

#include "core/arc_solver.h"

using contour::Arc;
using contour::ArcContext;
using contour::ArcSolveResult;
using contour::ArcSolveStatus;
using contour::Field;
using contour::FieldState;
using contour::Point;
using contour::nearlyEqual;
using contour::solveArc;

// Решатель дуги (примеры 2–4 из docs/examples.md).

namespace {

Field given(double v) {
    Field f;
    f.value = v;
    f.state = FieldState::Given;
    return f;
}

ArcContext startAt(double x, double z) {
    ArcContext ctx;
    ctx.start = Point{x, z};
    return ctx;
}

}  // namespace

TEST(ArcSolver, EndPointAndRadiusHalfCircle) {
    // Пример 2: конечная точка X20 Z-20, радиус 10, старт X20 Z0.
    Arc arc;
    arc.x = given(20.0);
    arc.z = given(-20.0);
    arc.radius = given(10.0);
    auto r = solveArc(arc, startAt(20.0, 0.0));
    EXPECT_EQ(r.status, ArcSolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(r.center, Point{20.0, -10.0}));
    EXPECT_DOUBLE_EQ(r.radius, 10.0);
}

TEST(ArcSolver, EndPointAndRadiusImpossible) {
    // Пример 4: расстояние 20, радиус 8 < 10 — противоречие.
    Arc arc;
    arc.x = given(20.0);
    arc.z = given(0.0);
    arc.radius = given(8.0);
    auto r = solveArc(arc, startAt(0.0, 0.0));
    EXPECT_EQ(r.status, ArcSolveStatus::Contradiction);
}

TEST(ArcSolver, EndPointAndRadiusMultiple) {
    // Пример 3: расстояние 20, радиус 15 — два центра.
    Arc arc;
    arc.x = given(20.0);
    arc.z = given(0.0);
    arc.radius = given(15.0);
    auto r = solveArc(arc, startAt(0.0, 0.0));
    EXPECT_EQ(r.status, ArcSolveStatus::Multiple);
}

TEST(ArcSolver, EndPointAndCenter) {
    // Центр X20 Z-10, конечная точка X20 Z-20, старт X20 Z0.
    Arc arc;
    arc.x = given(20.0);
    arc.z = given(-20.0);
    arc.i = given(20.0);
    arc.k = given(-10.0);
    auto r = solveArc(arc, startAt(20.0, 0.0));
    EXPECT_EQ(r.status, ArcSolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(r.center, Point{20.0, -10.0}));
    EXPECT_NEAR(r.radius, 10.0, 0.0001);
}

TEST(ArcSolver, EndPointAndCenterContradiction) {
    // Центр не равноудалён от начальной и конечной точек.
    Arc arc;
    arc.x = given(20.0);
    arc.z = given(-20.0);
    arc.i = given(40.0);   // смещён и по X, и по Z — радиусы до старта и конца разойдутся
    arc.k = given(-5.0);
    auto r = solveArc(arc, startAt(20.0, 0.0));
    EXPECT_EQ(r.status, ArcSolveStatus::Contradiction);
}

TEST(ArcSolver, CenterAndRadiusUnderdetermined) {
    // Центр и радиус без конечной точки — данных мало.
    Arc arc;
    arc.i = given(20.0);
    arc.k = given(-10.0);
    arc.radius = given(10.0);
    auto r = solveArc(arc, startAt(20.0, 0.0));
    EXPECT_EQ(r.status, ArcSolveStatus::Underdetermined);
}

TEST(ArcSolver, FullCircle) {
    // Полный круг: конечная точка = начальной, заданы радиус и центр.
    // Старт X20 Z0, центр X20 Z-10, радиус 10.
    Arc arc;
    arc.x = given(20.0);
    arc.z = given(0.0);   // P2 = P1
    arc.i = given(20.0);
    arc.k = given(-10.0);
    arc.radius = given(10.0);
    auto r = solveArc(arc, startAt(20.0, 0.0));
    EXPECT_EQ(r.status, ArcSolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(r.center, Point{20.0, -10.0}));
    EXPECT_TRUE(nearlyEqual(r.end, Point{20.0, 0.0}));
    EXPECT_NEAR(r.radius, 10.0, 0.0001);
}

TEST(ArcSolver, FullCircleRadiusMismatch) {
    // Полный круг: радиус не согласуется с расстоянием центр→точка.
    Arc arc;
    arc.x = given(20.0);
    arc.z = given(0.0);
    arc.i = given(20.0);
    arc.k = given(-10.0);
    arc.radius = given(25.0);   // расстояние центр→точка = 10, не 25
    auto r = solveArc(arc, startAt(20.0, 0.0));
    EXPECT_EQ(r.status, ArcSolveStatus::Contradiction);
}

TEST(ArcSolver, CenterAndB2) {
    // Центр (0,0), старт (10,0), раскрытие 90° против часовой → конец (0,10).
    Arc arc;
    arc.i = given(0.0);
    arc.k = given(0.0);
    arc.b2 = given(90.0);
    arc.direction = contour::ArcDirection::CounterClockwise;
    auto r = solveArc(arc, startAt(10.0, 0.0));
    EXPECT_EQ(r.status, ArcSolveStatus::Solved);
    EXPECT_NEAR(r.end.x, 0.0, 0.0001);
    EXPECT_NEAR(r.end.z, 10.0, 0.0001);
    EXPECT_NEAR(r.radius, 10.0, 0.0001);
}

TEST(ArcSolver, CenterAndB2Clockwise) {
    // Тот же центр и старт, но по часовой: конец (0,-10).
    Arc arc;
    arc.i = given(0.0);
    arc.k = given(0.0);
    arc.b2 = given(90.0);
    arc.direction = contour::ArcDirection::Clockwise;
    auto r = solveArc(arc, startAt(10.0, 0.0));
    EXPECT_EQ(r.status, ArcSolveStatus::Solved);
    EXPECT_NEAR(r.end.x, 0.0, 0.0001);
    EXPECT_NEAR(r.end.z, -10.0, 0.0001);
}

TEST(ArcSolver, CenterAndB2RadiusMismatch) {
    // Радиус не согласуется с расстоянием центр→старт.
    Arc arc;
    arc.i = given(0.0);
    arc.k = given(0.0);
    arc.b2 = given(90.0);
    arc.radius = given(25.0);   // реальный радиус 10
    auto r = solveArc(arc, startAt(10.0, 0.0));
    EXPECT_EQ(r.status, ArcSolveStatus::Contradiction);
}
