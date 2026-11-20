// Тесты единой модели блока и определения его решённости (D-020, D-021).
#include <gtest/gtest.h>

#include "core/element.h"

using contour::ArcDirection;
using contour::Element;
using contour::ElementKind;
using contour::elementSolved;
using contour::FieldState;

TEST(Element, PointByDefaultIsUnset) {
    Element block;

    EXPECT_EQ(block.kind, ElementKind::Point);
    EXPECT_EQ(block.x.state, FieldState::Unset);
    EXPECT_EQ(block.z.state, FieldState::Unset);
    EXPECT_EQ(block.radius.state, FieldState::Unset);
    EXPECT_FALSE(elementSolved(block));
}

TEST(Element, LineFieldsIndependent) {
    Element block;
    block.kind = ElementKind::Line;
    block.line.length = {12.0, FieldState::Given};
    block.line.a1 = {30.0, FieldState::Given};

    EXPECT_EQ(block.line.length.state, FieldState::Given);
    EXPECT_EQ(block.line.a1.state, FieldState::Given);
    EXPECT_EQ(block.x.state, FieldState::Unset);
    EXPECT_EQ(block.z.state, FieldState::Unset);
    EXPECT_FALSE(elementSolved(block));
}

TEST(Element, ArcDefaults) {
    Element block;
    block.kind = ElementKind::Arc;

    EXPECT_EQ(block.arc.direction, ArcDirection::CounterClockwise);
    EXPECT_EQ(block.arc.b1.state, FieldState::Unset);
    EXPECT_EQ(block.arc.b2.state, FieldState::Unset);
}

TEST(Element, NotSolvedWhenBothUnset) {
    Element block;

    EXPECT_FALSE(elementSolved(block));
}

TEST(Element, NotSolvedWhenOneCoordinateGiven) {
    Element block;
    block.x.state = FieldState::Given;

    EXPECT_FALSE(elementSolved(block));
}

TEST(Element, SolvedWhenBothCoordinatesGiven) {
    Element block;
    block.x.state = FieldState::Given;
    block.z.state = FieldState::Given;

    EXPECT_TRUE(elementSolved(block));
}

TEST(Element, ComputedCountsAsSolved) {
    Element block;
    block.x.state = FieldState::Computed;
    block.z.state = FieldState::Computed;

    EXPECT_TRUE(elementSolved(block));
}
