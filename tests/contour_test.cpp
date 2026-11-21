// Тесты контура на единой модели блока: добавление, доопределение
// предыдущего блока и механика примеров docs/examples.md (D-020, D-021).
#include <gtest/gtest.h>

#include "core/contour.h"

using contour::AppendResult;
using contour::ArcDirection;
using contour::Contour;
using contour::Element;
using contour::ElementKind;
using contour::Field;
using contour::FieldState;
using contour::SolveStatus;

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

TEST(Contour, FirstBlockMustBePoint) {
    Contour contour;

    Element line;
    line.kind = ElementKind::Line;
    EXPECT_EQ(contour.append(line), AppendResult::Empty);

    Element pointWithoutCoordinates;
    pointWithoutCoordinates.kind = ElementKind::Point;
    EXPECT_EQ(contour.append(pointWithoutCoordinates), AppendResult::Empty);

    EXPECT_EQ(contour.append(point(40.0, 0.0)), AppendResult::Ok);
    EXPECT_EQ(contour.size(), 1u);
    EXPECT_EQ(contour.statusOf(0), SolveStatus::Solved);
}

TEST(Contour, Example1Chain) {
    Contour contour;

    ASSERT_EQ(contour.append(point(40.0, 0.0)), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(30.0, -10.0)), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(20.0, -15.0)), AppendResult::Ok);

    EXPECT_EQ(contour.size(), 3u);
    EXPECT_EQ(contour.statusOf(0), SolveStatus::Solved);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 20.0, 0.001);
    EXPECT_NEAR(contour.block(2).z.value, -15.0, 0.001);
    // Конец первого отрезка — начало второго (непрерывность, D-005).
    EXPECT_NEAR(contour.startOf(2).x, 30.0, 0.001);
    EXPECT_NEAR(contour.startOf(2).z, -10.0, 0.001);
}

TEST(Contour, UnderdeterminedThenSolvedByAngle) {
    // Пример 5: линия с одной длиной доопределяется углом следующего блока.
    Contour contour;

    ASSERT_EQ(contour.append(point(10.0, 0.0)), AppendResult::Ok);

    Element lengthOnly;
    lengthOnly.kind = ElementKind::Line;
    lengthOnly.line.length = given(15.0);
    ASSERT_EQ(contour.append(lengthOnly), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);

    Element angleOnly;
    angleOnly.kind = ElementKind::Line;
    angleOnly.line.a1 = given(30.0);
    EXPECT_EQ(contour.append(angleOnly), AppendResult::Ok);

    // Первый отрезок решён: конец = start + 15·(sin30, cos30).
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 17.5, 0.01);
    EXPECT_NEAR(contour.block(1).z.value, 12.99, 0.01);
    EXPECT_EQ(contour.block(1).x.state, FieldState::Computed);
    EXPECT_EQ(contour.block(1).z.state, FieldState::Computed);
}

TEST(Contour, RayAndExplicitEnd) {
    // Сквозной сценарий «линия-луч + линия с явным концом» (задача 4):
    // луч 30° из (10,0) и обратный луч 330° из (20,15) → (19.33, 16.16).
    Contour contour;

    ASSERT_EQ(contour.append(point(10.0, 0.0)), AppendResult::Ok);

    Element ray;
    ray.kind = ElementKind::Line;
    ray.line.a1 = given(30.0);
    ASSERT_EQ(contour.append(ray), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);

    Element explicitEnd;
    explicitEnd.kind = ElementKind::Line;
    explicitEnd.x = given(20.0);
    explicitEnd.z = given(15.0);
    explicitEnd.line.a1 = given(150.0);
    EXPECT_EQ(contour.append(explicitEnd), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 19.33, 0.01);
    EXPECT_NEAR(contour.block(1).z.value, 16.16, 0.01);
    // Новый блок добавлен от точки соединения.
    EXPECT_NEAR(contour.startOf(2).x, 19.33, 0.01);
    EXPECT_NEAR(contour.startOf(2).z, 16.16, 0.01);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 20.0, 0.01);
    EXPECT_NEAR(contour.block(2).z.value, 15.0, 0.01);
}

TEST(Contour, Example2HalfCircle) {
    Contour contour;

    ASSERT_EQ(contour.append(point(20.0, 0.0)), AppendResult::Ok);

    Element arc;
    arc.kind = ElementKind::Arc;
    arc.x = given(20.0);
    arc.z = given(-20.0);
    arc.radius = given(10.0);
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 20.0, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, -20.0, 0.001);
}

TEST(Contour, Example3TwoArcs) {
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element arc;
    arc.kind = ElementKind::Arc;
    arc.x = given(20.0);
    arc.z = given(0.0);
    arc.radius = given(15.0);
    EXPECT_EQ(contour.append(arc), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(1), SolveStatus::Multiple);
}

