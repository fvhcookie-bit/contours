// Тесты C ABI над геометрическим ядром (D-026).
#include <gtest/gtest.h>

#include "core/contour_c.h"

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

}  // namespace

TEST(ContourC, CreateDestroyAndNullSafety) {
    EXPECT_EQ(contour_append(nullptr, nullptr), -1);
    EXPECT_EQ(contour_size(nullptr), -1);
    EXPECT_EQ(contour_status(nullptr, 0), -1);
    EXPECT_EQ(contour_block(nullptr, 0).kind, CC_KIND_POINT);
    EXPECT_DOUBLE_EQ(contour_start(nullptr, 0).x, 0.0);
    EXPECT_EQ(contour_output_count(nullptr), -1);
    EXPECT_EQ(contour_output_line(nullptr, 0, nullptr, 0), -1);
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
