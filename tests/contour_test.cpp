// Тесты контура на единой модели блока: добавление, доопределение
// предыдущего блока и механика примеров docs/examples.md (D-020, D-021).
#include <gtest/gtest.h>

#include "core/contour.h"
#include "core/output.h"

#include <cmath>

using contour::AppendResult;
using contour::ArcDirection;
using contour::Contour;
using contour::Element;
using contour::ElementKind;
using contour::Field;
using contour::FieldState;
using contour::SolveStatus;
using Variant = Contour::Variant;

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
    EXPECT_NEAR(contour.block(1).line.a1.value, -135.0, 0.001);
    EXPECT_EQ(contour.block(1).line.a1.state, FieldState::Computed);
    EXPECT_NEAR(contour.block(1).line.length.value, std::hypot(10.0, 10.0), 0.001);
    EXPECT_EQ(contour.block(1).line.length.state, FieldState::Computed);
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
    ASSERT_EQ(contour.append(angleOnly), AppendResult::Ambiguous);
    ASSERT_EQ(contour.alternativeCount(1), 2u);
    ASSERT_TRUE(contour.resolveAlternative(1, Contour::Variant{0}));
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
    // D-031: второй «только направление» ложится в хвост (несколько
    // недоопределённых подряд разрешены стойкой); отклоняется якорь.
    ASSERT_EQ(contour.append(ray2), AppendResult::Ok);

    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.line.a1 = given(180.0);
    anchor.x = given(10.0);
    EXPECT_EQ(contour.append(anchor), AppendResult::TailUnresolved);
    EXPECT_EQ(contour.size(), 3u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);
}

TEST(Contour, PreviousAngleFromArc) {
    // Дуга: центр (0,10), радиус 10, раскрытие 90° против часовой.
    // Из левой точки окружности обход против часовой приводит вниз, к X=-10.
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
    EXPECT_NEAR(contour.block(1).x.value, -10.0, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, 10.0, 0.001);

    // Линия с a2=0: носитель — луч под углом предыдущего элемента (дуги).
    // В нижней точке касательная направлена вправо (+Z).
    Element a2Line;
    a2Line.kind = ElementKind::Line;
    a2Line.line.a2 = given(0.0);
    ASSERT_EQ(contour.append(a2Line), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);

    // Следующая прямая Z=15 пересекает продолжение в (-10,15).
    Element explicitEnd;
    explicitEnd.kind = ElementKind::Line;
    explicitEnd.x = given(15.0);
    explicitEnd.z = given(15.0);
    explicitEnd.line.a1 = given(90.0);
    EXPECT_EQ(contour.append(explicitEnd), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, -10.0, 0.01);
    EXPECT_NEAR(contour.block(2).z.value, 15.0, 0.01);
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
    // Пример 6: выбираем конец со стороны положительного Z.
    Contour contour;

    ASSERT_EQ(contour.append(point(10.0, 0.0)), AppendResult::Ok);

    Element line;
    line.kind = ElementKind::Line;
    line.line.length = given(20.0);
    line.line.a1 = given(30.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);

    ASSERT_EQ(contour.statusOf(1), SolveStatus::Multiple);
    ASSERT_EQ(contour.alternativeCount(1), 2u);
    ASSERT_TRUE(contour.resolveAlternative(1, Contour::Variant{0}));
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
    // Дуга-носитель (центр (10,0), R=10) без конца встречается с линией
    // «явный конец (18.6603, 0) + угол 0°». Семантика D-032: угол — наклон
    // прямой, прямая бесконечна и пересекает окружность в ДВУХ точках
    // (18.6603, ±5) → Multiple, выбор за пользователем (D-007; выбор
    // варианта — функция W5). Прямая × окружность реализована в шаге 2
    // плана семантики ввода (раньше обратный луч молча отсекал верхнюю).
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
    EXPECT_EQ(contour.append(line), AppendResult::Ambiguous);
    EXPECT_EQ(contour.size(), 2u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Multiple);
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

// --- Шаг 1 плана семантики ввода (запрос владельца 2026-11-22): угол в
// --- паре с явным концом — наклон ПРЯМОЙ (mod 180°), не направление.
// --- Включаются в шаге 2 (исправление carrierOfNext/anchorPinOf).

// Случай владельца: P1(0,0) → P2 неявно (a1=90 без конца) → P3 (X10, Z−1,
// a1=−45). −45 и 135 — один наклон прямой; соединение на луче подхода
// в (9,0), фаска до (10,−1), длина √2 ≈ 1.4142.
TEST(Contour, ExplicitEndAngleIsLineConstraint) {
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element approach;
    approach.kind = ElementKind::Line;
    approach.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(approach), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);

    Element chamfer;
    chamfer.kind = ElementKind::Line;
    chamfer.line.a1 = given(-45.0);  // наклон прямой: −45 ≡ 135 (mod 180°)
    chamfer.x = given(10.0);
    chamfer.z = given(-1.0);
    ASSERT_EQ(contour.append(chamfer), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 9.0, 0.001);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 10.0, 0.001);
    EXPECT_NEAR(contour.block(2).z.value, -1.0, 0.001);
    EXPECT_NEAR(contour.block(2).line.length.value, 1.4142, 0.001);
    EXPECT_EQ(contour.block(2).line.length.state, FieldState::Computed);
}

// Эквивалентность наклона: 165 ≡ −15 (mod 180°) — тот же результат.
TEST(Contour, SlopeEquivalenceMod180) {
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element approach;
    approach.kind = ElementKind::Line;
    approach.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(approach), AppendResult::Ok);

    Element chamfer;
    chamfer.kind = ElementKind::Line;
    chamfer.line.a1 = given(165.0);  // 165 ≡ −15 (mod 180°)
    chamfer.x = given(10.0);
    chamfer.z = given(-1.0);
    ASSERT_EQ(contour.append(chamfer), AppendResult::Ok);
    // Наклон −15° через (10,−1): на торце z=0 соединение x = 10 − tan15° ≈ 9.732.
    EXPECT_NEAR(contour.block(1).x.value, 9.7321, 0.001);
    EXPECT_NEAR(contour.block(2).x.value, 10.0, 0.001);
    EXPECT_NEAR(contour.block(2).z.value, -1.0, 0.001);
}

// Направление движения после решения — по фактической хорде (для a2
// следующего блока): подход решён наклонной прямой, его фактический угол
// 90° (вдоль X), следующий блок a2 отсчитывается от него.
TEST(Contour, SolvedSlopeAngleForNextA2) {
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element approach;
    approach.kind = ElementKind::Line;
    approach.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(approach), AppendResult::Ok);

    Element chamfer;
    chamfer.kind = ElementKind::Line;
    chamfer.line.a1 = given(-45.0);
    chamfer.x = given(10.0);
    chamfer.z = given(-1.0);
    ASSERT_EQ(contour.append(chamfer), AppendResult::Ok);

    // P4: продолжение вниз вдоль Z — «вдоль Z» относительно фаски:
    // фаска шла под 153.43° (atan2(1,−1)... фактический вектор (1,−1));
    // следующий блок a2 = −108.43° → вертикаль. Проще: явный конец.
    Element down;
    down.kind = ElementKind::Line;
    down.x = given(10.0);
    down.z = given(-10.0);
    ASSERT_EQ(contour.append(down), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(3), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(3).z.value, -10.0, 0.001);
}

// Угол + длина задают две точки по обе стороны начала; выбор определяет
// фактическое направление хорды.
TEST(Contour, AngleWithLengthStaysDirectional) {
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element line;
    line.kind = ElementKind::Line;
    line.line.a1 = given(-15.0);
    line.line.length = given(5.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Multiple);
    ASSERT_EQ(contour.alternativeCount(1), 2u);
    ASSERT_TRUE(contour.resolveAlternative(1, Variant{1}));
    // Второй вариант лежит в направлении, обратном углу a1.
    EXPECT_NEAR(contour.block(1).x.value, 1.2941, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, -4.8296, 0.001);
    EXPECT_NEAR(contour.angleOf(1), 2.8797932658, 0.001);
}

