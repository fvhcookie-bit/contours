#include "contour.h"

namespace contour {

AppendResult Contour::append(Element element) {
    if (elements_.empty()) {
        if (element.kind != ElementKind::Point) {
            return AppendResult::Empty;
        }
        elements_.push_back(element);
        return AppendResult::Ok;
    }

    // Непрерывность обеспечена конструкцией: начало элемента = конец предыдущего.
    // Конечную точку нового элемента задаёт вызывающий.
    elements_.push_back(element);
    return AppendResult::Ok;
}

Point Contour::currentEnd() const {
    if (elements_.empty()) {
        return Point{};
    }
    return elements_.back().end;
}

}  // namespace contour
