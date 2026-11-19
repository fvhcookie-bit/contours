// Тесты решателя линии на единой модели блока (D-020, D-021).
#include <gtest/gtest.h>

#include "core/block_line_solver.h"

#include <cmath>

using contour::Block;
using contour::BlockKind;
using contour::BlockLineContext;
using contour::BlockSolveStatus;
using contour::Field;
using contour::FieldState;
using contour::Point;
using contour::nearlyEqual;
using contour::solveBlockLine;

namespace {

Field given(double value) {
    Field field;
    field.value = value;
    field.state = FieldState::Given;
    return field;
}

BlockLineContext startAt(double x, double z) {
    BlockLineContext context;
    context.start = Point{x, z};
    return context;
}

}  // namespace

TEST(BlockLine, EndPointGiven) {
    Block block;
    block.kind = BlockKind::Line;
    block.x = given(30.0);
    block.z = given(-10.0);

    const auto result = solveBlockLine(block, startAt(40.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Solved);
    EXPECT_TRUE(nearlyEqual(result.end, Point{30.0, -10.0}));
}

TEST(BlockLine, LengthAndAngleA1) {
    Block block;
    block.kind = BlockKind::Line;
    block.line.length = given(20.0);
    block.line.a1 = given(30.0);

    const auto result = solveBlockLine(block, startAt(10.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Solved);
    EXPECT_NEAR(result.end.x, 20.0, 0.0001);
    EXPECT_NEAR(result.end.z, 17.3205, 0.0001);
}

TEST(BlockLine, UnderdeterminedWithoutData) {
    Block block;

    const auto result = solveBlockLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Underdetermined);
}

TEST(BlockLine, OneCoordinateAndLengthGivesTwoSolutions) {
    Block block;
    block.kind = BlockKind::Line;
    block.x = given(20.0);
    block.line.length = given(20.0);

    const auto result = solveBlockLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Multiple);
    ASSERT_EQ(result.solutions.size(), 2u);
}

TEST(BlockLine, ContradictionWhenLengthCannotReach) {
    Block block;
    block.kind = BlockKind::Line;
    block.x = given(30.0);
    block.line.length = given(20.0);

    const auto result = solveBlockLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Contradiction);
}

TEST(BlockLine, BothA1AndA2IsContradiction) {
    Block block;
    block.kind = BlockKind::Line;
    block.line.a1 = given(30.0);
    block.line.a2 = given(10.0);

    const auto result = solveBlockLine(block, startAt(0.0, 0.0));
    EXPECT_EQ(result.status, BlockSolveStatus::Contradiction);
}
