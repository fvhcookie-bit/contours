#include <gtest/gtest.h>

#include "core/allowance.h"

#include <cmath>
#include <initializer_list>

namespace {
using namespace contour;

std::vector<ProfilePart> polyline(std::initializer_list<Point> points) {
    const auto first = *points.begin();
    std::vector<ProfilePart> result{{ElementKind::Point, first, first, {}, 0, 0}};
    for (auto it = points.begin() + 1; it != points.end(); ++it) {
        result.push_back({ElementKind::Line, *(it - 1), *it, {}, 0, result.size()});
    }
    return result;
}

void expectPoint(Point actual, Point expected) {
    EXPECT_NEAR(actual.x, expected.x, kStorageTolerance);
    EXPECT_NEAR(actual.z, expected.z, kStorageTolerance);
}

constexpr Allowance original{AllowanceMode::Axes, 0, 0};

TEST(Allowance, TranslatedConeExtendsToBothOriginalZLimits) {
    // Internal X is a radius: X20.6 and X40.6 are 10.3 and 20.3 internally.
    const auto input = polyline({{10, 0}, {20, -10}});
    std::vector<Allowance> settings{original, {AllowanceMode::Axes, 0.2, 0.1}};
    std::vector<ProfilePart> result;
    std::size_t failed = 0;
    ASSERT_TRUE(offsetProfile(input, settings, result, failed));
    ASSERT_EQ(result.size(), input.size());
    expectPoint(result[0].end, {10.3, 0});
    expectPoint(result[1].start, {10.3, 0});
    expectPoint(result[1].end, {20.3, -10});
    expectPoint(input[1].end, {20, -10});
}

TEST(Allowance, TangentTranslationPreservesTheConeBetweenFixedZLimits) {
    const auto input = polyline({{10, 0}, {20, -10}});
    std::vector<ProfilePart> result;
    std::size_t failed = 0;
    ASSERT_TRUE(offsetProfile(input, {original, {AllowanceMode::Axes, 1, -1}}, result, failed));
    ASSERT_EQ(result.size(), input.size());
    expectPoint(result[1].start, input[1].start);
    expectPoint(result[1].end, input[1].end);
}

TEST(Allowance, ChamferAndCylinderBoundTheLocallyOffsetCone) {
    constexpr double radians = 3.14159265358979323846 / 180;
    const double slope = std::tan(-2.8555556 * radians);
    const double smallRadius = 12.5 + 56 * slope;
    const auto input =
        polyline({{0, 0}, {smallRadius - 2, 0}, {smallRadius, -2}, {12.5, -58}, {12.5, -61}});
    for (const auto mode : {AllowanceMode::Axes, AllowanceMode::Normal}) {
        SCOPED_TRACE(static_cast<int>(mode));
        std::vector<Allowance> settings(input.size(), original);
        // Traversal towards -Z places the outward normal on the right.
        settings[3] = {mode, mode == AllowanceMode::Axes ? 0.5 : -0.5, 0};
        const double interceptChange =
            mode == AllowanceMode::Axes ? 0.5 : 0.5 * std::hypot(1., slope);
        const double extraChamfer = interceptChange / (1 + slope);
        const Point start{smallRadius + extraChamfer, -2 - extraChamfer};
        const Point end{12.5, -58 - interceptChange / slope};

        std::size_t failed = 0;
        std::vector<ProfilePart> result;
        ASSERT_TRUE(offsetProfile(input, settings, result, failed));
        ASSERT_EQ(result.size(), input.size());
        expectPoint(result[2].end, start);
        expectPoint(result[3].start, start);
        expectPoint(result[3].end, end);
        expectPoint(result[4].start, end);
        expectPoint(result[4].end, {12.5, -61});
    }
}

TEST(Allowance, OppositeFacesKeepStockAndFreeCylinderEndsKeepZ) {
    const auto input = polyline({{10, 0}, {10, -5}, {12, -5}, {12, -20}, {10, -20}, {10, -25}});
    std::vector<Allowance> settings(input.size(), original);
    settings[2].z = 0.1;
    settings[4].z = -0.1;
    std::vector<ProfilePart> result;
    std::size_t failed = 0;
    ASSERT_TRUE(offsetProfile(input, settings, result, failed));
    ASSERT_EQ(result.size(), input.size());
    expectPoint(result.front().end, {10, 0});
    expectPoint(result[2].start, {10, -4.9});
    expectPoint(result[2].end, {12, -4.9});
    expectPoint(result[4].start, {12, -20.1});
    expectPoint(result[4].end, {10, -20.1});
    expectPoint(result.back().end, {10, -25});
}

TEST(Allowance, GlobalStockAddsMaterialOnBothFacesIndependentOfTraversal) {
    const auto forward = polyline({{0, 0}, {10, 0}, {10, -20}, {0, -20}});
    const auto backward = polyline({{0, -20}, {10, -20}, {10, 0}, {0, 0}});
    std::size_t failed = 0;
    std::vector<ProfilePart> outside, reversed;
    ASSERT_TRUE(offsetProfile(
        forward, std::vector<Allowance>(forward.size(), {AllowanceMode::StockRight, 0.2, 0.1}),
        outside, failed));
    ASSERT_TRUE(offsetProfile(
        backward, std::vector<Allowance>(backward.size(), {AllowanceMode::StockLeft, 0.2, 0.1}),
        reversed, failed));
    ASSERT_EQ(outside.size(), forward.size());
    ASSERT_EQ(reversed.size(), backward.size());
    expectPoint(outside[1].end, {10.2, 0.1});
    expectPoint(outside[2].end, {10.2, -20.1});
    EXPECT_NEAR(outside.front().end.z, 0.1, kStorageTolerance);
    EXPECT_NEAR(outside.back().end.z, -20.1, kStorageTolerance);
    for (std::size_t i = 0; i < outside.size(); ++i)
        expectPoint(outside[i].end, reversed[reversed.size() - 1 - i].end);
}

TEST(Allowance, ZeroAllowancePreservesArcAndItsSource) {
    auto input = polyline({{2, 1}, {1, 2}});
    auto &arc = input.back();
    arc.kind = ElementKind::Arc;
    arc.arc.i = {1, FieldState::Computed};
    arc.arc.k = {1, FieldState::Computed};
    arc.radius = 1;
    arc.arc.direction = ArcDirection::Clockwise;
    std::size_t failed = 0;
    std::vector<ProfilePart> result;
    ASSERT_TRUE(offsetProfile(input, {original, original}, result, failed));
    ASSERT_EQ(result.size(), input.size());
    EXPECT_EQ(result[1].source, arc.source);
    EXPECT_EQ(result[1].kind, arc.kind);
    EXPECT_EQ(result[1].arc.direction, arc.arc.direction);
    EXPECT_DOUBLE_EQ(result[1].arc.i.value, arc.arc.i.value);
    EXPECT_DOUBLE_EQ(result[1].arc.k.value, arc.arc.k.value);
    EXPECT_DOUBLE_EQ(result[1].radius, arc.radius);
    expectPoint(result[1].start, arc.start);
    expectPoint(result[1].end, arc.end);
}

TEST(Allowance, RejectsCollapsedOrReversedSection) {
    const auto input = polyline({{0, 0}, {0, 5}, {2, 5}, {2, 10}});
    for (const double radialShift : {-2., -3.}) {
        std::size_t failed = 0;
        std::vector<ProfilePart> result;
        std::vector<Allowance> settings(input.size(), original);
        settings[3].x = radialShift;
        EXPECT_FALSE(offsetProfile(input, settings, result, failed));
        EXPECT_TRUE(result.empty());
    }
}
void setArc(ProfilePart &part, Point center, double radius, ArcDirection direction) {
    part.kind = ElementKind::Arc;
    part.arc.i = {center.x, FieldState::Computed};
    part.arc.k = {center.z, FieldState::Computed};
    part.arc.direction = direction;
    part.radius = radius;
}

TEST(AllowanceArc, UnequalGlobalComponentsAndSignedNormalProduceSameConcentricArc) {
    auto input = polyline({{6, 5}, {10, 5}, {15, 0}, {15, -3}});
    setArc(input[2], {10, 0}, 5, ArcDirection::CounterClockwise);
    // Neighbouring tangent lines deliberately use local, explicit shifts. The
    // arc's two global components differ; only their maximum sets its radius.
    for (const auto setting :
         {Allowance{AllowanceMode::StockRight, 0.1, 0.5}, Allowance{AllowanceMode::Normal, -0.5, 0},
          Allowance{AllowanceMode::StockLeft, 0.1, 0.5},
          Allowance{AllowanceMode::Normal, 0.5, 0}}) {
        const bool outside = setting.mode == AllowanceMode::StockRight ||
                             (setting.mode == AllowanceMode::Normal && setting.x < 0);
        const double delta = outside ? 0.5 : -0.5;
        std::vector<Allowance> settings{
            original, {AllowanceMode::Axes, 0, delta}, setting, {AllowanceMode::Axes, delta, 0}};
        std::vector<ProfilePart> result;
        std::size_t failed = 0;
        ASSERT_TRUE(offsetProfile(input, settings, result, failed));
        ASSERT_EQ(result.size(), input.size());
        const auto &arc = result.at(2);
        EXPECT_DOUBLE_EQ(arc.radius, 5 + delta);
        expectPoint({arc.arc.i.value, arc.arc.k.value}, {10, 0});
        EXPECT_EQ(arc.arc.direction, ArcDirection::CounterClockwise);
        expectPoint(arc.start, {10, 5 + delta});
        expectPoint(arc.end, {15 + delta, 0});
        expectPoint(result.at(1).end, arc.start);
        expectPoint(result.at(3).start, arc.end);
    }
    EXPECT_DOUBLE_EQ(input.at(2).radius, 5);
}

TEST(AllowanceArc, TranslatedFinalArcUsesOriginalZAndKeepsRadius) {
    auto input = polyline({{15, -4}, {15, 0}, {14, 3}});
    setArc(input.at(2), {10, 0}, 5, ArcDirection::Clockwise);
    std::vector<Allowance> settings{
        original, {AllowanceMode::Axes, 1, 0}, {AllowanceMode::Axes, 1, 0.5}};
    std::vector<ProfilePart> result;
    const Point expected{11 + std::sqrt(25 - 2.5 * 2.5), 3};
    std::size_t failed = 0;
    AllowanceChoice pending{};
    if (!offsetProfile(input, settings, result, failed, {}, pending)) {
        ASSERT_EQ(pending.boundary, 2U);
        ASSERT_FALSE(pending.points.empty());
        ASSERT_TRUE(result.empty());
        std::vector<int> choices(3, -1);
        for (std::size_t i = 0; i < pending.points.size(); ++i) {
            if (nearlyEqual(pending.points.at(i), expected))
                choices.at(2) = static_cast<int>(i);
        }
        ASSERT_GE(choices.at(2), 0);
        ASSERT_TRUE(offsetProfile(input, settings, result, failed, choices, pending));
    }
    ASSERT_EQ(result.size(), input.size());
    const auto &arc = result.at(2);
    EXPECT_DOUBLE_EQ(arc.radius, 5);
    EXPECT_EQ(arc.arc.direction, ArcDirection::Clockwise);
    expectPoint({arc.arc.i.value, arc.arc.k.value}, {11, 0.5});
    expectPoint(arc.start, {16, 0.5});
    expectPoint(result.at(1).end, arc.start);
    expectPoint(arc.end, expected);
}

TEST(AllowanceArc, SplitTangencyRequiresExplicitJointChoice) {
    auto input = polyline({{6, 5}, {10, 5}, {15, 0}, {15, -3}});
    setArc(input.at(2), {10, 0}, 5, ArcDirection::CounterClockwise);
    const std::vector<Allowance> settings{
        original, original, {AllowanceMode::Normal, -0.2, 0}, {AllowanceMode::Axes, 0.2, 0}};
    std::size_t failed = 0;
    std::vector<ProfilePart> result;
    AllowanceChoice pending{};
    EXPECT_FALSE(offsetProfile(input, settings, result, failed));
    EXPECT_TRUE(result.empty());
    ASSERT_FALSE(offsetProfile(input, settings, result, failed, {}, pending));
    ASSERT_EQ(pending.boundary, 1U);
    ASSERT_EQ(pending.points.size(), 2U);
    const auto alternatives = pending.points;
    const double root = std::sqrt(5.2 * 5.2 - 5 * 5);
    for (int choice = 0; choice < 2; ++choice) {
        SCOPED_TRACE(choice);
        const Point selected = alternatives.at(static_cast<std::size_t>(choice));
        EXPECT_NEAR(selected.z, 5, kStorageTolerance);
        EXPECT_NEAR(std::abs(selected.x - 10), root, kStorageTolerance);
        ASSERT_TRUE(offsetProfile(input, settings, result, failed, {-1, choice}, pending));
        ASSERT_EQ(result.size(), input.size());
        expectPoint(result.at(1).end, selected);
        expectPoint(result.at(2).start, selected);
        expectPoint(result.at(2).end, {15.2, 0});
        EXPECT_EQ(result.at(2).arc.direction, ArcDirection::CounterClockwise);
    }
    EXPECT_NEAR(alternatives.at(0).x + alternatives.at(1).x, 20, kStorageTolerance);
}

TEST(AllowanceArc, VanishedCircleOrUnreachableFreeZRejectsWholeResult) {
    auto input = polyline({{10, 5}, {15, 0}});
    setArc(input.at(1), {10, 0}, 5, ArcDirection::CounterClockwise);
    for (const auto setting :
         {Allowance{AllowanceMode::Normal, 5, 0}, Allowance{AllowanceMode::Axes, 0, 20}}) {
        std::vector<ProfilePart> result(input);
        std::size_t failed = 0;
        EXPECT_FALSE(offsetProfile(input, {original, setting}, result, failed));
        EXPECT_EQ(failed, input.at(1).source);
        EXPECT_TRUE(result.empty());
    }
}

TEST(ToolTip, RearLatheOrientationsRelativeToCenterInRadiusCoordinates) {
    const std::vector<Point> expected{{10.5, -4.5}, {10.5, -5.5}, {9.5, -5.5}, {9.5, -4.5},
                                      {10, -4.5},   {10.5, -5},   {10, -5.5},  {9.5, -5}};
    int orientation = 1;
    for (const auto point : expected) {
        const auto tip = toolTipFromCenter({10, -5}, 0.5, orientation++);
        ASSERT_TRUE(tip);
        expectPoint(*tip, point);
    }
    EXPECT_FALSE(toolTipFromCenter({}, 0.5, 0));
    EXPECT_FALSE(toolTipFromCenter({}, -0.5, 3));
    EXPECT_FALSE(toolTipFromCenter({}, 0.5, 9));
    expectPoint(toolTipFromCenter({10, -5}, 0, 3).value(), {10, -5});
}
}  // namespace

