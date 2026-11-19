// Тесты единой модели блока и определения его решённости (D-020, D-021).
#include <gtest/gtest.h>

#include "core/block.h"

using contour::ArcDirection;
using contour::Block;
using contour::BlockKind;
using contour::FieldState;
using contour::blockSolved;

TEST(Block, PointByDefaultIsUnset) {
    Block block;

    EXPECT_EQ(block.kind, BlockKind::Point);
    EXPECT_EQ(block.x.state, FieldState::Unset);
    EXPECT_EQ(block.z.state, FieldState::Unset);
    EXPECT_EQ(block.radius.state, FieldState::Unset);
    EXPECT_FALSE(blockSolved(block));
}

TEST(Block, LineFieldsIndependent) {
    Block block;
    block.kind = BlockKind::Line;
    block.line.length = {12.0, FieldState::Given};
    block.line.a1 = {30.0, FieldState::Given};

    EXPECT_EQ(block.line.length.state, FieldState::Given);
    EXPECT_EQ(block.line.a1.state, FieldState::Given);
    EXPECT_EQ(block.x.state, FieldState::Unset);
    EXPECT_EQ(block.z.state, FieldState::Unset);
    EXPECT_FALSE(blockSolved(block));
}

TEST(Block, ArcDefaults) {
    Block block;
    block.kind = BlockKind::Arc;

    EXPECT_EQ(block.arc.direction, ArcDirection::CounterClockwise);
    EXPECT_EQ(block.arc.b1.state, FieldState::Unset);
    EXPECT_EQ(block.arc.b2.state, FieldState::Unset);
}

TEST(Block, NotSolvedWhenBothUnset) {
    Block block;

    EXPECT_FALSE(blockSolved(block));
}

TEST(Block, NotSolvedWhenOneCoordinateGiven) {
    Block block;
    block.x.state = FieldState::Given;

    EXPECT_FALSE(blockSolved(block));
}

TEST(Block, SolvedWhenBothCoordinatesGiven) {
    Block block;
    block.x.state = FieldState::Given;
    block.z.state = FieldState::Given;

    EXPECT_TRUE(blockSolved(block));
}

TEST(Block, ComputedCountsAsSolved) {
    Block block;
    block.x.state = FieldState::Computed;
    block.z.state = FieldState::Computed;

    EXPECT_TRUE(blockSolved(block));
}
