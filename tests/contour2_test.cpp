// Тесты контура на единой модели блока: добавление, доопределение
// предыдущего блока и механика примеров docs/examples.md (D-020, D-021).
#include <gtest/gtest.h>

#include "core/contour2.h"

using contour::AppendResult;
using contour::ArcDirection;
using contour::Block;
using contour::BlockKind;
using contour::BlockSolveStatus;
using contour::Contour2;
using contour::Field;
using contour::FieldState;

namespace {

Field given(double value) {
    Field field;
    field.value = value;
    field.state = FieldState::Given;
    return field;
}

Block point(double x, double z) {
    Block block;
    block.kind = BlockKind::Point;
    block.x = given(x);
    block.z = given(z);
    return block;
}

Block lineToEnd(double x, double z) {
    Block block;
    block.kind = BlockKind::Line;
    block.x = given(x);
    block.z = given(z);
    return block;
}

}  // namespace

TEST(Contour2, FirstBlockMustBePoint) {
    Contour2 contour;

    Block line;
    line.kind = BlockKind::Line;
    EXPECT_EQ(contour.append(line), AppendResult::Empty);

    Block pointWithoutCoordinates;
    pointWithoutCoordinates.kind = BlockKind::Point;
    EXPECT_EQ(contour.append(pointWithoutCoordinates), AppendResult::Empty);

    EXPECT_EQ(contour.append(point(40.0, 0.0)), AppendResult::Ok);
    EXPECT_EQ(contour.size(), 1u);
    EXPECT_EQ(contour.statusOf(0), BlockSolveStatus::Solved);
}

TEST(Contour2, Example1Chain) {
    Contour2 contour;

    ASSERT_EQ(contour.append(point(40.0, 0.0)), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(30.0, -10.0)), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(20.0, -15.0)), AppendResult::Ok);

    EXPECT_EQ(contour.size(), 3u);
    EXPECT_EQ(contour.statusOf(0), BlockSolveStatus::Solved);
    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Solved);
    EXPECT_EQ(contour.statusOf(2), BlockSolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 20.0, 0.001);
    EXPECT_NEAR(contour.block(2).z.value, -15.0, 0.001);
    // Конец первого отрезка — начало второго (непрерывность, D-005).
    EXPECT_NEAR(contour.startOf(2).x, 30.0, 0.001);
    EXPECT_NEAR(contour.startOf(2).z, -10.0, 0.001);
}

TEST(Contour2, UnderdeterminedThenSolvedByAngle) {
    // Пример 5: линия с одной длиной доопределяется углом следующего блока.
    Contour2 contour;

    ASSERT_EQ(contour.append(point(10.0, 0.0)), AppendResult::Ok);

    Block lengthOnly;
    lengthOnly.kind = BlockKind::Line;
    lengthOnly.line.length = given(15.0);
    ASSERT_EQ(contour.append(lengthOnly), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Underdetermined);

    Block angleOnly;
    angleOnly.kind = BlockKind::Line;
    angleOnly.line.a1 = given(30.0);
    EXPECT_EQ(contour.append(angleOnly), AppendResult::Ok);

    // Первый отрезок решён: конец = start + 15·(sin30, cos30).
    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 17.5, 0.01);
    EXPECT_NEAR(contour.block(1).z.value, 12.99, 0.01);
    EXPECT_EQ(contour.block(1).x.state, FieldState::Computed);
    EXPECT_EQ(contour.block(1).z.state, FieldState::Computed);
}

TEST(Contour2, RayAndExplicitEnd) {
    // Сквозной сценарий «линия-луч + линия с явным концом» (задача 4):
    // луч 30° из (10,0) и обратный луч 330° из (20,15) → (19.33, 16.16).
    Contour2 contour;

    ASSERT_EQ(contour.append(point(10.0, 0.0)), AppendResult::Ok);

    Block ray;
    ray.kind = BlockKind::Line;
    ray.line.a1 = given(30.0);
    ASSERT_EQ(contour.append(ray), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Underdetermined);

    Block explicitEnd;
    explicitEnd.kind = BlockKind::Line;
    explicitEnd.x = given(20.0);
    explicitEnd.z = given(15.0);
    explicitEnd.line.a1 = given(150.0);
    EXPECT_EQ(contour.append(explicitEnd), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 19.33, 0.01);
    EXPECT_NEAR(contour.block(1).z.value, 16.16, 0.01);
    // Новый блок добавлен от точки соединения.
    EXPECT_NEAR(contour.startOf(2).x, 19.33, 0.01);
    EXPECT_NEAR(contour.startOf(2).z, 16.16, 0.01);
    EXPECT_EQ(contour.statusOf(2), BlockSolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 20.0, 0.01);
    EXPECT_NEAR(contour.block(2).z.value, 15.0, 0.01);
}

TEST(Contour2, Example2HalfCircle) {
    Contour2 contour;

    ASSERT_EQ(contour.append(point(20.0, 0.0)), AppendResult::Ok);

    Block arc;
    arc.kind = BlockKind::Arc;
    arc.x = given(20.0);
    arc.z = given(-20.0);
    arc.radius = given(10.0);
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 20.0, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, -20.0, 0.001);
}

