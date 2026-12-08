// Тесты C ABI над геометрическим ядром (D-026).
#include <gtest/gtest.h>

#include "core/contour_c.h"

#include "core/contour.h"

#include <cmath>
#include <string>
#include <vector>

namespace {

CCField given(double value) {
    return CCField{value, CC_FIELD_GIVEN};
}

CCBlock point(double x, double z) {
    CCBlock block{};
    block.kind = CC_KIND_POINT;
    block.x = given(x);
    block.z = given(z);
    return block;
}

CCBlock lineToEnd(double x, double z) {
    CCBlock block{};
    block.kind = CC_KIND_LINE;
    block.x = given(x);
    block.z = given(z);
    return block;
}

CCBlock arcTo(double x, double z, double radius) {
    CCBlock block{};
    block.kind = CC_KIND_ARC;
    block.x = given(x);
    block.z = given(z);
    block.radius = given(radius);
    return block;
}

std::string outputLine(ContourC *handle, int index) {
    const int length = contour_output_line(handle, index, nullptr, 0);
    std::vector<char> buffer(static_cast<std::size_t>(length) + 1);
    EXPECT_EQ(contour_output_line(handle, index, buffer.data(), length + 1), length);
    return std::string(buffer.data());
}

CCBlock arcToPoint(double x, double z, double radius, double i, double k, int direction) {
    CCBlock block = arcTo(x, z, radius);
    block.arc.i = given(i);
    block.arc.k = given(k);
    block.arc.direction = direction;
    return block;
}

// Результат вызова contour_machining_result в два прохода: сначала размеры
// (оба буфера NULL), затем данные. Припуски всех блоков нулевые.
struct MachiningCall {
    int status = -1;
    int part_count = -1;
    int text_bytes = -1;
    int failed_source = -99;
    std::vector<CCProfilePart> parts;
    std::string text;
};

MachiningCall machining(ContourC *handle, double tool_radius, int tool_left, int tool_tip,
                        int scale_x) {
    MachiningCall call;
    const int count = contour_size(handle);
    const std::vector<CCAllowance> allowances(static_cast<std::size_t>(count),
                                              CCAllowance{0.0, 0.0, CC_ALLOWANCE_AXES});
    CCAllowanceIntersectionChoice choice{};
    call.status = contour_machining_result(
        handle, allowances.data(), count, nullptr, 0, tool_radius, tool_left, tool_tip, scale_x,
        nullptr, 0, nullptr, 0, &call.part_count, &call.text_bytes, &call.failed_source, &choice);
    if (call.status != CC_RESULT_OK)
        return call;
    const int part_count = call.part_count;
    const int text_bytes = call.text_bytes;
    call.parts.resize(static_cast<std::size_t>(part_count));
    std::vector<char> buffer(static_cast<std::size_t>(text_bytes), '\0');
    call.status = contour_machining_result(
        handle, allowances.data(), count, nullptr, 0, tool_radius, tool_left, tool_tip, scale_x,
        call.parts.data(), part_count, buffer.data(), text_bytes, &call.part_count,
        &call.text_bytes, &call.failed_source, &choice);
    if (call.text_bytes > 0)
        call.text.assign(buffer.data());
    return call;
}

}  // namespace

TEST(ContourC, CreateDestroyAndNullSafety) {
    EXPECT_EQ(contour_append(nullptr, nullptr), -1);
    EXPECT_EQ(contour_size(nullptr), -1);
    EXPECT_EQ(contour_status(nullptr, 0), -1);
    EXPECT_EQ(contour_block(nullptr, 0).kind, CC_KIND_POINT);
    EXPECT_DOUBLE_EQ(contour_start(nullptr, 0).x, 0.0);
    EXPECT_EQ(contour_output_count(nullptr), -1);
    EXPECT_EQ(contour_output_line(nullptr, 0, nullptr, 0), -1);
    EXPECT_EQ(contour_alternative_count(nullptr, 0), -1);
    EXPECT_DOUBLE_EQ(contour_alternative(nullptr, 0, 0).x, 0.0);
    EXPECT_EQ(contour_resolve_alternative(nullptr, 0, 0), -1);
    EXPECT_EQ(contour_block_given(nullptr, 0).kind, CC_KIND_POINT);
    contour_clear(nullptr);
    contour_destroy(nullptr);

    ContourC *handle = contour_create();
    ASSERT_NE(handle, nullptr);
    contour_destroy(handle);
}

