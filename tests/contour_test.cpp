#include <gtest/gtest.h>

#include "core/contour.h"

using contour::AppendResult;
using contour::Contour;
using contour::Element;
using contour::ElementKind;
using contour::Point;

// Цепочка элементов: связность и правила первого элемента (D-005, пример 1).

Element makePoint(double x, double z) {
    return Element{ElementKind::Point, Point{x, z}, {}};
}

Element makeLine(double x, double z) {
    return Element{ElementKind::Line, Point{x, z}, {}};
}

TEST(Contour, EmptyFirstElementMustBePoint) {
    Contour c;
    EXPECT_EQ(c.append(makeLine(30.0, -10.0)), AppendResult::Empty);
    EXPECT_EQ(c.size(), 0u);
}

TEST(Contour, FirstPointStartsContour) {
    Contour c;
    EXPECT_EQ(c.append(makePoint(40.0, 0.0)), AppendResult::Ok);
    EXPECT_EQ(c.size(), 1u);
    EXPECT_TRUE(contour::nearlyEqual(c.currentEnd(), Point{40.0, 0.0}));
}

TEST(Contour, ChainOfLinesIsContinuous) {
    // Пример 1 из docs/examples.md.
    Contour c;
    ASSERT_EQ(c.append(makePoint(40.0, 0.0)), AppendResult::Ok);
    ASSERT_EQ(c.append(makeLine(30.0, -10.0)), AppendResult::Ok);
    ASSERT_EQ(c.append(makeLine(20.0, -15.0)), AppendResult::Ok);

    EXPECT_EQ(c.size(), 3u);
    // Конец контура — последняя заданная точка.
    EXPECT_TRUE(contour::nearlyEqual(c.currentEnd(), Point{20.0, -15.0}));
}