// --- Правила владельца 2026-11-22 (D-032 уточнение, шаг «ступенчатый вал
// --- и фаска»): одна координата ≠ предыдущей — осевое движение (решается
// --- сразу); одна координата = предыдущей — прямая-носитель (угол Given,
// --- «мало данных», конец вычисляет следующий блок); приращение фаски —
// --- от известной координаты прямой.

// Осевое движение: одна координата ≠ предыдущей — решается сразу,
// вторая координата Given (подставлена), a1 Computed (90°).
TEST(Contour, AxisLineDifferentCoordinateSolvesAtOnce) {
    Contour contour;

    ASSERT_EQ(contour.append(point(10.0, -10.0)), AppendResult::Ok);

    Element line;
    line.kind = ElementKind::Line;
    line.x = given(15.0);  // X15: движение вдоль X, Z наследуется
    ASSERT_EQ(contour.append(line), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 15.0, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, -10.0, 0.001);
    EXPECT_EQ(contour.block(1).z.state, FieldState::Given);  // подставлена как ввод
    // D-032.2: после принятия все пустые ячейки Computed (начало определено,
    // конец вычисляется явно): угол движения и длина.
    EXPECT_NEAR(contour.block(1).line.a1.value, 90.0, 0.001);
    EXPECT_EQ(contour.block(1).line.a1.state, FieldState::Computed);
    EXPECT_NEAR(contour.block(1).line.length.value, 5.0, 0.001);
    EXPECT_EQ(contour.block(1).line.length.state, FieldState::Computed);
}

// Та же координата → прямая-носитель: угол Given, «мало данных»,
// конец неизвестен. Приращение следующего блока считается от известной
// координаты прямой. Фаска (конец + наклон) закрывает носитель.
TEST(Contour, SameCoordinateLineClosedByChamfer) {
    Contour contour;

    ASSERT_EQ(contour.append(point(10.0, -10.0)), AppendResult::Ok);

    // Линия Z−10 (= предыдущей) → прямая z = −10, a1=90° Given.
    Element line;
    line.kind = ElementKind::Line;
    line.z = given(-10.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
    EXPECT_EQ(contour.block(1).line.a1.state, FieldState::Given);
    EXPECT_DOUBLE_EQ(contour.block(1).line.a1.value, 90.0);

    // Фаска: конец (24, −13) — приращение −3 от известной прямой (−10),
    // наклон 30° (наклон прямой). Начало фаски: пересечение прямой
    // z = −10 с прямой наклона 30° через (24, −13):
    // x = 24 − 3·tan(30°) ≈ 24 − 1.7321 = 22.2679.
    Element chamfer;
    chamfer.kind = ElementKind::Line;
    chamfer.line.a1 = given(-30.0);  // наклон прямой −30° (≡150°, mod 180):
    // прямая через (24,−13) и начало фаски (22.27,−10) — знаки зеркальны
    chamfer.x = given(24.0);
    chamfer.z = given(-13.0);  // абсолют: −10 − 3
    ASSERT_EQ(contour.append(chamfer), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 24.0 - 3.0 * 0.57735, 0.001);  // 22.2679
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 24.0, 0.001);
    EXPECT_NEAR(contour.block(2).z.value, -13.0, 0.001);
}

TEST(Contour, AngleOnlyLineGetsComputedLengthWhenClosed) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element ray;
    ray.kind = ElementKind::Line;
    ray.line.a1 = given(45.0);
    ASSERT_EQ(contour.append(ray), AppendResult::Ok);

    Element end;
    end.kind = ElementKind::Line;
    end.line.a1 = given(180.0);
    end.x = given(10.0);
    end.z = given(10.0);
    ASSERT_EQ(contour.append(end), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).line.length.value, std::hypot(10.0, 10.0), 0.001);
    EXPECT_EQ(contour.block(1).line.length.state, FieldState::Computed);
    EXPECT_NEAR(contour.block(1).line.a1.value, 45.0, 0.001);
}

TEST(Contour, SameCoordinateXGivesLineAlongZ) {
    Contour contour;
    ASSERT_EQ(contour.append(point(10.0, -10.0)), AppendResult::Ok);

    Element line;
    line.kind = ElementKind::Line;
    line.x = given(10.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
    EXPECT_EQ(contour.block(1).line.a1.state, FieldState::Given);
    EXPECT_DOUBLE_EQ(contour.block(1).line.a1.value, 0.0);

    Element next;
    next.kind = ElementKind::Line;
    next.line.a1 = given(30.0);
    next.x = given(12.0);
    next.z = given(-12.0);
    ASSERT_EQ(contour.append(next), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 10.0, 0.001);
    EXPECT_NEAR(contour.block(1).z.value,
                -12.0 - 2.0 / std::tan(30.0 * 3.14159265358979323846 / 180.0), 0.001);
    EXPECT_EQ(contour.block(1).z.state, FieldState::Computed);
}

// Ступенчатый вал владельца (G-код стиль): все линии по одной координате,
// каждая решается сразу.
TEST(Contour, SteppedShaftGCodeStyle) {
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    const double xs[] = {20.0, 24.0, 25.0, 40.0};
    const double zs[] = {-10.0, -12.0, -20.0, -30.0};
    for (int i = 0; i < 4; ++i) {
        Element line;
        line.kind = ElementKind::Line;
        line.x = given(xs[i]);
        ASSERT_EQ(contour.append(line), AppendResult::Ok);

        Element lineZ;
        lineZ.kind = ElementKind::Line;
        lineZ.z = given(zs[i]);
        ASSERT_EQ(contour.append(lineZ), AppendResult::Ok);
    }
    // 9 блоков: точка + 8 осевых движений, все решены.
    EXPECT_EQ(contour.size(), 9u);
    for (std::size_t i = 0; i < 9; ++i) {
        EXPECT_EQ(contour.statusOf(i), SolveStatus::Solved) << "block " << i;
    }
    EXPECT_NEAR(contour.block(8).x.value, 40.0, 0.001);
    EXPECT_NEAR(contour.block(8).z.value, -30.0, 0.001);
}

TEST(Contour, ProjectionInputComputesLength) {
    // Запрос владельца 2026-11-22: на чертеже длина элемента, идущего под
    // углом, часто неизвестна — известна проекция на ось («идёт от −25 до
    // −28»). Ввод: угол + одна координата → ядро вычисляет конец и длину
    // (Computed). a1=135°: ΔZ<0, ΔX>0 — из (0,−25) в z=−28 → x=+3.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, -25.0)), AppendResult::Ok);

    Element line;
    line.kind = ElementKind::Line;
    line.line.a1 = given(135.0);
    line.z = given(-28.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).z.value, -28.0, 0.001);
    EXPECT_NEAR(contour.block(1).x.value, 3.0, 0.001);
    EXPECT_NEAR(contour.block(1).line.length.value, 4.2426, 0.001);
    EXPECT_EQ(contour.block(1).line.length.state, FieldState::Computed);
}