TEST(ContourC, Example1ChainOutput) {
    ContourC *handle = contour_create();
    const CCBlock first = point(40.0, 0.0);
    ASSERT_EQ(contour_append(handle, &first), CC_APPEND_OK);
    const CCBlock second = lineToEnd(30.0, -10.0);
    const CCBlock third = lineToEnd(20.0, -15.0);
    ASSERT_EQ(contour_append(handle, &second), CC_APPEND_OK);
    ASSERT_EQ(contour_append(handle, &third), CC_APPEND_OK);

    EXPECT_EQ(contour_output_count(handle), 3);
    EXPECT_EQ(outputLine(handle, 0), "P1 - X40.000 Z0.000");
    EXPECT_EQ(outputLine(handle, 1), "P2 - X30.000 Z-10.000");
    EXPECT_EQ(outputLine(handle, 2), "P3 - X20.000 Z-15.000");
    contour_destroy(handle);
}

TEST(ContourC, ScaledOutputAndLegacyOutput) {
    ContourC *handle = contour_create();
    const CCBlock first = point(2.0, 0.0);
    ASSERT_EQ(contour_append(handle, &first), CC_APPEND_OK);
    const CCBlock second = lineToEnd(4.0, -1.0);
    ASSERT_EQ(contour_append(handle, &second), CC_APPEND_OK);

    EXPECT_EQ(contour_output_count_scaled(handle, 2), 2);
    EXPECT_EQ(outputLine(handle, 0), "P1 - X2.000 Z0.000");
    char buffer[64]{};
    const int length = contour_output_line_scaled(handle, 1, 2, buffer, sizeof(buffer));
    ASSERT_GT(length, 0);
    EXPECT_STREQ(buffer, "P2 - X8.000 Z-1.000");
    EXPECT_EQ(contour_output_count(handle), 2);
    EXPECT_EQ(outputLine(handle, 1), "P2 - X4.000 Z-1.000");
    contour_destroy(handle);
}

TEST(ContourC, AlternativeResolveAndBlockGiven) {
    // «Длина + координата»: Multiple → кандидаты через C ABI → выбор
    // доопределяет блок → чистый ввод (Computed стёрт, Given остался).
    ContourC *handle = contour_create();
    const CCBlock p0 = point(0.0, 0.0);
    ASSERT_EQ(contour_append(handle, &p0), CC_APPEND_OK);

    CCBlock line{};
    line.kind = CC_KIND_LINE;
    line.line.length = given(5.0);
    line.x = given(3.0);
    ASSERT_EQ(contour_append(handle, &line), CC_APPEND_OK);
    EXPECT_EQ(contour_status(handle, 1), CC_STATUS_MULTIPLE);
    EXPECT_EQ(contour_alternative_count(handle, 1), 2);
    const CCPoint a0 = contour_alternative(handle, 1, 0);
    EXPECT_NEAR(a0.x, 3.0, 0.001);
    EXPECT_NEAR(a0.z, 4.0, 0.001);
    const CCPoint a1 = contour_alternative(handle, 1, 1);
    EXPECT_NEAR(a1.z, -4.0, 0.001);

    EXPECT_EQ(contour_resolve_alternative(handle, 1, 0), 0);
    EXPECT_EQ(contour_status(handle, 1), CC_STATUS_SOLVED);

    const CCBlock given = contour_block_given(handle, 1);
    EXPECT_EQ(given.x.state, CC_FIELD_GIVEN);            // Given остался
    EXPECT_EQ(given.z.state, CC_FIELD_UNSET);            // Computed стёрт
    EXPECT_EQ(given.line.length.state, CC_FIELD_GIVEN);  // Given остался
    EXPECT_EQ(given.line.a1.state, CC_FIELD_UNSET);      // Computed стёрт
    contour_destroy(handle);
}