TEST(Contour, Example4ImpossibleArc) {
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element arc;
    arc.kind = ElementKind::Arc;
    arc.x = given(20.0);
    arc.z = given(0.0);
    arc.radius = given(8.0);
    EXPECT_EQ(contour.append(arc), AppendResult::Contradiction);
    EXPECT_EQ(contour.size(), 1u);
}

TEST(Contour, ParallelRaysUnresolved) {
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element ray1;
    ray1.kind = ElementKind::Line;
    ray1.line.a1 = given(0.0);
    ASSERT_EQ(contour.append(ray1), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);

    Element ray2;
    ray2.kind = ElementKind::Line;
    ray2.line.a1 = given(0.0);
    EXPECT_EQ(contour.append(ray2), AppendResult::UnresolvedPrevious);
    EXPECT_EQ(contour.size(), 2u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
}

TEST(Contour, PreviousAngleFromArc) {
    // Дуга: центр (0,10), радиус 10, раскрытие 90° против часовой.
    // По формулам arc_solver: ex = 0 + 0·cos90 − (−10)·sin90 = 10,
    // ez = 10 + 0·sin90 + (−10)·cos90 = 10 → конец (10,10).
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element arc;
    arc.kind = ElementKind::Arc;
    arc.arc.i = given(0.0);
    arc.arc.k = given(10.0);
    arc.radius = given(10.0);
    arc.arc.b2 = given(90.0);
    arc.arc.direction = ArcDirection::CounterClockwise;
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 10.0, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, 10.0, 0.001);

    // Линия с a2=0: носитель — луч под углом предыдущего элемента (дуги).
    // Касательная дуги в (10,10): atan2(10,0) + 90° = 180°.
    Element a2Line;
    a2Line.kind = ElementKind::Line;
    a2Line.line.a2 = given(0.0);
    ASSERT_EQ(contour.append(a2Line), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);

    // Доопределение линии-луча блоком с явным концом (15,5) и a1=90:
    // обратный луч 270° из (15,5) пересекает луч 180° из (10,10) в (10,5).
    // Точка (10,5) подтверждает, что previousAngle дуги = 180°.
    Element explicitEnd;
    explicitEnd.kind = ElementKind::Line;
    explicitEnd.x = given(15.0);
    explicitEnd.z = given(5.0);
    explicitEnd.line.a1 = given(90.0);
    EXPECT_EQ(contour.append(explicitEnd), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 10.0, 0.01);
    EXPECT_NEAR(contour.block(2).z.value, 5.0, 0.01);
}

TEST(Contour, LineWithoutCarrierBlocks) {
    // Линия с одной длиной не задаёт носителя; новый блок без явного конца
    // и без угла доопределить её не может → добавление блокируется.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element lengthOnly;
    lengthOnly.kind = ElementKind::Line;
    lengthOnly.line.length = given(15.0);
    ASSERT_EQ(contour.append(lengthOnly), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);

    Element endWithoutAngle;
    endWithoutAngle.kind = ElementKind::Line;
    endWithoutAngle.x = given(0.0);
    endWithoutAngle.z = given(15.0);
    EXPECT_EQ(contour.append(endWithoutAngle), AppendResult::UnresolvedPrevious);
    EXPECT_EQ(contour.size(), 2u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
}

TEST(Contour, ContradictionNotAppended) {
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element impossible;
    impossible.kind = ElementKind::Arc;
    impossible.x = given(20.0);
    impossible.z = given(0.0);
    impossible.radius = given(8.0);
    EXPECT_EQ(contour.append(impossible), AppendResult::Contradiction);
    EXPECT_EQ(contour.size(), 1u);

    Element valid;
    valid.kind = ElementKind::Arc;
    valid.x = given(20.0);
    valid.z = given(0.0);
    valid.radius = given(15.0);
    EXPECT_EQ(contour.append(valid), AppendResult::Ok);
    EXPECT_EQ(contour.size(), 2u);
}

TEST(Contour, Example6LengthAngle) {
    // Пример 6 (D-023): длина 20, угол a1=30° от оси Z → Z положительно.
    Contour contour;

    ASSERT_EQ(contour.append(point(10.0, 0.0)), AppendResult::Ok);

    Element line;
    line.kind = ElementKind::Line;
    line.line.length = given(20.0);
    line.line.a1 = given(30.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 20.0, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, 17.321, 0.001);
    EXPECT_EQ(contour.block(1).x.state, FieldState::Computed);
    EXPECT_EQ(contour.block(1).z.state, FieldState::Computed);
}

TEST(Contour, AmbiguousRayMeetsCircle) {
    // Доопределение с двумя корнями: луч 45° из (0,0) пересекает
    // окружность-носитель дуги (центр (10,−2), R=10) в двух точках
    // (0.2583; 0.2583) и (7.7417; 7.7417) → Multiple, append возвращает
    // Ambiguous, дуга не добавлена (выбор варианта — уровень выше).
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element ray;
    ray.kind = ElementKind::Line;
    ray.line.a1 = given(45.0);
    ASSERT_EQ(contour.append(ray), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);

    Element arc;
    arc.kind = ElementKind::Arc;
    arc.arc.i = given(10.0);
    arc.arc.k = given(-2.0);
    arc.radius = given(10.0);
    EXPECT_EQ(contour.append(arc), AppendResult::Ambiguous);
    EXPECT_EQ(contour.size(), 2u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Multiple);
}

TEST(Contour, ArcOver180ViaCarrier) {
    // Дуга-носитель (центр (10,0), R=10) без конца доопределяется линией
    // с явным концом (18.6603, 0) под 0°: обратный луч (180°) из конца
    // пересекает окружность в (18.6603, −5); второй корень за началом луча.
    // Размах дуги против часовой: радиал начала −90°, конца 120° → 210° > 180°.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element arc;
    arc.kind = ElementKind::Arc;
    arc.arc.i = given(10.0);
    arc.arc.k = given(0.0);
    arc.radius = given(10.0);
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);

    Element line;
    line.kind = ElementKind::Line;
    line.x = given(18.6603);
    line.z = given(0.0);
    line.line.a1 = given(0.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 18.6603, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, -5.0, 0.001);
    EXPECT_EQ(contour.block(1).x.state, FieldState::Computed);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).z.value, 0.0, 0.001);
}