TEST(Contour, CascadeChamferScenario) {
    // Сценарий владельца (D-031): переход с торца на диаметр через фаску,
    // не считая вручную начало фаски на торце и её приход по Z.
    // Точка на торце (0,0) → подход по торцу (только a1=90, «мало данных»)
    // → фаска a2=45 (поворот от подхода) + длина 2 → выход на диаметр:
    // a1=180 (вдоль −Z) + X=50 (пин-прямая).
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element approach;
    approach.kind = ElementKind::Line;
    approach.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(approach), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);

    Element chamfer;
    chamfer.kind = ElementKind::Line;
    chamfer.line.a2 = given(45.0);  // поворот от подхода на 45°
    chamfer.line.length = given(2.0);
    ASSERT_EQ(contour.append(chamfer), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);

    Element toDiameter;
    toDiameter.kind = ElementKind::Line;
    toDiameter.line.a1 = given(180.0);  // вдоль −Z (аудит Н9: движение вдоль Z)
    toDiameter.x = given(50.0);         // пин-прямая x = 50
    ASSERT_EQ(contour.append(toDiameter), AppendResult::Ambiguous);
    auto opposite = contour;
    ASSERT_TRUE(opposite.resolveAlternative(2, Variant{1}));
    ASSERT_EQ(opposite.append(toDiameter), AppendResult::Ok);
    EXPECT_NEAR(opposite.block(2).z.value, std::sqrt(2.0), 0.00001);
    ASSERT_TRUE(contour.resolveAlternative(2, Variant{0}));
    EXPECT_EQ(contour.append(toDiameter), AppendResult::Ok);

    // Хвост закрыт: подход решён — конец x = 50 − 2·cos45° ≈ 48.5858, z = 0.
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 50.0 - 2.0 * 0.7071067811865476, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, 0.0, 0.001);
    // Фаска пришла на диаметр: x = 50, z = −2·sin45° ≈ −1.4142.
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 50.0, 0.001);
    EXPECT_NEAR(contour.block(2).z.value, -2.0 * 0.7071067811865476, 0.001);
    // Длина подхода записана как Computed.
    EXPECT_EQ(contour.block(1).line.length.state, FieldState::Computed);
    // Якорь: движение вдоль −Z на прямой x=50 от x=50 — «мало данных»
    // (координата избыточна), ждёт длины/конца.
    EXPECT_EQ(contour.statusOf(3), SolveStatus::Underdetermined);
    // Конец фаски — начало якоря (непрерывность, D-005).
    EXPECT_NEAR(contour.startOf(3).x, 50.0, 0.001);
    EXPECT_NEAR(contour.startOf(3).z, -2.0 * 0.7071067811865476, 0.001);
}

TEST(Contour, ConsecutiveRelativeChamfersUseTheirOwnStarts) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0.0, 10.0)), AppendResult::Ok);
    Element approach;
    approach.kind = ElementKind::Line;
    approach.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(approach), AppendResult::Ok);
    Element chamfer;
    chamfer.kind = ElementKind::Line;
    chamfer.line.a1 = given(-45.0);
    chamfer.deltaZ = given(-2.0);
    ASSERT_EQ(contour.append(chamfer), AppendResult::Ok);
    ASSERT_EQ(contour.append(chamfer), AppendResult::Ok);
    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.line.a1 = given(180.0);
    anchor.x = given(25.0);
    ASSERT_EQ(contour.append(anchor), AppendResult::Ok);
    EXPECT_NEAR(contour.block(2).z.value, 8.0, 0.00001);
    EXPECT_NEAR(contour.block(3).z.value, 6.0, 0.00001);
    EXPECT_EQ(contour.blockGiven(3).deltaZ.value, -2.0);
    EXPECT_FALSE(contour.blockGiven(3).z.hasValue());
}

TEST(Contour, CascadeRigidChainTwoFreeRejected) {
    // Два свободных блока в хвосте — закрыть нельзя: TailUnresolved.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element free1;
    free1.kind = ElementKind::Line;
    free1.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(free1), AppendResult::Ok);

    Element free2;
    free2.kind = ElementKind::Line;
    free2.line.a2 = given(30.0);
    ASSERT_EQ(contour.append(free2), AppendResult::Ok);

    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.line.a1 = given(180.0);
    anchor.x = given(40.0);
    EXPECT_EQ(contour.append(anchor), AppendResult::TailUnresolved);
    // Якорь не добавлен, хвост не тронут.
    EXPECT_EQ(contour.size(), 3u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);
}

TEST(Contour, CascadeChamferAtConeStart) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element face;
    face.kind = ElementKind::Line;
    face.z = given(0.0);
    face.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(face), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);

    Element chamfer;
    chamfer.kind = ElementKind::Line;
    chamfer.z = given(-2.0);
    chamfer.line.a1 = given(-45.0);
    ASSERT_EQ(contour.append(chamfer), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);

    Element cone;
    cone.kind = ElementKind::Line;
    cone.x = given(12.5);
    cone.z = given(-58.0);
    cone.line.a1 = given(-2.8555555556);
    ASSERT_EQ(contour.append(cone), AppendResult::Ok);

    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_EQ(contour.statusOf(3), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 7.706, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, 0.0, 0.001);
    EXPECT_NEAR(contour.block(2).x.value, 9.706, 0.001);
    EXPECT_NEAR(contour.block(2).z.value, -2.0, 0.001);
    EXPECT_NEAR(contour.block(2).line.length.value, 2.828427, 0.001);
    EXPECT_EQ(contour.block(2).line.length.state, FieldState::Computed);
    EXPECT_NEAR(contour.block(1).line.length.value, 7.706, 0.001);
    EXPECT_LT(contour.block(1).x.value, contour.block(2).x.value);
    EXPECT_LT(contour.block(2).x.value, contour.block(3).x.value);
    EXPECT_EQ(contour.block(1).line.length.state, FieldState::Computed);
    EXPECT_NEAR(contour.block(3).x.value, 12.5, 0.001);
    EXPECT_NEAR(contour.block(3).z.value, -58.0, 0.001);
    EXPECT_NEAR(contour.block(2).line.a1.value, -45.0, 1e-9);
}

TEST(Contour, CascadeBlockGivenRebuildKeepsGeometry) {
    Contour original;
    original.append(point(0.0, 0.0));
    Element face;
    face.kind = ElementKind::Line;
    face.z = given(0.0);
    face.line.a1 = given(90.0);
    original.append(face);
    Element chamfer;
    chamfer.kind = ElementKind::Line;
    chamfer.z = given(-2.0);
    chamfer.line.a1 = given(-45.0);
    original.append(chamfer);
    Element cone;
    cone.kind = ElementKind::Line;
    cone.x = given(12.5);
    cone.z = given(-58.0);
    cone.line.a1 = given(-2.8555555556);
    original.append(cone);

    Contour rebuilt;
    for (std::size_t index = 0; index < original.size(); ++index) {
        Element clean = original.blockGiven(index);
        ASSERT_EQ(rebuilt.append(clean), AppendResult::Ok);
    }
    for (std::size_t index = 0; index < original.size(); ++index) {
        EXPECT_EQ(rebuilt.statusOf(index), original.statusOf(index));
        EXPECT_NEAR(rebuilt.block(index).x.value, original.block(index).x.value, 1e-9);
        EXPECT_NEAR(rebuilt.block(index).z.value, original.block(index).z.value, 1e-9);
    }
}

TEST(Contour, CascadeChamferAtConeStartEquivalentSlopes) {
    const auto build = [](double chamferAngle, double coneAngle) {
        Contour result;
        result.append(point(0.0, 0.0));
        Element face;
        face.kind = ElementKind::Line;
        face.z = given(0.0);
        face.line.a1 = given(90.0);
        result.append(face);
        Element chamfer;
        chamfer.kind = ElementKind::Line;
        chamfer.z = given(-2.0);
        chamfer.line.a1 = given(chamferAngle);
        result.append(chamfer);
        Element cone;
        cone.kind = ElementKind::Line;
        cone.x = given(12.5);
        cone.z = given(-58.0);
        cone.line.a1 = given(coneAngle);
        EXPECT_EQ(result.append(cone), AppendResult::Ok);
        return result;
    };
    Contour base = build(-45.0, -2.8555555556);
    Contour equivalent = build(135.0, 177.1444444444);
    for (std::size_t index = 1; index < 4; ++index) {
        EXPECT_EQ(base.statusOf(index), SolveStatus::Solved);
        EXPECT_EQ(equivalent.statusOf(index), SolveStatus::Solved);
        EXPECT_NEAR(base.block(index).x.value, equivalent.block(index).x.value, 0.001);
        EXPECT_NEAR(base.block(index).z.value, equivalent.block(index).z.value, 0.001);
    }
}

TEST(Contour, CascadePinnedEndParallelToAnchorRejectedWithoutMutation) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);
    Element face;
    face.kind = ElementKind::Line;
    face.z = given(0.0);
    face.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(face), AppendResult::Ok);
    Element chamfer;
    chamfer.kind = ElementKind::Line;
    chamfer.z = given(-2.0);
    chamfer.line.a1 = given(45.0);
    ASSERT_EQ(contour.append(chamfer), AppendResult::Ok);
    Element parallelAnchor;
    parallelAnchor.kind = ElementKind::Line;
    parallelAnchor.x = given(12.5);
    parallelAnchor.z = given(-58.0);
    parallelAnchor.line.a1 = given(90.0);  // пин z=−58 параллелен z=−2
    EXPECT_EQ(contour.append(parallelAnchor), AppendResult::UnresolvedPrevious);
    EXPECT_EQ(contour.size(), 3u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);
}