TEST(ContourC, ArcCenterAlternativesUseAdditiveApi) {
    ContourC *handle = contour_create();
    ASSERT_NE(handle, nullptr);
    CCBlock start = point(0.0, 0.0);
    ASSERT_EQ(contour_append(handle, &start), CC_APPEND_OK);
    CCBlock arc = arcTo(6.0, 0.0, 5.0);
    ASSERT_EQ(contour_append(handle, &arc), CC_APPEND_OK);
    EXPECT_EQ(contour_alternative_count(handle, 1), 0);
    ASSERT_EQ(contour_arc_center_alternative_count(handle, 1), 2);
    const CCArcCenter first = contour_arc_center_alternative(handle, 1, 0);
    const CCArcCenter second = contour_arc_center_alternative(handle, 1, 1);
    EXPECT_NEAR(first.i, 3.0, 0.001);
    EXPECT_NEAR(first.k, 4.0, 0.001);
    EXPECT_NEAR(second.k, -4.0, 0.001);
    EXPECT_EQ(contour_resolve_arc_center_alternative(handle, 1, 1), 0);
    const CCBlock solved = contour_block(handle, 1);
    EXPECT_EQ(solved.x.state, CC_FIELD_GIVEN);
    EXPECT_EQ(solved.z.state, CC_FIELD_GIVEN);
    EXPECT_EQ(solved.arc.i.state, CC_FIELD_COMPUTED);
    EXPECT_EQ(solved.arc.k.state, CC_FIELD_COMPUTED);
    EXPECT_EQ(contour_alternative_count(handle, 1), 0);
    contour_destroy(handle);
}

TEST(ContourC, OutputBufferTwoPhase) {
    ContourC *handle = contour_create();
    const CCBlock first = point(40.0, 0.0);
    ASSERT_EQ(contour_append(handle, &first), CC_APPEND_OK);

    EXPECT_EQ(contour_output_line(handle, 0, nullptr, 0), 19);
    std::vector<char> buffer(20, '\0');
    EXPECT_EQ(contour_output_line(handle, 0, buffer.data(), 20), 19);
    EXPECT_STREQ(buffer.data(), "P1 - X40.000 Z0.000");
    EXPECT_EQ(contour_output_line(handle, 0, buffer.data(), 5), -2);
    contour_destroy(handle);
}

TEST(ContourC, UnderdeterminedThenComputedVisible) {
    ContourC *handle = contour_create();
    const CCBlock first = point(10.0, 0.0);
    ASSERT_EQ(contour_append(handle, &first), CC_APPEND_OK);

    CCBlock lengthOnly{};
    lengthOnly.kind = CC_KIND_LINE;
    lengthOnly.line.length = given(15.0);
    ASSERT_EQ(contour_append(handle, &lengthOnly), CC_APPEND_OK);
    EXPECT_EQ(contour_status(handle, 1), CC_STATUS_UNDERDETERMINED);

    CCBlock angleOnly{};
    angleOnly.kind = CC_KIND_LINE;
    angleOnly.line.a1 = given(30.0);
    ASSERT_EQ(contour_append(handle, &angleOnly), CC_APPEND_AMBIGUOUS);
    ASSERT_EQ(contour_resolve_alternative(handle, 1, 0), 0);
    ASSERT_EQ(contour_append(handle, &angleOnly), CC_APPEND_OK);
    const CCBlock computed = contour_block(handle, 1);
    EXPECT_EQ(contour_status(handle, 1), CC_STATUS_SOLVED);
    EXPECT_NEAR(computed.x.value, 17.5, 0.01);
    EXPECT_NEAR(computed.z.value, 12.99, 0.01);
    EXPECT_EQ(computed.x.state, CC_FIELD_COMPUTED);
    contour_destroy(handle);
}

TEST(ContourC, AppendContradictionNotStored) {
    ContourC *handle = contour_create();
    const CCBlock first = point(0.0, 0.0);
    const CCBlock impossible = arcTo(20.0, 0.0, 8.0);
    ASSERT_EQ(contour_append(handle, &first), CC_APPEND_OK);
    EXPECT_EQ(contour_append(handle, &impossible), CC_APPEND_CONTRADICTION);
    EXPECT_EQ(contour_size(handle), 1);
    contour_destroy(handle);
}

