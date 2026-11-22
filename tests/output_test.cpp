// Тесты форматирования решённой части контура по правилам D-009.
#include <gtest/gtest.h>

#include "core/output.h"

using contour::AppendResult;
using contour::Contour;
using contour::Element;
using contour::ElementKind;
using contour::Field;
using contour::FieldState;
using contour::formatContour;

namespace {

Field given(double value) {
    Field field;
    field.value = value;
    field.state = FieldState::Given;
    return field;
}

Element point(double x, double z) {
    Element block;
    block.kind = ElementKind::Point;
    block.x = given(x);
    block.z = given(z);
    return block;
}

Element lineToEnd(double x, double z) {
    Element block;
    block.kind = ElementKind::Line;
    block.x = given(x);
    block.z = given(z);
    return block;
}

}  // namespace

TEST(Output, Example1Chain) {
    Contour contour;
    ASSERT_EQ(contour.append(point(40.0, 0.0)), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(30.0, -10.0)), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(20.0, -15.0)), AppendResult::Ok);

    const auto output = formatContour(contour);
    ASSERT_EQ(output.size(), 3u);
    EXPECT_EQ(output.at(0), "P1 - X40.000 Z0.000");
    EXPECT_EQ(output.at(1), "P2 - X30.000 Z-10.000");
    EXPECT_EQ(output.at(2), "P3 - X20.000 Z-15.000");
}

TEST(Output, Example2Arc) {
    Contour contour;
    ASSERT_EQ(contour.append(point(20.0, 0.0)), AppendResult::Ok);

    Element arc;
    arc.kind = ElementKind::Arc;
    arc.x = given(20.0);
    arc.z = given(-20.0);
    arc.radius = given(10.0);
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);

    const auto output = formatContour(contour);
    ASSERT_EQ(output.size(), 2u);
    EXPECT_EQ(output.at(0), "P1 - X20.000 Z0.000");
    EXPECT_EQ(output.at(1), "R2 - X20.000 Z-20.000 R10.000");
}

TEST(Output, ScalesXCoordinatesButNotArcRadius) {
    Contour contour;
    ASSERT_EQ(contour.append(point(2.0, 0.0)), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(4.0, -1.0)), AppendResult::Ok);

    const auto output = formatContour(contour, 2.0);
    ASSERT_EQ(output.size(), 2u);
    EXPECT_EQ(output.at(0), "P1 - X4.000 Z0.000");
    EXPECT_EQ(output.at(1), "P2 - X8.000 Z-1.000");

    Contour arcContour;
    ASSERT_EQ(arcContour.append(point(2.0, 0.0)), AppendResult::Ok);
    Element arc;
    arc.kind = ElementKind::Arc;
    arc.x = given(2.0);
    arc.z = given(-2.0);
    arc.radius = given(1.0);
    ASSERT_EQ(arcContour.append(arc), AppendResult::Ok);
    EXPECT_EQ(formatContour(arcContour, 2.0).at(1), "R2 - X4.000 Z-2.000 R1.000");
}

TEST(Output, PartialWhenUnderdetermined) {
    Contour contour;
    ASSERT_EQ(contour.append(point(10.0, 0.0)), AppendResult::Ok);

    Element line;
    line.kind = ElementKind::Line;
    line.line.length = given(15.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);

    const auto output = formatContour(contour);
    ASSERT_EQ(output.size(), 1u);
    EXPECT_EQ(output.at(0), "P1 - X10.000 Z0.000");
}

TEST(Output, StopsBeforeMultiple) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element arc;
    arc.kind = ElementKind::Arc;
    arc.x = given(20.0);
    arc.z = given(0.0);
    arc.radius = given(15.0);
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);

    const auto output = formatContour(contour);
    ASSERT_EQ(output.size(), 1u);
    EXPECT_EQ(output.at(0), "P1 - X0.000 Z0.000");
}

TEST(Output, EmptyContour) {
    const Contour contour;
    EXPECT_TRUE(formatContour(contour).empty());
}

TEST(Output, NumberFormatting) {
    Contour contour;
    ASSERT_EQ(contour.append(point(10.0, 0.0)), AppendResult::Ok);

    Element line;
    line.kind = ElementKind::Line;
    line.line.length = given(20.0);
    line.line.a1 = given(30.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);

    const auto output = formatContour(contour);
    ASSERT_EQ(output.size(), 2u);
    EXPECT_EQ(output.at(0), "P1 - X10.000 Z0.000");
    EXPECT_EQ(output.at(1), "P2 - X20.000 Z17.321");
}