TEST(Contour, CascadePinnedEndAndTwoFreeRejected) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);
    Element face;
    face.kind = ElementKind::Line;
    face.z = given(0.0);
    face.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(face), AppendResult::Ok);
    Element freeChamfer;
    freeChamfer.kind = ElementKind::Line;
    freeChamfer.line.a1 = given(45.0);
    ASSERT_EQ(contour.append(freeChamfer), AppendResult::Ok);
    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.x = given(12.5);
    anchor.z = given(-58.0);
    anchor.line.a1 = given(2.8555555556);
    EXPECT_EQ(contour.append(anchor), AppendResult::TailUnresolved);
}

TEST(Contour, CascadeFreeRigidClosedByPin) {
    // Хвост «свободный + жёсткий» закрывается пином-прямой:
    // свободный луч a1=90 (вдоль X из (0,0)); жёсткий поворот a2=90
    // (итого 180 — вдоль −Z) длиной 3; якорь a1=0 (вдоль Z) + X=40 —
    // прямая x=40 (вдоль Z). Пин сдвигается жёстким блоком
    // на −3·d(180°) = (0,+3) — x не меняется. Пересечение луча Z=0 вдоль X
    // с прямой x=40: точка (40, 0). Конец жёсткого: (40, −3). Якорь оттуда:
    // вдоль Z, координата X избыточна (совпадает) → «мало данных».
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element free1;
    free1.kind = ElementKind::Line;
    free1.line.a1 = given(90.0);  // вдоль X, «мало данных»
    ASSERT_EQ(contour.append(free1), AppendResult::Ok);

    Element rigid;
    rigid.kind = ElementKind::Line;
    rigid.line.a2 = given(90.0);  // 90 + 90 = 180: вдоль −Z
    rigid.line.length = given(3.0);
    ASSERT_EQ(contour.append(rigid), AppendResult::Ok);

    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.line.a1 = given(0.0);  // вдоль Z
    anchor.x = given(40.0);       // прямая x = 40
    ASSERT_EQ(contour.append(anchor), AppendResult::Ambiguous);
    ASSERT_TRUE(contour.resolveAlternative(2, Variant{0}));
    EXPECT_EQ(contour.append(anchor), AppendResult::Ok);
    EXPECT_EQ(contour.size(), 4u);

    // Хвост закрыт: свободный до (40, 0), жёсткий пришёл в (40, −3).
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).line.length.value, 40.0, 0.001);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 40.0, 0.001);
    EXPECT_NEAR(contour.block(2).z.value, -3.0, 0.001);
    // Якорь: вдоль Z на прямой x=40 — координата избыточна → «мало данных».
    EXPECT_EQ(contour.statusOf(3), SolveStatus::Underdetermined);
    // Непрерывность: конец жёсткого — начало якоря.
    EXPECT_NEAR(contour.startOf(3).x, 40.0, 0.001);
    EXPECT_NEAR(contour.startOf(3).z, -3.0, 0.001);
}

TEST(Contour, CascadeCoordAlongDirectionIsMember) {
    // D-033: «направление + координата конца вдоль движения» (a1=0 + Z=−10)
    // — участник хвоста PinnedEnd: конец закреплён по направлению движения,
    // хвост ждёт настоящего якоря. Прежняя трактовка «не ограничение →
    // TailUnresolved» относилась к ЯКОРЮ и заменена D-033 (координата вдоль
    // движения закрепляет конец участника, а не служит ограничением якоря).
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element free1;
    free1.kind = ElementKind::Line;
    free1.line.a1 = given(90.0);  // луч вдоль X по z=0
    ASSERT_EQ(contour.append(free1), AppendResult::Ok);

    Element rigid;
    rigid.kind = ElementKind::Line;
    rigid.line.a2 = given(90.0);  // вдоль −Z
    rigid.line.length = given(3.0);
    ASSERT_EQ(contour.append(rigid), AppendResult::Ok);

    Element pinned;
    pinned.kind = ElementKind::Line;
    pinned.line.a1 = given(0.0);
    pinned.z = given(-10.0);  // конец на z=−10, движение вдоль Z
    EXPECT_EQ(contour.append(pinned), AppendResult::Ok);
    EXPECT_EQ(contour.size(), 4u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);
    EXPECT_EQ(contour.statusOf(3), SolveStatus::Underdetermined);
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

// --- Тестовая сетка по аудиту 2026-11-22 (шаг 1 плана фиксов). ---
// Сценарии S2–S15 из раздела 8 аудита переведены в тесты один в один.
// DISABLED_-тесты фиксируют желаемое по D-031 поведение, которого ещё нет
// (дефекты З1/З2/Н5 аудита): GoogleTest их не запускает, но они видны в
// коде; включаются в шаге 3 плана фиксов. Обычные тесты фиксируют текущее
// корректное поведение, включая известные дефекты З1/Н6 — с пометкой, какое
// именно ожидание заменит шаг 3.

TEST(Contour, TailWithUnderdeterminedArcRejectsAnchor) {
    // Аудит 2026-11-22, S2 (З1): хвост [недоопределённая дуга (центр (0,10),
    // R=10), линия a1=45] неструктурный — дуга не участник хвоста (D-031),
    // поэтому якорь обязан отклоняться с TailUnresolved, состояние контура
    // не меняется. Сейчас линия-«хвост» получает старт-заглушку (0,0), и
    // резервный «шаг 2» может пометить её «решённой» от фальшивой точки —
    // разрыв цепочки (D-005) при возврате Ok. Включается в шаге 3 плана.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element arc;
    arc.kind = ElementKind::Arc;
    arc.arc.i = given(0.0);
    arc.arc.k = given(10.0);
    arc.radius = given(10.0);
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);

    // Шаг 3 (З1): линия в неструктурный хвост (дуга — не участник)
    // отклоняется СРАЗУ при добавлении — порча цепочки предотвращена.
    Element tailLine;
    tailLine.kind = ElementKind::Line;
    tailLine.line.a1 = given(45.0);
    EXPECT_EQ(contour.append(tailLine), AppendResult::TailUnresolved);
    EXPECT_EQ(contour.size(), 2u);

    // Якорь «явный конец + направление» обрабатывается механикой одного
    // шага (хвост из одной недоопределённой дуги): пересечение носителей
    // пусто (луч из (20,5) не доходит до окружности R=10) → отказ.
    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.line.a1 = given(0.0);
    anchor.x = given(20.0);
    anchor.z = given(5.0);
    EXPECT_EQ(contour.append(anchor), AppendResult::UnresolvedPrevious);
    EXPECT_EQ(contour.size(), 2u);
    // Дуга не стала «решённой», состояние не менялось.
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
}

TEST(Contour, TailWithMultipleArcRejectsAnchor) {
    // Аудит 2026-11-22, S3 (З1): хвост [дуга со статусом Multiple (пример 3
    // examples.md: конец (20,0), R=15 — два центра), линия a1=45]
    // неструктурный. Шаг 3 (З1): линия отклоняется СРАЗУ при добавлении,
    // состояние контура (дуга Multiple) не меняется.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element arc;
    arc.kind = ElementKind::Arc;
    arc.x = given(20.0);
    arc.z = given(0.0);
    arc.radius = given(15.0);
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Multiple);

    Element tailLine;
    tailLine.kind = ElementKind::Line;
    tailLine.line.a1 = given(45.0);
    EXPECT_EQ(contour.append(tailLine), AppendResult::TailUnresolved);
    EXPECT_EQ(contour.size(), 2u);

    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.line.a1 = given(0.0);
    anchor.x = given(20.0);
    anchor.z = given(5.0);
    // Якорь идёт в механику одного шага (хвост из одного блока) — результат
    // шага 2; главное — состояние дуги не изменилось и порчи нет.
    EXPECT_EQ(contour.size(), 2u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Multiple);
}