TEST(Contour2, Example3TwoArcs) {
    Contour2 contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Block arc;
    arc.kind = BlockKind::Arc;
    arc.x = given(20.0);
    arc.z = given(0.0);
    arc.radius = given(15.0);
    EXPECT_EQ(contour.append(arc), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Multiple);
}

TEST(Contour2, Example4ImpossibleArc) {
    Contour2 contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Block arc;
    arc.kind = BlockKind::Arc;
    arc.x = given(20.0);
    arc.z = given(0.0);
    arc.radius = given(8.0);
    EXPECT_EQ(contour.append(arc), AppendResult::Contradiction);
    EXPECT_EQ(contour.size(), 1u);
}

TEST(Contour2, ParallelRaysUnresolved) {
    Contour2 contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Block ray1;
    ray1.kind = BlockKind::Line;
    ray1.line.a1 = given(0.0);
    ASSERT_EQ(contour.append(ray1), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Underdetermined);

    Block ray2;
    ray2.kind = BlockKind::Line;
    ray2.line.a1 = given(0.0);
    EXPECT_EQ(contour.append(ray2), AppendResult::UnresolvedPrevious);
    EXPECT_EQ(contour.size(), 2u);
    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Underdetermined);
}

TEST(Contour2, PreviousAngleFromArc) {
    // Дуга: центр (0,10), радиус 10, раскрытие 90° против часовой.
    // По формулам arc_solver: ex = 0 + 0·cos90 − (−10)·sin90 = 10,
    // ez = 10 + 0·sin90 + (−10)·cos90 = 10 → конец (10,10).
    Contour2 contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Block arc;
    arc.kind = BlockKind::Arc;
    arc.arc.i = given(0.0);
    arc.arc.k = given(10.0);
    arc.radius = given(10.0);
    arc.arc.b2 = given(90.0);
    arc.arc.direction = ArcDirection::CounterClockwise;
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 10.0, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, 10.0, 0.001);

    // Линия с a2=0: носитель — луч под углом предыдущего элемента (дуги).
    // Касательная дуги в (10,10): atan2(10,0) + 90° = 180°.
    Block a2Line;
    a2Line.kind = BlockKind::Line;
    a2Line.line.a2 = given(0.0);
    ASSERT_EQ(contour.append(a2Line), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(2), BlockSolveStatus::Underdetermined);

    // Доопределение линии-луча блоком с явным концом (15,5) и a1=90:
    // обратный луч 270° из (15,5) пересекает луч 180° из (10,10) в (10,5).
    // Точка (10,5) подтверждает, что previousAngle дуги = 180°.
    Block explicitEnd;
    explicitEnd.kind = BlockKind::Line;
    explicitEnd.x = given(15.0);
    explicitEnd.z = given(5.0);
    explicitEnd.line.a1 = given(90.0);
    EXPECT_EQ(contour.append(explicitEnd), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(2), BlockSolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 10.0, 0.01);
    EXPECT_NEAR(contour.block(2).z.value, 5.0, 0.01);
}

TEST(Contour2, LineWithoutCarrierBlocks) {
    // Линия с одной длиной не задаёт носителя; новый блок без явного конца
    // и без угла доопределить её не может → добавление блокируется.
    Contour2 contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Block lengthOnly;
    lengthOnly.kind = BlockKind::Line;
    lengthOnly.line.length = given(15.0);
    ASSERT_EQ(contour.append(lengthOnly), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Underdetermined);

    Block endWithoutAngle;
    endWithoutAngle.kind = BlockKind::Line;
    endWithoutAngle.x = given(0.0);
    endWithoutAngle.z = given(15.0);
    EXPECT_EQ(contour.append(endWithoutAngle), AppendResult::UnresolvedPrevious);
    EXPECT_EQ(contour.size(), 2u);
    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Underdetermined);
}

TEST(Contour2, ContradictionNotAppended) {
    Contour2 contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Block impossible;
    impossible.kind = BlockKind::Arc;
    impossible.x = given(20.0);
    impossible.z = given(0.0);
    impossible.radius = given(8.0);
    EXPECT_EQ(contour.append(impossible), AppendResult::Contradiction);
    EXPECT_EQ(contour.size(), 1u);

    Block valid;
    valid.kind = BlockKind::Arc;
    valid.x = given(20.0);
    valid.z = given(0.0);
    valid.radius = given(15.0);
    EXPECT_EQ(contour.append(valid), AppendResult::Ok);
    EXPECT_EQ(contour.size(), 2u);
}

TEST(Contour2, Example6LengthAngle) {
    // Пример 6 (D-023): длина 20, угол a1=30° от оси Z → Z положительно.
    Contour2 contour;

    ASSERT_EQ(contour.append(point(10.0, 0.0)), AppendResult::Ok);

    Block line;
    line.kind = BlockKind::Line;
    line.line.length = given(20.0);
    line.line.a1 = given(30.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(1), BlockSolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 20.0, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, 17.321, 0.001);
    EXPECT_EQ(contour.block(1).x.state, FieldState::Computed);
    EXPECT_EQ(contour.block(1).z.state, FieldState::Computed);
}
