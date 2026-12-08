// Тесты форматирования решённой части контура по правилам D-009.
#include <gtest/gtest.h>

#include "core/output.h"

#include <cmath>

using contour::AppendResult;
using contour::Contour;
using contour::Element;
using contour::ElementKind;
using contour::Field;
using contour::FieldState;
using contour::formatContour;

namespace {

constexpr double kPi = 3.14159265358979323846;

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

Element arcToEnd(double x, double z, double radius, double i, double k,
                 contour::ArcDirection direction) {
    Element block;
    block.kind = ElementKind::Arc;
    block.x = given(x);
    block.z = given(z);
    block.radius = given(radius);
    block.arc.i = given(i);
    block.arc.k = given(k);
    block.arc.direction = direction;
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
    ASSERT_EQ(contour.alternativeCount(1), 2u);
    ASSERT_TRUE(contour.resolveAlternative(1, Contour::Variant{0}));

    const auto output = formatContour(contour);
    ASSERT_EQ(output.size(), 2u);
    EXPECT_EQ(output.at(0), "P1 - X10.000 Z0.000");
    EXPECT_EQ(output.at(1), "P2 - X20.000 Z17.321");
}
TEST(Output, ChamferUsesIncomingDistanceAndRelativeFortyFiveDegrees) {
    Contour c;
    ASSERT_EQ(c.append(point(0, 0)), AppendResult::Ok);
    auto vertex = lineToEnd(0, 10);
    vertex.transition = {contour::TransitionKind::Chamfer, 2, 0};
    ASSERT_EQ(c.append(vertex), AppendResult::Ok);
    ASSERT_EQ(c.append(lineToEnd(8.660254037844, 15)), AppendResult::Ok);
    const auto profile = contour::buildProfile(c);
    ASSERT_TRUE(profile);
    ASSERT_EQ(profile->size(), 4u);
    EXPECT_NEAR(profile->at(1).end.z, 8, 1e-8);
    EXPECT_NEAR(profile->at(2).end.x, 4.732050808, 1e-8);
    EXPECT_NEAR(profile->at(2).end.z, 12.732050808, 1e-8);
    EXPECT_EQ(c.size(), 3u);
    EXPECT_EQ(c.block(1).z.state, FieldState::Given);
    EXPECT_EQ(c.block(1).z.value, 10);
    EXPECT_EQ(formatContour(c, 2).at(2), "P3 - X9.464 Z12.732");
}

TEST(Output, RoundUsesTangentPointsAndPreservesComputedVertex) {
    for (double sign : {-1.0, 1.0}) {
        Contour c;
        ASSERT_EQ(c.append(point(0, 0)), AppendResult::Ok);
        Element vertex;
        vertex.kind = ElementKind::Line;
        vertex.line.a1 = given(0);
        vertex.z = given(10);
        vertex.transition = {contour::TransitionKind::Round, 2, 0};
        ASSERT_EQ(c.append(vertex), AppendResult::Ok);
        ASSERT_EQ(c.append(lineToEnd(sign * 8.660254037844, 15)), AppendResult::Ok);
        const auto profile = contour::buildProfile(c);
        ASSERT_TRUE(profile);
        ASSERT_EQ(profile->size(), 4u);
        const auto &arc = profile->at(2);
        EXPECT_EQ(arc.kind, ElementKind::Arc);
        EXPECT_NEAR(arc.start.z, 8.84529946, 1e-8);
        EXPECT_NEAR(arc.end.x, sign, 1e-8);
        EXPECT_NEAR(arc.end.z, 10.577350269, 1e-8);
        EXPECT_NEAR(arc.arc.i.value, 2 * sign, 1e-8);
        EXPECT_EQ(arc.arc.direction, sign > 0 ? contour::ArcDirection::CounterClockwise
                                              : contour::ArcDirection::Clockwise);
        EXPECT_EQ(c.block(1).x.state, FieldState::Computed);
        EXPECT_EQ(c.block(1).x.value, 0);
    }
}

TEST(Output, InitialPointApproachAndAdjacentOverlap) {
    Contour c;
    auto vertex = point(0, 0);
    vertex.transition = {contour::TransitionKind::Round, 2, 0};
    ASSERT_EQ(c.append(vertex), AppendResult::Ok);
    auto next = lineToEnd(3, 0);
    next.transition = {contour::TransitionKind::Round, 2, 0};
    ASSERT_EQ(c.append(next), AppendResult::Ok);
    auto before = formatContour(c);
    EXPECT_EQ(c.append(lineToEnd(3, 10)), AppendResult::InvalidTransition);
    EXPECT_EQ(c.size(), 2u);
    EXPECT_EQ(formatContour(c), before);
    ASSERT_EQ(before.size(), 3u);
    EXPECT_EQ(before.at(0), "P1 - X0.000 Z-2.000");
    EXPECT_EQ(before.at(1), "R2 - X2.000 Z0.000 R2.000");
}

// Случаи, оставшиеся невыполнимыми и по D-053: точная параллельность
// (поворот +45°) и пересечение за концом исходящего отрезка. Зеркальный
// случай этого набора (lineToEnd(-4, 10), поворот −90°) с правилом стороны
// D-046/D-053 стал строимым — перенесён в MirrorChamferBuildsOnClockwiseTurn.
TEST(Output, ChamferRejectsParallelAndIntersectionOutsideOutgoingSegment) {
    Contour c;
    ASSERT_EQ(c.append(point(0, 0)), AppendResult::Ok);
    auto vertex = lineToEnd(0, 10);
    vertex.transition = {contour::TransitionKind::Chamfer, 2, 0};
    ASSERT_EQ(c.append(vertex), AppendResult::Ok);
    for (const auto &next : {lineToEnd(4, 14), lineToEnd(1, 10)})
        EXPECT_EQ(c.append(next), AppendResult::InvalidTransition);
    EXPECT_EQ(c.size(), 2u);
}

// D-053, ожидаемое следствие правила стороны: поворот −90° (зеркальная
// сторона) строится фаской −45°. Тот же угол кромки, обход в другую сторону:
// P = (0, 8) на входящем отрезке, Q = (−2, 10) на исходящем, теоретическая
// вершина (0, 10) сохранена в блоке.
TEST(Output, MirrorChamferBuildsOnClockwiseTurn) {
    Contour c;
    ASSERT_EQ(c.append(point(0, 0)), AppendResult::Ok);
    auto vertex = lineToEnd(0, 10);
    vertex.transition = {contour::TransitionKind::Chamfer, 2, 0};
    ASSERT_EQ(c.append(vertex), AppendResult::Ok);
    ASSERT_EQ(c.append(lineToEnd(-4, 10)), AppendResult::Ok);
    const auto profile = contour::buildProfile(c);
    ASSERT_TRUE(profile);
    ASSERT_EQ(profile->size(), 4u);
    EXPECT_NEAR(profile->at(1).end.z, 8, 1e-12);
    EXPECT_NEAR(profile->at(2).end.x, -2, 1e-12);
    EXPECT_NEAR(profile->at(2).end.z, 10, 1e-12);
    EXPECT_EQ(c.block(1).z.value, 10);
    EXPECT_EQ(formatContour(c).at(2), "P3 - X-2.000 Z10.000");
}

// --- Эталоны переходов на дугах (D-053, §6.5 V1–V7): координаты P/Q,
// остаточный обход b2 обрезанных дуг. ---

// Дуга→отрезок, зеркальная фаска: катет по дуге (0.2 рад), остаток b2.
TEST(Output, ArcToLineChamferEtalon) {
    Contour c;
    ASSERT_EQ(c.append(point(5, 0)), AppendResult::Ok);
    Element arc = arcToEnd(-5, 0, 5, 0, 0, contour::ArcDirection::CounterClockwise);
    arc.transition = {contour::TransitionKind::Chamfer, 1, 0};
    ASSERT_EQ(c.append(arc), AppendResult::Ok);
    ASSERT_EQ(c.append(lineToEnd(-9, 0)), AppendResult::Ok);
    const auto profile = contour::buildProfile(c);
    ASSERT_TRUE(profile);
    ASSERT_EQ(profile->size(), 4u);
    EXPECT_NEAR(profile->at(1).end.x, -5 * std::cos(0.2), 1e-9);
    EXPECT_NEAR(profile->at(1).end.z, -5 * std::sin(0.2), 1e-9);
    ASSERT_TRUE(profile->at(1).arc.b2.hasValue());
    EXPECT_NEAR(profile->at(1).arc.b2.value, 180 - 0.2 * 180 / kPi, 1e-8);
    EXPECT_NEAR(profile->at(2).end.x, -5 * (std::cos(0.2) + std::sin(0.2)), 1e-9);
    EXPECT_NEAR(profile->at(2).end.z, 0, 1e-9);
    EXPECT_EQ(c.block(1).x.value, -5);  // теоретическая вершина сохранена
}

// Отрезок→дуга: фаска в ближайший корень на носителе, остаток b2 дуги.
TEST(Output, LineToArcChamferEtalon) {
    Contour c;
    ASSERT_EQ(c.append(point(-9, 0)), AppendResult::Ok);
    Element line = lineToEnd(-5, 0);
    line.transition = {contour::TransitionKind::Chamfer, 1, 0};
    ASSERT_EQ(c.append(line), AppendResult::Ok);
    ASSERT_EQ(c.append(arcToEnd(5, 0, 5, 0, 0, contour::ArcDirection::CounterClockwise)),
              AppendResult::Ok);
    const auto profile = contour::buildProfile(c);
    ASSERT_TRUE(profile);
    ASSERT_EQ(profile->size(), 4u);
    EXPECT_NEAR(profile->at(1).end.x, -6, 1e-12);  // P = B − F·u
    EXPECT_NEAR(profile->at(2).end.x, -3 - std::sqrt(3.5), 1e-9);
    EXPECT_NEAR(profile->at(2).end.z, 3 - std::sqrt(3.5), 1e-9);
    // Остаток: 90° + угол корня Q от вершины (atan отношения координат Q).
    const double remaining =
        90.0 + std::atan((3.0 + std::sqrt(3.5)) / (3.0 - std::sqrt(3.5))) * 180.0 / kPi;
    ASSERT_TRUE(profile->at(3).arc.b2.hasValue());
    EXPECT_NEAR(profile->at(3).arc.b2.value, remaining, 1e-8);
    EXPECT_NEAR(profile->at(3).end.x, 5, 1e-12);
}

// Терминальная фаска после дуги (D-046): катет по дуге, Q на луче выхода.
TEST(Output, TerminalChamferAfterArcEtalon) {
    Contour c;
    ASSERT_EQ(c.append(point(5, 0)), AppendResult::Ok);
    ASSERT_EQ(c.append(arcToEnd(-5, 0, 5, 0, 0, contour::ArcDirection::CounterClockwise)),
              AppendResult::Ok);
    ASSERT_TRUE(c.setEnd({contour::TransitionKind::Chamfer, 1, 1}));
    const auto profile = contour::buildProfile(c);
    ASSERT_TRUE(profile);
    ASSERT_EQ(profile->size(), 3u);
    EXPECT_NEAR(profile->at(1).end.x, -5 * std::cos(0.2), 1e-9);
    ASSERT_TRUE(profile->at(1).arc.b2.hasValue());
    EXPECT_NEAR(profile->at(1).arc.b2.value, 180 - 0.2 * 180 / kPi, 1e-8);
    EXPECT_NEAR(profile->at(2).end.x, -5 * (std::cos(0.2) - std::sin(0.2)), 1e-9);
    EXPECT_NEAR(profile->at(2).end.z, 0, 1e-9);
}

// Скругление дуга→отрезок: центр (−√35, −1), касания на обоих носителях,
// остаток b2 дуги и длина филлет-дуги R·80.406°.
TEST(Output, ArcToLineRoundEtalon) {
    Contour c;
    ASSERT_EQ(c.append(point(5, 0)), AppendResult::Ok);
    Element arc = arcToEnd(-5, 0, 5, 0, 0, contour::ArcDirection::CounterClockwise);
    arc.transition = {contour::TransitionKind::Round, 1, 0};
    ASSERT_EQ(c.append(arc), AppendResult::Ok);
    ASSERT_EQ(c.append(lineToEnd(-9, 0)), AppendResult::Ok);
    const auto profile = contour::buildProfile(c);
    ASSERT_TRUE(profile);
    ASSERT_EQ(profile->size(), 4u);
    const double sqrt35 = std::sqrt(35.0);
    EXPECT_NEAR(profile->at(1).end.x, -5 * sqrt35 / 6, 1e-9);
    EXPECT_NEAR(profile->at(1).end.z, -5.0 / 6, 1e-9);
    ASSERT_TRUE(profile->at(1).arc.b2.hasValue());
    EXPECT_NEAR(profile->at(1).arc.b2.value, 180 - std::atan(1 / sqrt35) * 180 / kPi, 1e-8);
    const auto &fillet = profile->at(2);
    EXPECT_EQ(fillet.kind, ElementKind::Arc);
    EXPECT_NEAR(fillet.arc.i.value, -sqrt35, 1e-9);
    EXPECT_NEAR(fillet.arc.k.value, -1, 1e-9);
    EXPECT_NEAR(fillet.end.x, -sqrt35, 1e-9);
    EXPECT_NEAR(fillet.end.z, 0, 1e-12);
    ASSERT_TRUE(fillet.arc.b2.hasValue());
    EXPECT_NEAR(fillet.arc.b2.value, 90 - std::atan(1 / sqrt35) * 180 / kPi, 1e-8);
    EXPECT_EQ(fillet.arc.direction, contour::ArcDirection::Clockwise);
}

TEST(Output, EndTrimsOnlyOutputAndRejectsImpossibleReplacement) {
    Contour contour;
    ASSERT_EQ(contour.append(point(10, 0)), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(10, -10)), AppendResult::Ok);
    const auto original = formatContour(contour, 2.0);
    ASSERT_TRUE(contour.setEnd({contour::TransitionKind::Round, 1, 1}));
    const auto rounded = formatContour(contour, 2.0);
    ASSERT_EQ(rounded.size(), 3u);
    EXPECT_EQ(rounded.at(1), "P2 - X20.000 Z-9.000");
    EXPECT_EQ(rounded.at(2), "R3 - X22.000 Z-10.000 R1.000");
    EXPECT_FALSE(contour.setEnd({contour::TransitionKind::Round, 12, 1}));
    EXPECT_EQ(formatContour(contour, 2.0), rounded);
    ASSERT_TRUE(contour.setEnd({contour::TransitionKind::Chamfer, 1, 1}));
    const auto beveled = formatContour(contour, 2.0);
    ASSERT_EQ(beveled.size(), 3u);
    EXPECT_EQ(beveled.at(1), rounded.at(1));
    EXPECT_EQ(beveled.at(2), "P3 - X22.000 Z-10.000");
    ASSERT_TRUE(contour.setEnd({}));
    EXPECT_EQ(formatContour(contour, 2.0), original);
}
