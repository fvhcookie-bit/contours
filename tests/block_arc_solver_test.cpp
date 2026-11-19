// Тесты решателя дуги на единой модели блока (D-020, D-021).
#include <gtest/gtest.h>

#include "core/block_arc_solver.h"

using contour::ArcDirection;
using contour::Block;
using contour::BlockArcContext;
using contour::BlockKind;
using contour::BlockSolveStatus;
using contour::Field;
using contour::FieldState;
using contour::Point;
using contour::nearlyEqual;
using contour::solveBlockArc;

namespace {

Field given(double value) {
    Field field;
    field.value = value;
    field.state = FieldState::Given;
    return field;
}

BlockArcContext startAt(double x, double z) {
    BlockArcContext context;
    context.start = Point{x, z};
    return context;
}

}  // namespace

TEST(BlockArc, EndPointAndRadiusHalfCircle) {
    Block block;
    block.kind = BlockKind::Arc;
    block.x = given(20.0);
    block.z = given(-20.0);
    block.radius = given(10.0);

    const auto result = solveBlockArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.center, Point{20.0, -10.0}));
    EXPECT_DOUBLE_EQ(result.radius, 10.0);
}

TEST(BlockArc, EndPointAndRadiusImpossible) {
    Block block;
    block.kind = BlockKind::Arc;
    block.x = given(20.0);
    block.z = given(0.0);
    block.radius = given(8.0);

    const auto result = solveBlockArc(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Contradiction);
}

TEST(BlockArc, EndPointAndRadiusMultiple) {
    Block block;
    block.kind = BlockKind::Arc;
    block.x = given(20.0);
    block.z = given(0.0);
    block.radius = given(15.0);

    const auto result = solveBlockArc(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Multiple);
}

TEST(BlockArc, EndPointAndCenter) {
    Block block;
    block.kind = BlockKind::Arc;
    block.x = given(20.0);
    block.z = given(-20.0);
    block.arc.i = given(20.0);
    block.arc.k = given(-10.0);

    const auto result = solveBlockArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.center, Point{20.0, -10.0}));
    EXPECT_NEAR(result.radius, 10.0, 0.0001);
}

TEST(BlockArc, EndPointAndCenterContradiction) {
    Block block;
    block.kind = BlockKind::Arc;
    block.x = given(20.0);
    block.z = given(-20.0);
    block.arc.i = given(40.0);
    block.arc.k = given(-5.0);

    const auto result = solveBlockArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Contradiction);
}

TEST(BlockArc, CenterAndRadiusUnderdetermined) {
    Block block;
    block.kind = BlockKind::Arc;
    block.arc.i = given(20.0);
    block.arc.k = given(-10.0);
    block.radius = given(10.0);

    const auto result = solveBlockArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Underdetermined);
}

TEST(BlockArc, FullCircle) {
    Block block;
    block.kind = BlockKind::Arc;
    block.x = given(20.0);
    block.z = given(0.0);
    block.arc.i = given(20.0);
    block.arc.k = given(-10.0);
    block.radius = given(10.0);

    const auto result = solveBlockArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.center, Point{20.0, -10.0}));
    EXPECT_TRUE(nearlyEqual(result.end, Point{20.0, 0.0}));
    EXPECT_NEAR(result.radius, 10.0, 0.0001);
}

TEST(BlockArc, FullCircleRadiusMismatch) {
    Block block;
    block.kind = BlockKind::Arc;
    block.x = given(20.0);
    block.z = given(0.0);
    block.arc.i = given(20.0);
    block.arc.k = given(-10.0);
    block.radius = given(25.0);

    const auto result = solveBlockArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Contradiction);
}

TEST(BlockArc, CenterAndB2) {
    Block block;
    block.kind = BlockKind::Arc;
    block.arc.i = given(0.0);
    block.arc.k = given(0.0);
    block.arc.b2 = given(90.0);
    block.arc.direction = ArcDirection::CounterClockwise;

    const auto result = solveBlockArc(block, startAt(10.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Solved);
    EXPECT_NEAR(result.end.x, 0.0, 0.0001);
    EXPECT_NEAR(result.end.z, 10.0, 0.0001);
    EXPECT_NEAR(result.radius, 10.0, 0.0001);
}

TEST(BlockArc, CenterAndB2Clockwise) {
    Block block;
    block.kind = BlockKind::Arc;
    block.arc.i = given(0.0);
    block.arc.k = given(0.0);
    block.arc.b2 = given(90.0);
    block.arc.direction = ArcDirection::Clockwise;

    const auto result = solveBlockArc(block, startAt(10.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Solved);
    EXPECT_NEAR(result.end.x, 0.0, 0.0001);
    EXPECT_NEAR(result.end.z, -10.0, 0.0001);
}

TEST(BlockArc, CenterAndB2RadiusMismatch) {
    Block block;
    block.kind = BlockKind::Arc;
    block.arc.i = given(0.0);
    block.arc.k = given(0.0);
    block.arc.b2 = given(90.0);
    block.radius = given(25.0);

    const auto result = solveBlockArc(block, startAt(10.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Contradiction);
}

TEST(BlockArc, SolvedFillsCenterAndRadius) {
    Block block;
    block.kind = BlockKind::Arc;
    block.x = given(20.0);
    block.z = given(-20.0);
    block.arc.i = given(20.0);
    block.arc.k = given(-10.0);

    const auto result = solveBlockArc(block, startAt(20.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.center, Point{20.0, -10.0}));
    EXPECT_DOUBLE_EQ(result.radius, 10.0);
}

TEST(BlockArc, MultipleHasEmptySolutions) {
    Block block;
    block.kind = BlockKind::Arc;
    block.x = given(20.0);
    block.z = given(0.0);
    block.radius = given(15.0);

    const auto result = solveBlockArc(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Multiple);
    EXPECT_TRUE(result.solutions.empty());
}