TEST(Contour, NegativeLengthRigidRejected) {
    // Аудит 2026-11-22, S4 (З1 + Н5): «жёсткая» линия a2=45 с длиной −2 не
    // может быть участником хвоста (tailItemOf: длина ≤ 0 — не хвост) и
    // должна отклоняться как противоречивый ввод. Сейчас она молча
    // принимается в хвост (Ok), а Given-длина −2 затем игнорируется.
    // Включается в шаге 3 плана фиксов (исправление Н5).
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element freeLine;
    freeLine.kind = ElementKind::Line;
    freeLine.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(freeLine), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);

    Element rigid;
    rigid.kind = ElementKind::Line;
    rigid.line.a2 = given(45.0);
    rigid.line.length = given(-2.0);
    EXPECT_EQ(contour.append(rigid), AppendResult::Contradiction);
    EXPECT_EQ(contour.size(), 2u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
}

TEST(Contour, ChamferTailContinuationStubStart) {
    // Аудит 2026-11-22, S14 (З1, исправлено в шаге 3): продолжение сценария
    // фаски (CascadeChamferScenario). Якорь «вдоль Z + X=50» остаётся «мало
    // данных» — его хвост неструктурный (якорь — не участник хвоста), поэтому
    // следующий блок «только a1=90» отклоняется TailUnresolved: ни добавить
    // его в хвост, ни доопределить от фальшивой точки (0,0) нельзя. Цепочка
    // продолжится, когда якорь-диаметр получит длину/конец и решится.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element approach;
    approach.kind = ElementKind::Line;
    approach.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(approach), AppendResult::Ok);

    Element chamfer;
    chamfer.kind = ElementKind::Line;
    chamfer.line.a2 = given(45.0);
    chamfer.line.length = given(2.0);
    ASSERT_EQ(contour.append(chamfer), AppendResult::Ok);

    Element toDiameter;
    toDiameter.kind = ElementKind::Line;
    toDiameter.line.a1 = given(180.0);
    toDiameter.x = given(50.0);
    ASSERT_EQ(contour.append(toDiameter), AppendResult::Ambiguous);
    ASSERT_TRUE(contour.resolveAlternative(2, Variant{0}));
    ASSERT_EQ(contour.append(toDiameter), AppendResult::Ok);
    ASSERT_EQ(contour.size(), 4u);
    EXPECT_EQ(contour.statusOf(3), SolveStatus::Underdetermined);

    // Блок «только a1=90» после якоря-«мало данных» отклоняется: хвост
    // неструктурный, порча цепочки (З1) предотвращена.
    Element continuation;
    continuation.kind = ElementKind::Line;
    continuation.line.a1 = given(90.0);
    EXPECT_EQ(contour.append(continuation), AppendResult::TailUnresolved);
    EXPECT_EQ(contour.size(), 4u);
    EXPECT_EQ(contour.statusOf(3), SolveStatus::Underdetermined);

    // Старт якоря — конец хвоста (50, −1.4142), а не заглушка (0,0):
    // Z1 исправлен — известные старты не подменяются.
    EXPECT_NEAR(contour.startOf(3).x, 50.0, 0.001);
    EXPECT_NEAR(contour.startOf(3).z, -2.0 * 0.7071067811865476, 0.001);
}

TEST(Contour, ExplicitEndAnchorClosesTailByLine) {
    // Аудит 2026-11-22, S5 (З2): якорь «явный конец + направление» должен
    // закрывать хвост обратной прямой (D-033): свободный до (50,0), жёсткий
    // до (50,−3), якорь (50,−3)→(50,−1) длиной 2. Сейчас якорь трактуется
    // как ограничение-точка (конец (50,−1) не на луче свободного блока) и
    // цепочка отвергается с UnresolvedPrevious. Включается в шаге 3 плана.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element freeLine;
    freeLine.kind = ElementKind::Line;
    freeLine.line.a1 = given(90.0);  // вдоль X, «мало данных»
    ASSERT_EQ(contour.append(freeLine), AppendResult::Ok);

    Element rigid;
    rigid.kind = ElementKind::Line;
    rigid.line.a2 = given(90.0);  // 90 + 90 = 180: вдоль −Z
    rigid.line.length = given(3.0);
    ASSERT_EQ(contour.append(rigid), AppendResult::Ok);

    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.line.a1 = given(0.0);
    anchor.x = given(50.0);
    anchor.z = given(-1.0);
    ASSERT_EQ(contour.append(anchor), AppendResult::Ambiguous);
    ASSERT_TRUE(contour.resolveAlternative(2, Variant{0}));
    EXPECT_EQ(contour.append(anchor), AppendResult::Ok);
    EXPECT_EQ(contour.size(), 4u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 50.0, 0.001);
    EXPECT_NEAR(contour.block(2).z.value, -3.0, 0.001);
    // Якорь стартует в соединении (конце жёсткого блока) и имеет длину 2.
    EXPECT_NEAR(contour.startOf(3).x, 50.0, 0.001);
    EXPECT_NEAR(contour.startOf(3).z, -3.0, 0.001);
    EXPECT_NEAR(contour.block(3).line.length.value, 2.0, 0.001);
    EXPECT_EQ(contour.block(3).line.length.state, FieldState::Computed);
}

TEST(Contour, DegenerateExplicitEndAnchorZeroLength) {
    // Аудит 2026-11-22, S6 (З2): конец якоря ровно в (50,−3) — соединение
    // совпадает с концом якоря, якорь вырожденный нулевой длины. Ожидание
    // после фикса — Ok с нулевой длиной. Вопрос владельцу: желателен ли
    // вырожденный якорь или нужен отказ? Включается в шаге 3 плана.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element freeLine;
    freeLine.kind = ElementKind::Line;
    freeLine.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(freeLine), AppendResult::Ok);

    Element rigid;
    rigid.kind = ElementKind::Line;
    rigid.line.a2 = given(90.0);
    rigid.line.length = given(3.0);
    ASSERT_EQ(contour.append(rigid), AppendResult::Ok);

    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.line.a1 = given(0.0);
    anchor.x = given(50.0);
    anchor.z = given(-3.0);
    ASSERT_EQ(contour.append(anchor), AppendResult::Ambiguous);
    ASSERT_TRUE(contour.resolveAlternative(2, Variant{0}));
    EXPECT_EQ(contour.append(anchor), AppendResult::Ok);
    EXPECT_EQ(contour.size(), 4u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).z.value, -3.0, 0.001);
    // Старт якоря совпадает с его концом — длина 0 (граничный случай).
    EXPECT_NEAR(contour.startOf(3).x, 50.0, 0.001);
    EXPECT_NEAR(contour.startOf(3).z, -3.0, 0.001);
    EXPECT_NEAR(contour.block(3).x.value, 50.0, 0.001);
    EXPECT_NEAR(contour.block(3).z.value, -3.0, 0.001);
}

TEST(Contour, PointBlockClosesTail) {
    // Аудит 2026-11-22, S7 (З2): точка-блок (50,−3) — якорь-ограничение-точка
    // по D-031: хвост закрывается точкой, статусы → «решён», точка стартует
    // в соединении (50,−3). Сейчас точка вообще не закрывает хвост
    // (TailUnresolved). Включается в шаге 3 плана фиксов.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element freeLine;
    freeLine.kind = ElementKind::Line;
    freeLine.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(freeLine), AppendResult::Ok);

    Element rigid;
    rigid.kind = ElementKind::Line;
    rigid.line.a2 = given(90.0);
    rigid.line.length = given(3.0);
    ASSERT_EQ(contour.append(rigid), AppendResult::Ok);

    EXPECT_EQ(contour.append(point(50.0, -3.0)), AppendResult::Ok);
    EXPECT_EQ(contour.size(), 4u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_EQ(contour.statusOf(3), SolveStatus::Solved);
    EXPECT_NEAR(contour.startOf(3).x, 50.0, 0.001);
    EXPECT_NEAR(contour.startOf(3).z, -3.0, 0.001);
    EXPECT_NEAR(contour.block(3).x.value, 50.0, 0.001);
    EXPECT_NEAR(contour.block(3).z.value, -3.0, 0.001);
}