TEST(Contour, Example7BothDirectionsZ) {
    // Пример 7: движение в +Z и в −Z — ядро не навязывает монотонное
    // направление Z (D-004). Находка З2 аудита 2026-11-20.
    Contour contour;

    ASSERT_EQ(contour.append(point(10.0, 0.0)), AppendResult::Ok);

    ASSERT_EQ(contour.append(lineToEnd(20.0, 10.0)), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(30.0, -5.0)), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    // Начало второго отрезка — конец первого (непрерывность, D-005),
    // движение было в +Z, затем в −Z.
    EXPECT_NEAR(contour.startOf(1).z, 0.0, 0.001);
    EXPECT_NEAR(contour.startOf(2).z, 10.0, 0.001);
    EXPECT_NEAR(contour.block(2).z.value, -5.0, 0.001);
}

TEST(Contour, NegativeXAllowed) {
    // D-019: ядро допускает отрицательный X и X=0 — ограничения конкретного
    // режима обработки не зашиваются в общее ядро. Находка З4 аудита.
    Contour contour;

    ASSERT_EQ(contour.append(point(-20.0, 0.0)), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(0), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(0).x.value, -20.0, 0.001);

    ASSERT_EQ(contour.append(lineToEnd(-45.0, 10.0)), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, -45.0, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, 10.0, 0.001);
    EXPECT_NEAR(contour.startOf(1).x, -20.0, 0.001);
}

TEST(Contour, AxisAlignedLineExactCoordinates) {
    // Находка владельца 2026-11-21 (наблюдение 5 приёмки): осевая линия a1=90
    // считала конец через sin/cos, и «неизменяемая» координата уходила на
    // ~1e-16 (2.0 → 1.9999999999999993). Снап осевых углов (U9/D-028) даёт
    // точные координаты: «координата не меняется» означает точное равенство.
    Contour contour;

    ASSERT_EQ(contour.append(point(2.0, 7.0)), AppendResult::Ok);

    Element vertical;
    vertical.kind = ElementKind::Line;
    vertical.line.length = given(3.0);
    vertical.line.a1 = given(90.0);  // вдоль X: X меняется, Z не меняется
    ASSERT_EQ(contour.append(vertical), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);

    EXPECT_EQ(contour.block(1).z.value, 7.0);  // ровно, не 6.999…93
    EXPECT_EQ(contour.block(1).x.value, 5.0);  // ровно 2 + 3
}

TEST(Contour, AxisAlignedIntersectionExact) {
    // Пересечение осевых носителей (снап в пересечениях, U9/D-028): точка
    // соединения двух перпендикулярных лучей точна в обеих координатах.
    Contour contour;

    ASSERT_EQ(contour.append(point(1.0, 2.0)), AppendResult::Ok);

    // Линия-луч вдоль X: a1=90, только X=4 (вторая координата свободна).
    Element ray;
    ray.kind = ElementKind::Line;
    ray.line.a1 = given(90.0);
    ray.x = given(4.0);
    ASSERT_EQ(contour.append(ray), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);

    EXPECT_EQ(contour.block(1).z.value, 2.0);  // ровно унаследованная Z
    EXPECT_EQ(contour.block(1).x.value, 4.0);
}
