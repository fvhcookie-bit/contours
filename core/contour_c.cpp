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
    if (block.x.state == CC_FIELD_INCREMENT) {
        element.deltaX = {block.x.value, contour::FieldState::Given};
        element.x = {};
    }
    if (block.z.state == CC_FIELD_INCREMENT) {
        element.deltaZ = {block.z.value, contour::FieldState::Given};
        element.z = {};
    }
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
    if (!element.x.hasValue() && element.deltaX.hasValue())
        block.x = {element.deltaX.value, CC_FIELD_INCREMENT};
    if (!element.z.hasValue() && element.deltaZ.hasValue())
        block.z = {element.deltaZ.value, CC_FIELD_INCREMENT};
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

int contour_append_joint(ContourC *handle, const CCJointBlock *block) {
    if (!handle || !block || (block->tangent_to_previous != 0 && block->tangent_to_previous != 1))
        return -1;
    auto element = fromC(block->block);
    element.tangentToPrevious = block->tangent_to_previous != 0;
    return appendToC(handle->contour.append(element));
}

CCJointBlock contour_joint_block(ContourC *handle, int index) {
    return {contour_block(handle, index),
            handle && index >= 0 &&
                    handle->contour.block(static_cast<std::size_t>(index)).tangentToPrevious
                ? 1
                : 0};
}

CCJointBlock contour_joint_block_given(ContourC *handle, int index) {
    auto result = contour_joint_block(handle, index);
    result.block = contour_block_given(handle, index);
    return result;
}

int contour_append_transition(ContourC *handle, const CCTransitionBlock *input) {
    if (!handle || !input || input->transition < 0 || input->transition > 2 ||
        (input->tangent_to_previous != 0 && input->tangent_to_previous != 1))
        return -1;
    auto b = fromC(input->block);
    b.tangentToPrevious = input->tangent_to_previous != 0;
    b.transition = {static_cast<contour::TransitionKind>(input->transition), input->size,
                    input->approach};
    return appendToC(handle->contour.append(b));
}

CCTransitionBlock contour_transition_block(ContourC *handle, int index) {
    if (!handle || index < 0)
        return {};
    auto b = handle->contour.block(static_cast<std::size_t>(index));
    return {toC(b), b.tangentToPrevious ? 1 : 0, static_cast<int>(b.transition.kind),
            b.transition.size, b.transition.approach};
}
CCTransitionBlock contour_transition_block_given(ContourC *handle, int index) {
    auto b = contour_transition_block(handle, index);
    b.block = contour_block_given(handle, index);
    return b;
}
int contour_profile(ContourC *handle, CCProfilePart *parts, int capacity) {
    if (!handle || capacity < 0)
        return -1;
    const auto profile = contour::buildProfile(handle->contour);
    if (!profile)
        return -1;
    const int count = static_cast<int>(profile->size());
    if (!parts)
        return count;
    if (capacity < count)
        return -1;
    std::vector<CCProfilePart> converted;
    for (const auto &p : *profile)
        converted.push_back({{p.start.x, p.start.z},
                             {p.end.x, p.end.z},
                             {p.arc.i.value, p.arc.k.value},
                             p.radius,
                             static_cast<int>(p.kind),
                             static_cast<int>(p.arc.direction),
                             static_cast<int>(p.source)});
    if (count > 0)
        std::memcpy(parts, converted.data(), converted.size() * sizeof(CCProfilePart));
    return count;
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

int contour_arc_center_alternative_count(ContourC *handle, int index) {
    if (handle == nullptr || index < 0)
        return -1;
    return static_cast<int>(
        handle->contour.arcCenterAlternativeCount(static_cast<std::size_t>(index)));
}

CCArcCenter contour_arc_center_alternative(ContourC *handle, int index, int which) {
    if (handle == nullptr || index < 0 || which < 0)
        return CCArcCenter{0.0, 0.0};
    const contour::Point center = handle->contour.arcCenterAlternative(
        static_cast<std::size_t>(index), static_cast<contour::Contour::Variant>(which));
    return CCArcCenter{center.x, center.z};
}

int contour_resolve_arc_center_alternative(ContourC *handle, int index, int which) {
    if (handle == nullptr || index < 0 || which < 0)
        return -1;
    return handle->contour.resolveArcCenterAlternative(
               static_cast<std::size_t>(index), static_cast<contour::Contour::Variant>(which))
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