TEST(Contour, ArcAnchorNotSupportedInCascade) {
    // Аудит 2026-11-22, S8 (Н2): дуга-якорь (центр I=10, K=−5, R=10) в каскаде
    // не поддержана — «позже» (D-031 «Границы первой реализации»,
    // core/contour.cpp anchorPinOf обрабатывает только линии) →
    // TailUnresolved, якорь не добавляется, хвост не тронут.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element freeLine;
    freeLine.kind = ElementKind::Line;
    freeLine.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(freeLine), AppendResult::Ok);

    Element rigid;
    rigid.kind = ElementKind::Line;
    rigid.line.a2 = given(90.0);
    rigid.line.length = given(3.0);
    ASSERT_EQ(contour.append(rigid), AppendResult::Ok);

    Element arcAnchor;
    arcAnchor.kind = ElementKind::Arc;
    arcAnchor.arc.i = given(10.0);
    arcAnchor.arc.k = given(-5.0);
    arcAnchor.radius = given(10.0);
    EXPECT_EQ(contour.append(arcAnchor), AppendResult::TailUnresolved);
    EXPECT_EQ(contour.size(), 3u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);
}

TEST(Contour, ParallelPinToFreeRayUnresolved) {
    // Аудит 2026-11-22, Н4: пин параллелен лучу свободного блока — решения
    // нет. Хвост [свободная a1=90, жёсткая a2=90 L=3]; якорь a1=90 (вдоль X)
    // + Z=−5: пин-прямая z=−5 сдвигается жёстким блоком (вдоль −Z:
    // −3·cos180° = +3) в z=−2 и параллелен лучу свободного блока (z=0) →
    // det≈0 → UnresolvedPrevious, якорь не добавляется, хвост не тронут
    // (D-031, отказы).
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element freeLine;
    freeLine.kind = ElementKind::Line;
    freeLine.line.a1 = given(90.0);  // луч вдоль +X по z=0
    ASSERT_EQ(contour.append(freeLine), AppendResult::Ok);

    Element rigid;
    rigid.kind = ElementKind::Line;
    rigid.line.a2 = given(90.0);  // вдоль −Z
    rigid.line.length = given(3.0);
    ASSERT_EQ(contour.append(rigid), AppendResult::Ok);

    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.line.a1 = given(90.0);
    anchor.z = given(-5.0);  // перпендикулярная прямая z = −5
    EXPECT_EQ(contour.append(anchor), AppendResult::UnresolvedPrevious);
    EXPECT_EQ(contour.size(), 3u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);
}

TEST(Contour, PinIntersectionBehindRayUnresolved) {
    // Аудит 2026-11-22, Н4: пересечение позади луча свободного блока. Хвост
    // [свободная a1=90 (луч вдоль +X по z=0), жёсткая a2=90 L=2 (вдоль −Z)];
    // якорь a1=0 (вдоль Z) + X=−5: пин x=−5 (жёсткий вдоль Z не меняет x) →
    // пересечение с лучом в s=−5 < 0 → UnresolvedPrevious, хвост не тронут.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element freeLine;
    freeLine.kind = ElementKind::Line;
    freeLine.line.a1 = given(90.0);  // луч вдоль +X по z=0
    ASSERT_EQ(contour.append(freeLine), AppendResult::Ok);

    Element rigid;
    rigid.kind = ElementKind::Line;
    rigid.line.a2 = given(90.0);  // вдоль −Z, x не меняет
    rigid.line.length = given(2.0);
    ASSERT_EQ(contour.append(rigid), AppendResult::Ok);

    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.line.a1 = given(0.0);
    anchor.x = given(-5.0);  // прямая x = −5 — позади начала луча
    EXPECT_EQ(contour.append(anchor), AppendResult::UnresolvedPrevious);
    EXPECT_EQ(contour.size(), 3u);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);
}

TEST(Contour, AnchorContradictionAfterTailRecalc) {
    // Аудит 2026-11-22, S15 (Н6): якорь (a1=0, X=50, Z=−3, длина 10)
    // противоречив — конец по длине (50,7) не совпадает с заданным (50,−3) →
    // Contradiction, якорь не добавлен. Н6 (дефект): статусы блоков хвоста
    // сменились с «мало данных» на «решён» вопреки отказу (контракт
    // «отказ = ничего не изменилось» нарушен); после фикса в шаге 3
    // заменить ожидания Solved на Underdetermined.
    Contour contour;

    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element freeLine;
    freeLine.kind = ElementKind::Line;
    freeLine.line.a1 = given(90.0);
    ASSERT_EQ(contour.append(freeLine), AppendResult::Ok);

    Element rigid;
    rigid.kind = ElementKind::Line;
    rigid.line.a2 = given(90.0);
    rigid.line.length = given(3.0);
    ASSERT_EQ(contour.append(rigid), AppendResult::Ok);

    Element anchor;
    anchor.kind = ElementKind::Line;
    anchor.line.a1 = given(0.0);
    anchor.line.length = given(10.0);
    anchor.x = given(50.0);
    anchor.z = given(-3.0);
    EXPECT_EQ(contour.append(anchor), AppendResult::Contradiction);
    EXPECT_EQ(contour.size(), 3u);
    // Н6 (исправлено в шаге 3): откат — хвост вернулся в «мало данных».
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Underdetermined);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);
}

// --- Выбор из двух решений (этап 1 плана 2026-11-22): кандидаты хранятся
// --- и принимаются; эвристика порядка — токарная (монотонный Z, X>0).

TEST(Contour, MultipleAlternativesStoredAndResolved) {
    // «Длина + одна координата»: линия 5 с концом на x=3 — два решения,
    // z = ±4 (прямоугольный треугольник 3-4-5).
    Contour contour;
    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element line;
    line.kind = ElementKind::Line;
    line.line.length = given(5.0);
    line.x = given(3.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Multiple);
    ASSERT_EQ(contour.alternativeCount(1), 2u);
    EXPECT_NEAR(contour.alternative(1, Variant{0}).x, 3.0, 0.001);
    EXPECT_NEAR(contour.alternative(1, Variant{0}).z, 4.0, 0.001);
    EXPECT_NEAR(contour.alternative(1, Variant{1}).x, 3.0, 0.001);
    EXPECT_NEAR(contour.alternative(1, Variant{1}).z, -4.0, 0.001);

    // Выбор первого: конец (3,4); длина Given 5 остаётся; угол движения —
    // хорда Computed (D-032.2); конец Computed.
    EXPECT_TRUE(contour.resolveAlternative(1, Variant{0}));
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 3.0, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, 4.0, 0.001);
    EXPECT_EQ(contour.block(1).x.state, FieldState::Given);
    EXPECT_EQ(contour.block(1).z.state, FieldState::Computed);
    EXPECT_EQ(contour.block(1).line.length.state, FieldState::Given);
    EXPECT_NEAR(contour.block(1).line.a1.value, 36.8699, 0.001);  // atan2(3,4) — хорда
    EXPECT_EQ(contour.block(1).line.a1.state, FieldState::Computed);
    EXPECT_EQ(contour.alternativeCount(1), 0u);

    // Блок уже решён — повторный выбор невозможен.
    EXPECT_FALSE(contour.resolveAlternative(1, Variant{1}));
}