TEST(ContourC, AppendMultipleStored) {
    ContourC *handle = contour_create();
    const CCBlock first = point(0.0, 0.0);
    const CCBlock multiple = arcTo(20.0, 0.0, 15.0);
    ASSERT_EQ(contour_append(handle, &first), CC_APPEND_OK);
    EXPECT_EQ(contour_append(handle, &multiple), CC_APPEND_OK);
    EXPECT_EQ(contour_status(handle, 1), CC_STATUS_MULTIPLE);
    contour_destroy(handle);
}

TEST(ContourC, ClearResetsEverything) {
    ContourC *handle = contour_create();
    const CCBlock first = point(40.0, 0.0);
    const CCBlock second = lineToEnd(30.0, -10.0);
    const CCBlock third = lineToEnd(20.0, -15.0);
    ASSERT_EQ(contour_append(handle, &first), CC_APPEND_OK);
    ASSERT_EQ(contour_append(handle, &second), CC_APPEND_OK);
    ASSERT_EQ(contour_append(handle, &third), CC_APPEND_OK);
    EXPECT_EQ(contour_size(handle), 3);

    contour_clear(handle);
    EXPECT_EQ(contour_size(handle), 0);
    EXPECT_EQ(contour_output_count(handle), 0);
    EXPECT_EQ(contour_append(handle, &first), CC_APPEND_OK);
    contour_destroy(handle);
}

TEST(ContourC, BlockRoundTrip) {
    ContourC *handle = contour_create();
    const CCBlock first = point(0.0, 0.0);
    CCBlock line{};
    line.kind = CC_KIND_LINE;
    line.line.length = given(20.0);
    line.line.a1 = given(30.0);
    ASSERT_EQ(contour_append(handle, &first), CC_APPEND_OK);
    ASSERT_EQ(contour_append(handle, &line), CC_APPEND_OK);

    const CCBlock result = contour_block(handle, 1);
    EXPECT_EQ(result.kind, CC_KIND_LINE);
    EXPECT_DOUBLE_EQ(result.line.length.value, 20.0);
    EXPECT_DOUBLE_EQ(result.line.a1.value, 30.0);
    EXPECT_EQ(result.line.a1.state, CC_FIELD_GIVEN);
    contour_destroy(handle);
}

// Н1 (аудит 2026-11-22): код результата CC_APPEND_TAIL_UNRESOLVED (5)
// проходит через C ABI, и значения enum C ↔ C++ совпадают. Хвост
// [дуга-Underdetermined (не участник)] + линия-угол: пополнение хвоста
// отклоняется TailUnresolved сразу (шаг 3 плана фиксов).
TEST(ContourC, TailUnresolvedResultThroughCAbi) {
    // Соответствие значений enum: C-заголовок ↔ ядро (защита от
    // молчаливого разъезда при вставке значения в AppendResult).
    static_assert(CC_APPEND_OK == static_cast<int>(contour::AppendResult::Ok));
    static_assert(CC_APPEND_EMPTY == static_cast<int>(contour::AppendResult::Empty));
    static_assert(CC_APPEND_AMBIGUOUS == static_cast<int>(contour::AppendResult::Ambiguous));
    static_assert(CC_APPEND_UNRESOLVED_PREVIOUS ==
                  static_cast<int>(contour::AppendResult::UnresolvedPrevious));
    static_assert(CC_APPEND_CONTRADICTION ==
                  static_cast<int>(contour::AppendResult::Contradiction));
    static_assert(CC_APPEND_TAIL_UNRESOLVED ==
                  static_cast<int>(contour::AppendResult::TailUnresolved));

    ContourC *handle = contour_create();
    ASSERT_NE(handle, nullptr);

    CCBlock origin = point(0.0, 0.0);
    ASSERT_EQ(contour_append(handle, &origin), CC_APPEND_OK);

    CCBlock arc{};
    arc.kind = CC_KIND_ARC;
    arc.arc.i = given(0.0);
    arc.arc.k = given(10.0);
    arc.radius = given(10.0);
    ASSERT_EQ(contour_append(handle, &arc), CC_APPEND_OK);
    EXPECT_EQ(contour_status(handle, 1), CC_STATUS_UNDERDETERMINED);

    CCBlock tailLine{};
    tailLine.kind = CC_KIND_LINE;
    tailLine.line.a1 = given(45.0);
    // Неструктурный хвост (дуга — не участник): линия не добавляется.
    EXPECT_EQ(contour_append(handle, &tailLine), CC_APPEND_TAIL_UNRESOLVED);
    EXPECT_EQ(contour_size(handle), 2);
    EXPECT_EQ(contour_status(handle, 1), CC_STATUS_UNDERDETERMINED);

    contour_destroy(handle);
}
TEST(ContourC, TangencyCoexistsWithOriginalBlockApi) {
    ContourC *handle = contour_create();
    auto start = point(0, 0);
    auto approach = lineToEnd(8, 0);
    ASSERT_EQ(contour_append(handle, &start), CC_APPEND_OK);
    ASSERT_EQ(contour_append(handle, &approach), CC_APPEND_OK);
    CCJointBlock arc{};
    arc.block.kind = CC_KIND_ARC;
    arc.block.arc.direction = CC_DIR_CCW;
    arc.block.radius = given(2);
    arc.tangent_to_previous = 1;
    ASSERT_EQ(contour_append_joint(handle, &arc), CC_APPEND_OK);
    EXPECT_EQ(contour_joint_block_given(handle, 2).tangent_to_previous, 1);
    EXPECT_EQ(contour_joint_block_given(handle, 2).block.arc.k.state, CC_FIELD_UNSET);
    EXPECT_NEAR(contour_block(handle, 2).arc.k.value, -2, 1e-8);
    contour_destroy(handle);
}

