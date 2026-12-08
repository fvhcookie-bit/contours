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

constexpr double kPi = 3.14159265358979323846;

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

// --- Воспроизводящие тесты находок аудита 2026-12-07 (F-01, F-03). ---

// F-01: корни пересечения строятся вдоль единичного направления линии, стык
// проверяется на обоих носителях до возврата результата. Контрольный пример:
// дуга (15,0)→(10,-5) с центром (10,0) CCW, линия до (17,-5), R1 справа, T5.
// Смещённый стык (14.472135955,-4) после переноса T5 — на Z=-3.
TEST(ToolPathTest, ArcToLineJoinStaysOnBothCarriers) {
    const auto stock = std::vector<ProfilePart>{
        arc({15, 0}, {10, -5}, {10, 0}, 5, ArcDirection::CounterClockwise, 1, 90),
        line({10, -5}, {17, -5}, 2)};
    std::vector<ProfilePart> path;
    std::size_t failed = 0;
    ASSERT_TRUE(contour::toolPath(stock, 1, false, 5, path, failed));
    ASSERT_EQ(path.size(), 2u);
    // Дуга: радиус 6, конец — стык.
    EXPECT_DOUBLE_EQ(path[0].radius, 6);
    EXPECT_NEAR(path[0].end.x, 14.472135955, 1e-8);
    EXPECT_NEAR(path[0].end.z, -3, 1e-12);
    // Линия лежит на Z=-3 от стыка до (17,-3).
    EXPECT_NEAR(path[1].start.x, 14.472135955, 1e-8);
    EXPECT_NEAR(path[1].start.z, -3, 1e-12);
    EXPECT_NEAR(path[1].end.x, 17, 1e-12);
    EXPECT_NEAR(path[1].end.z, -3, 1e-12);
}

// F-01, граница: правильный стык за концом линии — недопустимая геометрия,
// ошибка с указанием источника и пустым результатом.
TEST(ToolPathTest, JoinBeyondLineEndIsRejected) {
    const auto stock = std::vector<ProfilePart>{
        arc({15, 0}, {10, -5}, {10, 0}, 5, ArcDirection::CounterClockwise, 1, 90),
        line({10, -5}, {11, -5}, 2)};
    std::vector<ProfilePart> path;
    std::size_t failed = 0;
    EXPECT_FALSE(contour::toolPath(stock, 1, false, 5, path, failed));
    EXPECT_EQ(failed, 2u);
    EXPECT_TRUE(path.empty());
}

// F-01, регрессия: обратный порядок (линия→дуга) с заменой стороны даёт ту
// же геометрию, обращённую по времени.
TEST(ToolPathTest, LineToArcJoinOnSwappedSideMatchesReversedGeometry) {
    const auto stock =
        std::vector<ProfilePart>{line({17, -5}, {10, -5}, 1), arc({10, -5}, {15, 0}, {10, 0}, 5,
                                                                  ArcDirection::Clockwise, 2, 90)};
    std::vector<ProfilePart> path;
    std::size_t failed = 0;
    ASSERT_TRUE(contour::toolPath(stock, 1, true, 5, path, failed));
    ASSERT_EQ(path.size(), 2u);
    EXPECT_NEAR(path[0].start.x, 17, 1e-12);
    EXPECT_NEAR(path[0].start.z, -3, 1e-12);
    EXPECT_NEAR(path[0].end.x, 14.472135955, 1e-8);
    EXPECT_NEAR(path[0].end.z, -3, 1e-12);
    EXPECT_DOUBLE_EQ(path[1].radius, 6);
    EXPECT_NEAR(path[1].end.x, 16, 1e-12);
    EXPECT_NEAR(path[1].end.z, 1, 1e-12);
}