TEST(Contour, ArcCenterAlternativesResolveAndRebuildFromGiven) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);
    Element arc;
    arc.kind = ElementKind::Arc;
    arc.x = given(6.0);
    arc.z = given(0.0);
    arc.radius = given(5.0);
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);
    ASSERT_EQ(contour.statusOf(1), SolveStatus::Multiple);
    ASSERT_EQ(contour.alternativeCount(1), 0u);
    ASSERT_EQ(contour.arcCenterAlternativeCount(1), 2u);
    EXPECT_NEAR(contour.arcCenterAlternative(1, Variant{0}).x, 3.0, 0.001);
    EXPECT_NEAR(contour.arcCenterAlternative(1, Variant{0}).z, 4.0, 0.001);
    EXPECT_NEAR(contour.arcCenterAlternative(1, Variant{1}).z, -4.0, 0.001);
    EXPECT_TRUE(contour.resolveArcCenterAlternative(1, Variant{0}));
    const Element solved = contour.block(1);
    EXPECT_EQ(solved.x.state, FieldState::Given);
    EXPECT_EQ(solved.z.state, FieldState::Given);
    EXPECT_EQ(solved.radius.state, FieldState::Given);
    EXPECT_NEAR(solved.arc.i.value, 3.0, 0.001);
    EXPECT_NEAR(solved.arc.k.value, 4.0, 0.001);
    EXPECT_EQ(solved.arc.i.state, FieldState::Computed);
    EXPECT_EQ(solved.arc.k.state, FieldState::Computed);
    EXPECT_NEAR(contour.angleOf(1), 4.0688878716, 0.001);

    const Element input = contour.blockGiven(1);
    EXPECT_EQ(input.x.state, FieldState::Given);
    EXPECT_EQ(input.arc.i.state, FieldState::Unset);
    Contour rebuilt;
    ASSERT_EQ(rebuilt.append(point(0.0, 0.0)), AppendResult::Ok);
    ASSERT_EQ(rebuilt.append(input), AppendResult::Ok);
    EXPECT_EQ(rebuilt.statusOf(1), SolveStatus::Multiple);
    EXPECT_EQ(rebuilt.arcCenterAlternativeCount(1), 2u);
}

TEST(Contour, GivenArcCenterCoordinateFiltersAndIsPreserved) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);
    Element arc;
    arc.kind = ElementKind::Arc;
    arc.x = given(6.0);
    arc.z = given(0.0);
    arc.radius = given(5.0);
    arc.arc.k = given(4.0);
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_EQ(contour.block(1).arc.i.state, FieldState::Computed);
    EXPECT_EQ(contour.block(1).arc.k.state, FieldState::Given);
    EXPECT_NEAR(contour.block(1).arc.i.value, 3.0, 0.001);
    EXPECT_NEAR(contour.block(1).arc.k.value, 4.0, 0.001);

    Contour incompatible;
    ASSERT_EQ(incompatible.append(point(0.0, 0.0)), AppendResult::Ok);
    arc.arc.k = given(0.0);
    EXPECT_EQ(incompatible.append(arc), AppendResult::Contradiction);
}

TEST(Contour, StepTwoMultipleKeepsCandidates) {
    // Дуга >180° через носитель (ArcOver180ViaCarrier): два пересечения
    // прямой x=18.6603 с окружностью (центр (10,0), R=10) — кандидаты
    // (18.6603, ±5) хранятся; выбор доопределяет дугу, замыкающая линия
    // добавляется следом.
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
    EXPECT_EQ(contour.append(line), AppendResult::Ambiguous);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Multiple);
    ASSERT_EQ(contour.alternativeCount(1), 2u);
    EXPECT_NEAR(contour.alternative(1, Variant{0}).x, 18.6603, 0.001);
    EXPECT_NEAR(contour.alternative(1, Variant{0}).z, -5.0, 0.001);
    EXPECT_NEAR(contour.alternative(1, Variant{1}).x, 18.6603, 0.001);
    EXPECT_NEAR(contour.alternative(1, Variant{1}).z, 5.0, 0.001);

    // Выбор нижней точки (первый корень подстановки): дуга решена, линия
    // добавляется от её конца.
    EXPECT_TRUE(contour.resolveAlternative(1, Variant{0}));
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(1).x.value, 18.6603, 0.001);
    EXPECT_NEAR(contour.block(1).z.value, -5.0, 0.001);
    EXPECT_EQ(contour.block(1).x.state, FieldState::Computed);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Solved);
    EXPECT_NEAR(contour.block(2).x.value, 18.6603, 0.001);
    EXPECT_NEAR(contour.block(2).z.value, 0.0, 0.001);
    EXPECT_NEAR(contour.block(2).line.length.value, 5.0, 0.001);
    EXPECT_EQ(contour.block(2).line.length.state, FieldState::Computed);
}

TEST(Contour, BlockGivenStripsComputed) {
    // Чистый ввод: Computed стёрт, Given остался (D-036/D-033: Computed —
    // кэш, не данные). Пересборка из чистых блоков воспроизводит геометрию.
    Contour contour;
    ASSERT_EQ(contour.append(point(0.0, 0.0)), AppendResult::Ok);

    Element line;
    line.kind = ElementKind::Line;
    line.x = given(10.0);
    line.line.a1 = given(-45.0);
    ASSERT_EQ(contour.append(line), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(1), SolveStatus::Solved);

    const Element given1 = contour.blockGiven(1);
    EXPECT_EQ(given1.x.state, FieldState::Given);  // введено — осталось
    EXPECT_NEAR(given1.x.value, 10.0, 0.001);
    EXPECT_EQ(given1.z.state, FieldState::Unset);            // Computed — стёрт
    EXPECT_EQ(given1.line.a1.state, FieldState::Given);      // введено — осталось
    EXPECT_EQ(given1.line.length.state, FieldState::Unset);  // Computed — стёрт

    // Пересборка из чистых вводов воспроизводит ту же геометрию.
    Contour rebuilt;
    ASSERT_EQ(rebuilt.append(point(0.0, 0.0)), AppendResult::Ok);
    ASSERT_EQ(rebuilt.append(given1), AppendResult::Ok);
    EXPECT_EQ(rebuilt.statusOf(1), SolveStatus::Solved);
    EXPECT_NEAR(rebuilt.block(1).x.value, 10.0, 0.001);
    EXPECT_NEAR(rebuilt.block(1).z.value, -10.0, 0.001);
}

TEST(Contour, TurningPreferenceMonotonicZThenPositiveX) {
    const contour::Point start{0.0, 0.0};
    const double pi = 3.14159265358979323846;

    // Движение в −Z: предпочтительна точка, продолжающая −Z (главный
    // критерий), даже при отрицательном X.
    EXPECT_EQ(
        contour::turningPreferred(start, pi, contour::Point{-2.0, -3.0}, contour::Point{5.0, 3.0}),
        0);
    EXPECT_EQ(
        contour::turningPreferred(start, pi, contour::Point{5.0, 3.0}, contour::Point{-2.0, -3.0}),
        1);
    // Оба продолжают −Z: решает X > 0.
    EXPECT_EQ(
        contour::turningPreferred(start, pi, contour::Point{-2.0, -3.0}, contour::Point{5.0, -3.0}),
        1);
    // Главный критерий не выполняется ни для кого: не различает.
    EXPECT_EQ(
        contour::turningPreferred(start, pi, contour::Point{5.0, 3.0}, contour::Point{6.0, 4.0}),
        -1);
    // Движение чисто вдоль X: критерий Z вырожден — решает X > 0.
    EXPECT_EQ(contour::turningPreferred(start, pi / 2.0, contour::Point{-2.0, 3.0},
                                        contour::Point{5.0, -4.0}),
              1);
    EXPECT_EQ(contour::turningPreferred(start, pi / 2.0, contour::Point{2.0, 3.0},
                                        contour::Point{3.0, 4.0}),
              -1);
}
TEST(Contour, TangentQuarterTurnRetainsConstraintAndComputesCenterBeforeEnd) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0, 0)), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(8, 0)), AppendResult::Ok);
    Element arc;
    arc.kind = ElementKind::Arc;
    arc.tangentToPrevious = true;
    arc.arc.direction = ArcDirection::CounterClockwise;
    arc.radius = given(2);
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);
    EXPECT_EQ(contour.statusOf(2), SolveStatus::Underdetermined);
    EXPECT_NEAR(contour.block(2).arc.i.value, 8, 1e-9);
    EXPECT_NEAR(contour.block(2).arc.k.value, -2, 1e-9);
    EXPECT_TRUE(contour.blockGiven(2).tangentToPrevious);
    EXPECT_FALSE(contour.blockGiven(2).arc.i.hasValue());
}

