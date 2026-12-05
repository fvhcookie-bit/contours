#include "core/tool_path.h"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

namespace {

using contour::ArcDirection;
using contour::ElementKind;
using contour::FieldState;
using contour::Point;
using contour::ProfilePart;

ProfilePart line(Point start, Point end, std::size_t source) {
    ProfilePart part{};
    part.kind = ElementKind::Line;
    part.start = start;
    part.end = end;
    part.source = source;
    return part;
}

ProfilePart arc(Point start, Point end, Point center, double radius, ArcDirection direction,
                std::size_t source, double degrees) {
    ProfilePart part{};
    part.kind = ElementKind::Arc;
    part.start = start;
    part.end = end;
    part.radius = radius;
    part.source = source;
    part.arc.i = {center.x, FieldState::Given};
    part.arc.k = {center.z, FieldState::Given};
    part.arc.b2 = {degrees, FieldState::Given};
    part.arc.direction = direction;
    return part;
}

TEST(ToolPathTest, OffsetsEndpointsAlongLineNormalAndPreservesSources) {
    const std::vector<ProfilePart> stock = {line({0, 0}, {10, 0}, 4)};
    std::vector<ProfilePart> path;
    std::size_t failed = 99;

    ASSERT_TRUE(contour::toolPath(stock, 2, false, 5, path, failed));
    ASSERT_EQ(path.size(), 1u);
    EXPECT_EQ(path[0].source, 4u);
    EXPECT_DOUBLE_EQ(path[0].start.x, 0);
    EXPECT_DOUBLE_EQ(path[0].start.z, 4);
    EXPECT_DOUBLE_EQ(path[0].end.x, 10);
    EXPECT_DOUBLE_EQ(path[0].end.z, 4);
}

TEST(ToolPathTest, ClockwiseAndCounterClockwiseArcsAdjustRadiusOnOppositeSides) {
    const auto ccw = arc({5, 0}, {0, -5}, {0, 0}, 5, ArcDirection::CounterClockwise, 1, 90);
    const auto cw = arc({5, 0}, {0, 5}, {0, 0}, 5, ArcDirection::Clockwise, 2, 90);
    std::vector<ProfilePart> path;
    std::size_t failed = 0;

    ASSERT_TRUE(contour::toolPath({ccw}, 1, true, 5, path, failed));
    ASSERT_EQ(path.size(), 1u);
    EXPECT_DOUBLE_EQ(path[0].radius, 4);
    ASSERT_TRUE(contour::toolPath({cw}, 1, true, 5, path, failed));
    ASSERT_EQ(path.size(), 1u);
    EXPECT_DOUBLE_EQ(path[0].radius, 6);
}

TEST(ToolPathTest, ReversingProfileAndSwitchingSideKeepsPhysicalOffset) {
    const std::vector<ProfilePart> forward = {line({0, 0}, {10, 0}, 3)};
    const std::vector<ProfilePart> reverse = {line({10, 0}, {0, 0}, 3)};
    std::vector<ProfilePart> a, b;
    std::size_t failed = 0;

    ASSERT_TRUE(contour::toolPath(forward, 1, true, 5, a, failed));
    ASSERT_TRUE(contour::toolPath(reverse, 1, false, 5, b, failed));
    ASSERT_EQ(a.size(), 1u);
    ASSERT_EQ(b.size(), 1u);
    EXPECT_DOUBLE_EQ(a[0].start.z, b[0].end.z);
    EXPECT_DOUBLE_EQ(a[0].end.z, b[0].start.z);
    EXPECT_DOUBLE_EQ(a[0].start.x, b[0].end.x);
}

TEST(ToolPathTest, T3UsesNegativeXAndZTipTranslation) {
    const std::vector<ProfilePart> stock = {line({20, -5}, {20, -10}, 7)};
    std::vector<ProfilePart> path;
    std::size_t failed = 0;

    ASSERT_TRUE(contour::toolPath(stock, 0.5, false, 3, path, failed));
    ASSERT_EQ(path.size(), 1u);
    EXPECT_NEAR(path[0].start.x, 20.0, 1e-12);
    EXPECT_NEAR(path[0].start.z, -5.5, 1e-12);
    EXPECT_NEAR(path[0].end.x, 20.0, 1e-12);
    EXPECT_NEAR(path[0].end.z, -10.5, 1e-12);
}

TEST(ToolPathTest, ZeroRadiusIsExactIdentity) {
    const auto stock = std::vector<ProfilePart>{line({1, 2}, {3, 4}, 11)};
    std::vector<ProfilePart> path;
    std::size_t failed = 0;

    ASSERT_TRUE(contour::toolPath(stock, 0, true, 3, path, failed));
    ASSERT_EQ(path.size(), stock.size());
    EXPECT_EQ(path[0].source, stock[0].source);
    EXPECT_DOUBLE_EQ(path[0].start.x, stock[0].start.x);
    EXPECT_DOUBLE_EQ(path[0].end.z, stock[0].end.z);
}

}  // namespace

TEST(ToolPathTest, StartMarkerFollowsToolAndTangentArcStaysConnected) {
    ProfilePart marker{};
    marker.kind = ElementKind::Point;
    marker.start = marker.end = {5, 5};
    const auto straight = line({5, 5}, {5, 0}, 1);
    const auto bend = arc({5, 0}, {0, -5}, {0, 0}, 5, ArcDirection::CounterClockwise, 2, 90);
    std::vector<ProfilePart> path;
    std::size_t failed = 0;
    ASSERT_TRUE(contour::toolPath({marker, straight, bend}, 1, false, 3, path, failed));
    ASSERT_EQ(path.size(), 3u);
    EXPECT_EQ(path[0].kind, ElementKind::Point);
    EXPECT_DOUBLE_EQ(path[0].end.x, 5);
    EXPECT_DOUBLE_EQ(path[0].end.z, 4);
    EXPECT_DOUBLE_EQ(path[1].end.x, path[2].start.x);
    EXPECT_DOUBLE_EQ(path[1].end.z, path[2].start.z);
    EXPECT_DOUBLE_EQ(path[2].radius, 6);
    EXPECT_FALSE(contour::toolPath({marker}, 1, false, 3, path, failed));
    EXPECT_TRUE(path.empty());
}

TEST(ToolPathTest, OutsideCornerExtendsBothLinesWithoutAddingArc) {
    const auto face = line({0, 0}, {10, 0}, 1);
    const auto cylinder = line({10, 0}, {10, -5}, 2);
    std::vector<ProfilePart> path;
    std::size_t failed = 0;
    ASSERT_TRUE(contour::toolPath({face, cylinder}, 1, false, 3, path, failed));
    ASSERT_EQ(path.size(), 2u);
    for (const auto &part : path)
        EXPECT_EQ(part.kind, ElementKind::Line);
    EXPECT_DOUBLE_EQ(path.front().end.x, 10);
    EXPECT_DOUBLE_EQ(path.front().end.z, 0);
    EXPECT_DOUBLE_EQ(path.back().start.x, 10);
    EXPECT_DOUBLE_EQ(path.back().start.z, 0);
    EXPECT_FALSE(contour::toolPath({face, cylinder}, 6, true, 3, path, failed));
    EXPECT_TRUE(path.empty());
}