// --- Воспроизводящие тесты находок аудита 2026-12-07 (F-01, F-02, F-03). ---

// F-01: некасательный стык дуга→линия. Контрольный пример аудита: точка
// (15,0), CCW-дуга до (10,-5) с центром (10,0), линия до (17,-5); припуск 0,
// R1, справа, T5. Корни пересечения обязаны строиться вдоль единичного
// направления линии, а стык — лежать на обоих носителях. Ожидание: центр
// смещённой дуги (10,1), радиус 6, линия на Z=-3, стык (14.472135955,-3);
// в листе R2 - X28.944 Z-3.000.
TEST(ContourC, ToolRadiusArcToLineJoinLiesOnBothCarriers) {
    ContourC *handle = contour_create();
    const CCBlock p0 = point(15.0, 0.0);
    const CCBlock arc = arcToPoint(10.0, -5.0, 5.0, 10.0, 0.0, CC_DIR_CCW);
    const CCBlock tail = lineToEnd(17.0, -5.0);
    ASSERT_EQ(contour_append(handle, &p0), CC_APPEND_OK);
    ASSERT_EQ(contour_append(handle, &arc), CC_APPEND_OK);
    ASSERT_EQ(contour_append(handle, &tail), CC_APPEND_OK);

    const MachiningCall call = machining(handle, 1.0, 0, 5, 2);
    ASSERT_EQ(call.status, CC_RESULT_OK);
    ASSERT_EQ(call.part_count, 3);
    const double join_x = 14.472135955;
    // R2 — дуга: центр (10,1), радиус 6, конец — стык на Z=-3.
    EXPECT_EQ(call.parts[1].kind, CC_KIND_ARC);
    EXPECT_NEAR(call.parts[1].center.x, 10.0, 1e-9);
    EXPECT_NEAR(call.parts[1].center.z, 1.0, 1e-9);
    EXPECT_NEAR(call.parts[1].radius, 6.0, 1e-9);
    EXPECT_NEAR(call.parts[1].end.x, join_x, 1e-8);
    EXPECT_NEAR(call.parts[1].end.z, -3.0, 1e-9);
    // Стык лежит на несущей окружности.
    EXPECT_NEAR(std::hypot(call.parts[1].end.x - call.parts[1].center.x,
                           call.parts[1].end.z - call.parts[1].center.z),
                6.0, 1e-7);
    // P3 — линия на Z=-3 от стыка до (17,-3).
    EXPECT_EQ(call.parts[2].kind, CC_KIND_LINE);
    EXPECT_NEAR(call.parts[2].start.x, join_x, 1e-8);
    EXPECT_NEAR(call.parts[2].start.z, -3.0, 1e-9);
    EXPECT_NEAR(call.parts[2].end.x, 17.0, 1e-9);
    EXPECT_NEAR(call.parts[2].end.z, -3.0, 1e-9);
    EXPECT_NE(call.text.find("R2 - X28.944 Z-3.000 R6.000"), std::string::npos);
    contour_destroy(handle);
}