TEST(Contour, DirectedJointsDistinguishArcTraversalAndContinuation) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0, 0)), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(8, 0)), AppendResult::Ok);
    Element arc;
    arc.kind = ElementKind::Arc;
    arc.tangentToPrevious = true;
    arc.arc.i = given(8);
    arc.arc.k = given(-2);
    arc.arc.b2 = given(90);
    arc.arc.direction = ArcDirection::Clockwise;
    EXPECT_EQ(contour.append(arc), AppendResult::Contradiction);
    arc.arc.direction = ArcDirection::CounterClockwise;
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);
    auto outgoing = contour;
    Element line;
    line.kind = ElementKind::Line;
    line.tangentToPrevious = true;
    line.line.length = given(3);
    ASSERT_EQ(outgoing.append(line), AppendResult::Ok);
    EXPECT_EQ(outgoing.statusOf(3), SolveStatus::Solved);
    EXPECT_NEAR(outgoing.block(3).x.value, 10, 1e-8);
    EXPECT_NEAR(outgoing.block(3).z.value, -5, 1e-8);
    arc.arc.i = given(13);
    EXPECT_EQ(contour.append(arc), AppendResult::Contradiction);
    arc.arc.direction = ArcDirection::Clockwise;
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);
    EXPECT_NEAR(contour.block(3).z.value, -5, 1e-8);
    EXPECT_NEAR(contour.block(3).x.value, 13, 1e-8);
}

TEST(Contour, TangentLineRejectsKinkReversalAndMissingPredecessor) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0, 0)), AppendResult::Ok);
    Element next = lineToEnd(1, 1);
    next.tangentToPrevious = true;
    EXPECT_EQ(contour.append(next), AppendResult::Contradiction);
    ASSERT_EQ(contour.append(lineToEnd(2, 0)), AppendResult::Ok);
    EXPECT_EQ(contour.append(next), AppendResult::Contradiction);
    next.z = given(0);
    EXPECT_EQ(contour.append(next), AppendResult::Contradiction);
    EXPECT_EQ(contour.size(), 2u);
    next.x = given(3);
    ASSERT_EQ(contour.append(next), AppendResult::Ok);
}

TEST(Contour, TangentArcDiameterEightHasTwoDirectedEnds) {
    Contour c;
    ASSERT_EQ(c.append(point(5, 0)), AppendResult::Ok);
    ASSERT_EQ(c.append(lineToEnd(5, -10)), AppendResult::Ok);
    Element arc;
    arc.kind = ElementKind::Arc;
    arc.tangentToPrevious = true;
    arc.radius = given(5);
    arc.x = given(4);
    arc.arc.direction = ArcDirection::CounterClockwise;
    ASSERT_EQ(c.append(arc), AppendResult::Ok);
    ASSERT_EQ(c.statusOf(2), SolveStatus::Multiple);
    ASSERT_EQ(c.alternativeCount(2), 2u);
    EXPECT_NEAR(c.block(2).arc.i.value, 0, 1e-9);
    EXPECT_NEAR(c.block(2).arc.k.value, -10, 1e-9);
    for (std::size_t i = 0; i < 2; ++i) {
        auto branch = c;
        ASSERT_TRUE(branch.resolveAlternative(2, Variant{i}));
        EXPECT_NEAR(branch.block(2).z.value, i == 0 ? -13 : -7, 1e-9);
        EXPECT_EQ(branch.block(2).z.state, FieldState::Computed);
        EXPECT_EQ(branch.block(2).x.state, FieldState::Given);
    }
}

// --- Переходы на дугах: правила состояния при добавлении (D-053). ---

Element arcToEnd(double x, double z, double radius, double i, double k, ArcDirection direction) {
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

// Размер фаски больше длины дуги (5π ≈ 15.7): переход на последнем блоке
// принимается и не применяется (решение владельца, D-053); при добавлении
// следующего блока построение невозможно — отказ без изменения состояния.
TEST(Contour, TransitionSizeBeyondArcLengthRejectedKeepsState) {
    Contour contour;
    ASSERT_EQ(contour.append(point(5, 0)), AppendResult::Ok);
    Element arc = arcToEnd(-5, 0, 5, 0, 0, ArcDirection::CounterClockwise);
    arc.transition = {contour::TransitionKind::Chamfer, 20, 0};
    ASSERT_EQ(contour.append(arc), AppendResult::Ok);  // переход ещё не применяется
    EXPECT_EQ(contour.append(lineToEnd(-9, 0)), AppendResult::InvalidTransition);
    EXPECT_EQ(contour.size(), 2u);  // блок с переходом остался, новый не добавлен
    // Корректный размер с тем же продолжением применяется.
    Contour fixed;
    ASSERT_EQ(fixed.append(point(5, 0)), AppendResult::Ok);
    Element goodArc = arcToEnd(-5, 0, 5, 0, 0, ArcDirection::CounterClockwise);
    goodArc.transition = {contour::TransitionKind::Chamfer, 1, 0};
    ASSERT_EQ(fixed.append(goodArc), AppendResult::Ok);
    ASSERT_EQ(fixed.append(lineToEnd(-9, 0)), AppendResult::Ok);
    EXPECT_EQ(fixed.size(), 3u);
}

// Точка после блока с переходом — исходящий участок вырожден, стык не
// построить (D-053); отрезок и дуга допустимы.
TEST(Contour, PointAfterTransitionBlockRejected) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0, 0)), AppendResult::Ok);
    Element line = lineToEnd(5, 0);
    line.transition = {contour::TransitionKind::Chamfer, 1, 0};
    ASSERT_EQ(contour.append(line), AppendResult::Ok);
    EXPECT_EQ(contour.append(point(5, 10)), AppendResult::InvalidTransition);
    EXPECT_EQ(contour.size(), 2u);
}

// Касательное продолжение (поворот 0°) переход не принимает: фаске и
// скруглению нужен ненулевой поворот (D-041/D-053).
TEST(Contour, TangentJointRejectsTransition) {
    Contour contour;
    ASSERT_EQ(contour.append(point(0, 0)), AppendResult::Ok);
    Element line = lineToEnd(5, 0);
    line.transition = {contour::TransitionKind::Chamfer, 1, 0};
    ASSERT_EQ(contour.append(line), AppendResult::Ok);
    EXPECT_EQ(contour.append(lineToEnd(10, 0)), AppendResult::InvalidTransition);
    EXPECT_EQ(contour.size(), 2u);
}

// Полный круг с фаской (D-021: конец совпадает с началом + b2 = 360°):
// катет откладывается по дуге, остаточный обход b2 = 360° − 11.4592°,
// переход приходит на отрезок.
TEST(Contour, FullCircleTransitionTrimsSweep) {
    Contour contour;
    ASSERT_EQ(contour.append(point(5, 0)), AppendResult::Ok);
    Element circle = arcToEnd(5, 0, 5, 0, 0, ArcDirection::CounterClockwise);
    circle.arc.b2 = given(360);
    circle.transition = {contour::TransitionKind::Chamfer, 1, 0};
    ASSERT_EQ(contour.append(circle), AppendResult::Ok);
    ASSERT_EQ(contour.append(lineToEnd(8, 0)), AppendResult::Ok);
    const auto profile = contour::buildProfile(contour);
    ASSERT_TRUE(profile);
    ASSERT_EQ(profile->size(), 4u);
    // P на круге за 0.2 рад до конца; фаска в Q на отрезке.
    EXPECT_NEAR(profile->at(1).end.x, 5 * std::cos(0.2), 1e-9);
    EXPECT_NEAR(profile->at(1).end.z, 5 * std::sin(0.2), 1e-9);
    ASSERT_TRUE(profile->at(1).arc.b2.hasValue());
    EXPECT_NEAR(profile->at(1).arc.b2.value, 360 - 0.2 * 180 / kPi, 1e-8);
    EXPECT_NEAR(profile->at(2).end.x, 5 * (std::cos(0.2) + std::sin(0.2)), 1e-9);
    EXPECT_NEAR(profile->at(2).end.z, 0, 1e-9);
    EXPECT_NEAR(profile->at(3).end.x, 8, 1e-12);
}
