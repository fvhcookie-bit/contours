// C ABI для контура геометрического ядра (D-026).
#include "contour_c.h"

#include "contour.h"
#include "output.h"

#include <cstring>
#include <string>
#include <vector>

struct ContourC {
    contour::Contour contour;
};

namespace {

contour::Field fromC(CCField field) {
    return contour::Field{field.value, static_cast<contour::FieldState>(field.state)};
}

contour::Element fromC(CCBlock block) {
    contour::Element element;
    element.kind = static_cast<contour::ElementKind>(block.kind);
    element.x = fromC(block.x);
    element.z = fromC(block.z);
    element.radius = fromC(block.radius);
    element.line.length = fromC(block.line.length);
    element.line.a1 = fromC(block.line.a1);
    element.line.a2 = fromC(block.line.a2);
    element.arc.i = fromC(block.arc.i);
    element.arc.k = fromC(block.arc.k);
    element.arc.b1 = fromC(block.arc.b1);
    element.arc.b2 = fromC(block.arc.b2);
    element.arc.direction = block.arc.direction == CC_DIR_CW
                                ? contour::ArcDirection::Clockwise
                                : contour::ArcDirection::CounterClockwise;
    return element;
}

CCField toC(contour::Field field) {
    return CCField{field.value, static_cast<int>(field.state)};
}

CCBlock toC(contour::Element element) {
    CCBlock block{};
    block.kind = static_cast<int>(element.kind);
    block.x = toC(element.x);
    block.z = toC(element.z);
    block.radius = toC(element.radius);
    block.line.length = toC(element.line.length);
    block.line.a1 = toC(element.line.a1);
    block.line.a2 = toC(element.line.a2);
    block.arc.i = toC(element.arc.i);
    block.arc.k = toC(element.arc.k);
    block.arc.b1 = toC(element.arc.b1);
    block.arc.b2 = toC(element.arc.b2);
    block.arc.direction =
        element.arc.direction == contour::ArcDirection::Clockwise ? CC_DIR_CW : CC_DIR_CCW;
    return block;
}

int statusToC(contour::SolveStatus status) {
    return static_cast<int>(status);
}

int appendToC(contour::AppendResult result) {
    return static_cast<int>(result);
}

CCBlock emptyBlock() {
    CCBlock block{};
    block.kind = CC_KIND_POINT;
    return block;
}

CCPoint emptyPoint() {
    return CCPoint{0.0, 0.0};
}

}  // namespace

ContourC *contour_create(void) {
    return new ContourC{};
}

void contour_destroy(ContourC *handle) {
    delete handle;
}

int contour_append(ContourC *handle, const CCBlock *block) {
    if (handle == nullptr || block == nullptr) {
        return -1;
    }
    return appendToC(handle->contour.append(fromC(*block)));
}

int contour_size(ContourC *handle) {
    if (handle == nullptr) {
        return -1;
    }
    return static_cast<int>(handle->contour.size());
}

int contour_status(ContourC *handle, int index) {
    if (handle == nullptr || index < 0 || index >= contour_size(handle)) {
        return -1;
    }
    return statusToC(handle->contour.statusOf(static_cast<std::size_t>(index)));
}

CCBlock contour_block(ContourC *handle, int index) {
    if (handle == nullptr || index < 0 || index >= contour_size(handle)) {
        return emptyBlock();
    }
    return toC(handle->contour.block(static_cast<std::size_t>(index)));
}

CCPoint contour_start(ContourC *handle, int index) {
    if (handle == nullptr || index < 0 || index >= contour_size(handle)) {
        return emptyPoint();
    }
    const contour::Point point = handle->contour.startOf(static_cast<std::size_t>(index));
    return CCPoint{point.x, point.z};
}

int contour_output_count(ContourC *handle) {
    return contour_output_count_scaled(handle, 1);
}

CCBlock contour_block_given(ContourC *handle, int index) {
    if (handle == nullptr || index < 0 || index >= contour_size(handle)) {
        return emptyBlock();
    }
    return toC(handle->contour.blockGiven(static_cast<std::size_t>(index)));
}

int contour_alternative_count(ContourC *handle, int index) {
    if (handle == nullptr || index < 0) {
        return -1;
    }
    return static_cast<int>(handle->contour.alternativeCount(static_cast<std::size_t>(index)));
}

CCPoint contour_alternative(ContourC *handle, int index, int which) {
    if (handle == nullptr || index < 0 || which < 0) {
        return emptyPoint();
    }
    const contour::Point point = handle->contour.alternative(
        static_cast<std::size_t>(index),
        static_cast<contour::Contour::Variant>(static_cast<std::size_t>(which)));
    return CCPoint{point.x, point.z};
}

int contour_resolve_alternative(ContourC *handle, int index, int which) {
    if (handle == nullptr || index < 0 || which < 0) {
        return -1;
    }
    return handle->contour.resolveAlternative(
               static_cast<std::size_t>(index),
               static_cast<contour::Contour::Variant>(static_cast<std::size_t>(which)))
               ? 0
               : -1;
}

double contour_angle(ContourC *handle, int index) {
    if (handle == nullptr || index < 0 || index >= contour_size(handle) ||
        handle->contour.statusOf(static_cast<std::size_t>(index)) != contour::SolveStatus::Solved) {
        return 0.0;
    }
    return handle->contour.angleOf(static_cast<std::size_t>(index));
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
int contour_turning_preferred(double start_x, double start_z, double previous_angle_rad,
                              double first_x, double first_z, double second_x, double second_z) {
    return contour::turningPreferred(contour::Point{start_x, start_z}, previous_angle_rad,
                                     contour::Point{first_x, first_z},
                                     contour::Point{second_x, second_z});
}

int contour_output_count_scaled(ContourC *handle, int scale_x) {
    if (handle == nullptr) {
        return -1;
    }
    return static_cast<int>(contour::formatContour(handle->contour, scale_x).size());
}

int contour_output_line(ContourC *handle, int index, char *buffer, int buffer_size) {
    return contour_output_line_scaled(handle, index, 1, buffer, buffer_size);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
int contour_output_line_scaled(ContourC *handle, int index, int scale_x, char *buffer,
                               int buffer_size) {
    if (handle == nullptr || index < 0) {
        return -1;
    }
    const std::vector<std::string> output = contour::formatContour(handle->contour, scale_x);
    if (index >= static_cast<int>(output.size())) {
        return -1;
    }
    const std::string &line = output.at(static_cast<std::size_t>(index));
    const int required = static_cast<int>(line.size());
    if (buffer == nullptr) {
        return required;
    }
    if (buffer_size < required + 1) {
        return -2;
    }
    std::memcpy(buffer, line.c_str(), line.size() + 1);
    return required;
}

void contour_clear(ContourC *handle) {
    if (handle != nullptr) {
        handle->contour = contour::Contour{};
    }
}