// F-01, граница: если правильный стык лежит за концом линии (выход на
// X=11), геометрия невозможна — ошибка без частей и без P/R-листа.
TEST(ContourC, ToolRadiusImpossibleJoinBeyondLineEndIsRejected) {
    ContourC *handle = contour_create();
    const CCBlock p0 = point(15.0, 0.0);
    const CCBlock arc = arcToPoint(10.0, -5.0, 5.0, 10.0, 0.0, CC_DIR_CCW);
    const CCBlock tail = lineToEnd(11.0, -5.0);
    ASSERT_EQ(contour_append(handle, &p0), CC_APPEND_OK);
    ASSERT_EQ(contour_append(handle, &arc), CC_APPEND_OK);
    ASSERT_EQ(contour_append(handle, &tail), CC_APPEND_OK);

    const MachiningCall call = machining(handle, 1.0, 0, 5, 2);
    EXPECT_EQ(call.status, CC_RESULT_TOOL);
    EXPECT_EQ(call.part_count, 0);
    EXPECT_EQ(call.text_bytes, 0);
    EXPECT_EQ(call.failed_source, 2);  // линия — блок с индексом 2
    contour_destroy(handle);
    // Граница из аудита F-01: противоположная (левая) сторона того же
    // примера не имеет пересечения носителей и даёт статус 7 без частей.
    ContourC *left = contour_create();
    const CCBlock p1 = point(15.0, 0.0);
    const CCBlock arc1 = arcToPoint(10.0, -5.0, 5.0, 10.0, 0.0, CC_DIR_CCW);
    const CCBlock tail1 = lineToEnd(17.0, -5.0);
    ASSERT_EQ(contour_append(left, &p1), CC_APPEND_OK);
    ASSERT_EQ(contour_append(left, &arc1), CC_APPEND_OK);
    ASSERT_EQ(contour_append(left, &tail1), CC_APPEND_OK);
    const MachiningCall opposite = machining(left, 1.0, 1, 5, 2);
    EXPECT_EQ(opposite.status, CC_RESULT_TOOL);
    EXPECT_EQ(opposite.part_count, 0);
    contour_destroy(left);
}

// F-03: короткий допустимый прямой угол. cross product коротких
// перпендикулярных отрезков (8.1e-9 в масштабе 1) раньше сравнивался с
// абсолютным порогом 1e-8 и ошибочно считался параллельным. Ожидание:
// обе линии направлены вперёд, стык (10.00013, 0.00008) в масштабе 1.
TEST(ContourC, ToolRadiusShortPerpendicularCornerPassesAtScales) {
    for (const double scale : {1.0, 10.0, 0.1}) {
        ContourC *handle = contour_create();
        const CCBlock p0 = point(10.0, 0.0);
        const CCBlock first = lineToEnd(10.0 + 9e-5 * scale, 0.0);
        const CCBlock second = lineToEnd(10.0 + 9e-5 * scale, -9e-5 * scale);
        ASSERT_EQ(contour_append(handle, &p0), CC_APPEND_OK);
        ASSERT_EQ(contour_append(handle, &first), CC_APPEND_OK);
        ASSERT_EQ(contour_append(handle, &second), CC_APPEND_OK);

        const MachiningCall call = machining(handle, 4e-5 * scale, 0, 5, 1);
        ASSERT_EQ(call.status, CC_RESULT_OK) << "scale " << scale;
        ASSERT_EQ(call.part_count, 3) << "scale " << scale;
        // Допуск стыка: в масштабе 1 - точные значения аудита; на других
        // масштабах различие смещённых концов может быть меньше допуска
        // точности хранения D-002 (0.00001 мм), и стык сходится в его пределах.
        const double tol = scale == 1.0 ? 1e-12 : 1e-5;
        // Стык на (10.00013, 0.00008) в масштабе 1.
        EXPECT_NEAR(call.parts[1].end.x, 10.0 + 13e-5 * scale, tol) << "scale " << scale;
        EXPECT_NEAR(call.parts[1].end.z, 8e-5 * scale, tol) << "scale " << scale;
        // Обе линии направлены вперёд.
        EXPECT_NEAR(call.parts[1].start.x, 10.0, 1e-12) << "scale " << scale;
        EXPECT_NEAR(call.parts[2].start.x, 10.0 + 13e-5 * scale, tol) << "scale " << scale;
        EXPECT_NEAR(call.parts[2].start.z, 8e-5 * scale, tol) << "scale " << scale;
        EXPECT_NEAR(call.parts[2].end.x, 10.0 + 13e-5 * scale, tol) << "scale " << scale;
        EXPECT_NEAR(call.parts[2].end.z, -5e-5 * scale, tol) << "scale " << scale;
        contour_destroy(handle);
    }
}