// --- Переходы на дугах при припуске (D-053, D-045). ---

constexpr double kPi = 3.14159265358979323846;

ProfilePart linePart(Point start, Point end, std::size_t source) {
    ProfilePart part{};
    part.kind = ElementKind::Line;
    part.start = start;
    part.end = end;
    part.source = source;
    return part;
}

double cross(Point a, Point b) {
    return a.z * b.x - a.x * b.z;
}

ProfilePart arcPart(Point start, Point end, Point center, double radius, ArcDirection direction,
                    double degrees, std::size_t source) {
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

// Профиль фаски на дуге (эталон ArcToLineChamferEtalon): подход, дуга R5 CCW
// с зеркальной фаской F=1, исходящий отрезок.
std::vector<ProfilePart> arcChamferStock() {
    const double px = -5.0 * std::cos(0.2), pz = -5.0 * std::sin(0.2);
    const double qx = -5.0 * (std::cos(0.2) + std::sin(0.2));
    return {{ElementKind::Point, {0, 0}, {0, 0}, {}, 0, 0},
            linePart({0, 0}, {5, 0}, 1),
            arcPart({5, 0}, {px, pz}, {0, 0}, 5, ArcDirection::CounterClockwise,
                    180 - 0.2 * 180 / kPi, 2),
            linePart({px, pz}, {qx, 0}, 2),
            linePart({qx, 0}, {-9, 0}, 3)};
}

// Осевой припуск переносит весь профиль, включая переход, на (dx, dz);
// исходные части не меняются.
TEST(Allowance, ArcChamferProfileTranslatesWithAxesAllowance) {
    const auto input = arcChamferStock();
    const double px = -5.0 * std::cos(0.2), pz = -5.0 * std::sin(0.2);
    const double qx = -5.0 * (std::cos(0.2) + std::sin(0.2));
    std::vector<Allowance> settings(input.size(), {AllowanceMode::Axes, 0.2, 0.1});
    std::vector<ProfilePart> result;
    std::size_t failed = 0;
    ASSERT_TRUE(offsetProfile(input, settings, result, failed));
    ASSERT_EQ(result.size(), input.size());
    expectPoint(result[0].end, {0.2, 0.1});
    expectPoint(result[1].end, {5.2, 0.1});
    expectPoint(result[2].end, {px + 0.2, pz + 0.1});
    expectPoint(result[3].end, {qx + 0.2, 0.1});
    expectPoint(result[4].end, {-8.8, 0.1});
    expectPoint(input[2].end, {px, pz});
}

// Нормальный припуск на источник дуги: радиус дуги растёт при сохранении
// центра, стык дуга↔фаска остаётся на обоих носителях (инвариант F-01),
// профиль непрерывен.
TEST(Allowance, ArcChamferNormalAllowanceKeepsJoinOnBothCarriers) {
    const auto input = arcChamferStock();
    const double px = -5.0 * std::cos(0.2), pz = -5.0 * std::sin(0.2);
    std::vector<Allowance> settings(input.size(), original);
    // Обход подходит к дуге сверху и уходит на -Z: наружная сторона справа.
    settings[2] = {AllowanceMode::Normal, -0.5, 0};
    std::vector<ProfilePart> result;
    std::size_t failed = 0;
    ASSERT_TRUE(offsetProfile(input, settings, result, failed));
    ASSERT_EQ(result.size(), input.size());
    for (std::size_t i = 1; i < result.size(); ++i)
        expectPoint(result[i].start, result[i - 1].end);
    // Дуга: центр сохранён, радиус 5.5.
    EXPECT_NEAR(result[2].radius, 5.5, 1e-9);
    expectPoint({result[2].arc.i.value, result[2].arc.k.value}, {0, 0});
    // Стык дуга↔фаска на носителе дуги.
    const Point join = result[3].start;
    EXPECT_NEAR(std::hypot(join.x, join.z), 5.5, 1e-7);
    // ... и на носителе фаски: прямая через P, смещённая на −0.5·лево-нормаль.
    const Point direction{-std::sqrt(0.5), std::sqrt(0.5)};
    const Point left{direction.z, -direction.x};
    const Point origin{px - 0.5 * left.x, pz - 0.5 * left.z};
    const double deviation = cross(direction, {join.x - origin.x, join.z - origin.z});
    EXPECT_NEAR(std::abs(deviation), 0.0, 1e-7);
}