// F-03: параллельность носителей — по нормированным направлениям, а не по
// абсолютному порогу на cross product коротких отрезков. Пример аудита:
// (10,0)→(10.00009,0)→(10.00009,-0.00009), R0.00004, справа, T5.
TEST(ToolPathTest, ShortPerpendicularCornerIsNotMistakenForParallel) {
    const auto stock = std::vector<ProfilePart>{line({10, 0}, {10.00009, 0}, 1),
                                                line({10.00009, 0}, {10.00009, -0.00009}, 2)};
    std::vector<ProfilePart> path;
    std::size_t failed = 0;
    ASSERT_TRUE(contour::toolPath(stock, 0.00004, false, 5, path, failed));
    ASSERT_EQ(path.size(), 2u);
    // Обе линии направлены вперёд, стык (10.00013, 0.00008) после T5.
    EXPECT_NEAR(path[0].start.x, 10, 1e-12);
    EXPECT_NEAR(path[0].start.z, 0.00008, 1e-15);
    EXPECT_NEAR(path[0].end.x, 10.00013, 1e-12);
    EXPECT_NEAR(path[0].end.z, 0.00008, 1e-15);
    EXPECT_NEAR(path[1].start.x, 10.00013, 1e-12);
    EXPECT_NEAR(path[1].start.z, 0.00008, 1e-15);
    EXPECT_NEAR(path[1].end.x, 10.00013, 1e-12);
    EXPECT_NEAR(path[1].end.z, -0.00005, 1e-15);
}

// --- Переходы на дугах при коррекции на радиус пластины (D-053, D-045). ---

TEST(ToolPathTest, ArcFilletProfileJoinsLieOnBothCarriers) {
    // Профиль скругления дуга→отрезок (эталон ArcToLineRoundEtalon): дуга R5
    // CCW, филлет R1 вокруг (−√35, −1), прямая на z = 0.
    const double sqrt35 = std::sqrt(35.0);
    const double removed = std::atan(1 / sqrt35) * 180 / kPi;
    const double tinX = -5.0 * sqrt35 / 6.0, tinZ = -5.0 / 6.0;
    const std::vector<ProfilePart> stock = {
        arc({5, 0}, {tinX, tinZ}, {0, 0}, 5, ArcDirection::CounterClockwise, 1, 180 - removed),
        arc({tinX, tinZ}, {-sqrt35, 0}, {-sqrt35, -1}, 1, ArcDirection::Clockwise, 2, 90 - removed),
        line({-sqrt35, 0}, {-9, 0}, 3)};
    std::vector<ProfilePart> path;
    std::size_t failed = 0;

    ASSERT_TRUE(contour::toolPath(stock, 0.5, false, 5, path, failed));
    ASSERT_EQ(path.size(), 3u);
    // Радиусы смещённых участков: дуга наружу 5.5, филлет внутрь 0.5.
    EXPECT_DOUBLE_EQ(path[0].radius, 5.5);
    EXPECT_DOUBLE_EQ(path[1].radius, 0.5);
    // Стык дуга↔филлет: касание окружностей 5.5 и 0.5 вокруг центров на
    // расстоянии 6 — точка на линии центров; плюс сдвиг T5 на (0, +R).
    const double joinX = -5.5 * sqrt35 / 6.0, joinZ = -5.5 / 6.0 + 0.5;
    EXPECT_NEAR(path[0].end.x, joinX, 1e-9);
    EXPECT_NEAR(path[0].end.z, joinZ, 1e-9);
    EXPECT_NEAR(path[1].start.x, joinX, 1e-9);
    EXPECT_NEAR(path[1].start.z, joinZ, 1e-9);
    // Стык на носителе дуги: на окружности R5.5 вокруг (0, 0) — в координатах
    // пути центра (без сдвига условной вершины T5 на (0, +R)).
    EXPECT_NEAR(std::hypot(path[0].end.x, path[0].end.z - 0.5), 5.5, 1e-9);
    // Стык филлет↔прямая и конец траектории.
    EXPECT_NEAR(path[1].end.x, -sqrt35, 1e-9);
    EXPECT_NEAR(path[1].end.z, 0.0, 1e-9);
    EXPECT_NEAR(path[2].start.x, -sqrt35, 1e-9);
    EXPECT_NEAR(path[2].start.z, 0.0, 1e-9);
    EXPECT_NEAR(path[2].end.x, -9.0, 1e-9);
    EXPECT_NEAR(path[2].end.z, 0.0, 1e-9);
}