// F-03, регрессия: истинно параллельные носители (разворот на 180 градусов)
// остаются неоднозначными — коррекция отклоняется.
TEST(ContourC, ToolRadiusReversedSegmentRemainsRejected) {
    ContourC *handle = contour_create();
    const CCBlock p0 = point(10.0, 0.0);
    const CCBlock out = lineToEnd(10.00009, 0.0);
    const CCBlock back = lineToEnd(10.0, 0.0);
    ASSERT_EQ(contour_append(handle, &p0), CC_APPEND_OK);
    ASSERT_EQ(contour_append(handle, &out), CC_APPEND_OK);
    ASSERT_EQ(contour_append(handle, &back), CC_APPEND_OK);

    const MachiningCall call = machining(handle, 4e-5, 0, 5, 1);
    EXPECT_EQ(call.status, CC_RESULT_TOOL);
    EXPECT_EQ(call.part_count, 0);
    contour_destroy(handle);
}

// F-02: противоречивая длина линии при заданных обеих координатах
// отклоняется решателем. Загрузка файла и мобильная правка идут через один
// contour_append, поэтому отказ одинаков на обоих путях; отказ не меняет
// уже собранный контур.
TEST(ContourC, ContradictoryLineLengthRejectedOnAppend) {
    ContourC *handle = contour_create();
    const CCBlock p0 = point(5.0, 0.0);
    CCBlock bad = lineToEnd(5.0, -10.0);
    bad.line.length = given(99.0);
    ASSERT_EQ(contour_append(handle, &p0), CC_APPEND_OK);
    EXPECT_EQ(contour_append(handle, &bad), CC_APPEND_CONTRADICTION);
    EXPECT_EQ(contour_size(handle), 1);
    // Согласованный проект после отказа продолжает работать.
    CCBlock good = lineToEnd(5.0, -10.0);
    good.line.length = given(10.0);
    EXPECT_EQ(contour_append(handle, &good), CC_APPEND_OK);
    EXPECT_EQ(contour_status(handle, 1), CC_STATUS_SOLVED);
    EXPECT_EQ(contour_output_count(handle), 2);
    EXPECT_EQ(outputLine(handle, 1), "P2 - X5.000 Z-10.000");
    contour_destroy(handle);
}

// F-02, граница допуска: расхождение в пределах точности хранения
// (D-002, 0.00001 мм) согласовано, сверх — противоречие.
TEST(ContourC, LineLengthConsistencyUsesStorageTolerance) {
    ContourC *handle = contour_create();
    const CCBlock p0 = point(5.0, 0.0);
    CCBlock within = lineToEnd(5.0, -10.0);
    within.line.length = given(10.000009);
    ASSERT_EQ(contour_append(handle, &p0), CC_APPEND_OK);
    EXPECT_EQ(contour_append(handle, &within), CC_APPEND_OK);
    EXPECT_EQ(contour_status(handle, 1), CC_STATUS_SOLVED);
    contour_destroy(handle);

    ContourC *other = contour_create();
    const CCBlock start = point(5.0, 0.0);
    CCBlock beyond = lineToEnd(5.0, -10.0);
    beyond.line.length = given(10.000011);
    ASSERT_EQ(contour_append(other, &start), CC_APPEND_OK);
    EXPECT_EQ(contour_append(other, &beyond), CC_APPEND_CONTRADICTION);
    contour_destroy(other);
}
