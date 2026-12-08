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
    EXPECT_EQ(result.status, SolveStatus::Multiple);
    ASSERT_EQ(result.solutions.size(), 2u);
    EXPECT_NEAR(result.solutions[0].x, 20.0, 0.0001);
    EXPECT_NEAR(result.solutions[0].z, 17.3205, 0.0001);
    EXPECT_NEAR(result.solutions[1].x, 0.0, 0.0001);
    EXPECT_NEAR(result.solutions[1].z, -17.3205, 0.0001);
}

TEST(Line, FullySpecifiedEndpointFiltersLengthAndAngle) {
    Element block;
    block.kind = ElementKind::Line;
    block.x = given(0.0);
    block.z = given(-20.0);
    block.line.length = given(20.0);
    block.line.a1 = given(0.0);

    const auto result = solveLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.end, Point{0.0, -20.0}));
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

// --- Тестовая сетка по аудиту 2026-11-22 (шаг 1 плана фиксов). ---

TEST(Line, NegativeLengthWithAngleIsContradiction) {
    // Аудит 2026-11-22, S11 (Н5): длина + угол с L=−10 — сейчас направление
    // молча разворачивается (Solved, конец (0,−10)); должно быть
    // Contradiction (длина ≤ 0 — недопустимый ввод, как в ветке «одна
    // координата + длина» и в tailItemOf каскада). Включается в шаге 3
    // плана фиксов (исправление Н5).
    Element block;
    block.kind = ElementKind::Line;
    block.line.length = given(-10.0);
    block.line.a1 = given(0.0);

    const auto result = solveLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Contradiction);
}

TEST(Line, AxisAngleWithForeignXIsContradiction) {
    // Аудит 2026-11-22, S12 (Н3): a1=0 (вдоль Z) + заданный X=5 при
    // start.x=0 — координата не совпадает с началом → противоречие
    // (D-031: якорь-прямая «угол вдоль оси + перпендикулярная
    // координата»).
    Element block;
    block.kind = ElementKind::Line;
    block.line.a1 = given(0.0);
    block.x = given(5.0);

    const auto result = solveLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Contradiction);
}

TEST(Line, AxisAngleWithMatchingXUnderdetermined) {
    // Аудит 2026-11-22, S13 (Н3): a1=0 + X=0 (совпадает с началом) —
    // координата избыточна (линия вдоль Z не меняет X) → «мало данных».
    Element block;
    block.kind = ElementKind::Line;
    block.line.a1 = given(0.0);
    block.x = given(0.0);

    const auto result = solveLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Underdetermined);
}

// --- F-02 (аудит 2026-12-07): согласованность длины и координат в решателе. ---

TEST(Line, ContradictoryLengthWithBothCoordinatesIsRejected) {
    // Контрольный пример аудита F-02: точка (5,0), линия до (5,-10)
    // с заданной длиной 99 — противоречие, а не молчаливый сброс длины.
    Element block;
    block.kind = ElementKind::Line;
    block.x = given(5.0);
    block.z = given(-10.0);
    block.line.length = given(99.0);

    const auto result = solveLine(block, startAt(5.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Contradiction);
}

TEST(Line, ConsistentLengthWithBothCoordinatesSolves) {
    Element block;
    block.kind = ElementKind::Line;
    block.x = given(5.0);
    block.z = given(-10.0);
    block.line.length = given(10.0);

    const auto result = solveLine(block, startAt(5.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.end, Point{5.0, -10.0}));
}

TEST(Line, LengthWithinStorageToleranceIsConsistent) {
    // Граница допуска D-002 (0.00001 мм): 9e-6 — согласовано.
    Element block;
    block.kind = ElementKind::Line;
    block.x = given(5.0);
    block.z = given(-10.0);
    block.line.length = given(10.000009);

    const auto result = solveLine(block, startAt(5.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
}

TEST(Line, LengthBeyondStorageToleranceIsContradiction) {
    // 1.1e-5 за допуском D-002 — противоречие.
    Element block;
    block.kind = ElementKind::Line;
    block.x = given(5.0);
    block.z = given(-10.0);
    block.line.length = given(10.000011);

    const auto result = solveLine(block, startAt(5.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Contradiction);
}

TEST(Line, AngleAndCoordinateWithInconsistentLengthIsContradiction) {
    // a1=90° (вдоль X) + X=5 задаёт длину 5; заданная 99 противоречит.
    Element block;
    block.kind = ElementKind::Line;
    block.line.a1 = given(90.0);
    block.x = given(5.0);
    block.line.length = given(99.0);

    const auto result = solveLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Contradiction);
}

TEST(Line, AngleAndCoordinateWithConsistentLengthSolves) {
    Element block;
    block.kind = ElementKind::Line;
    block.line.a1 = given(90.0);
    block.x = given(5.0);
    block.line.length = given(5.0);

    const auto result = solveLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, SolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.end, Point{5.0, 0.0}));
}
