// Форматирование решённой части контура по правилам D-009.
#include "output.h"

#include <array>
#include <charconv>

namespace contour {

namespace {

std::string formatNumber(double value) {
    std::array<char, 64> buffer{};
    // std::to_chars принимает диапазон char*; второй указатель задаёт конец
    // фиксированного локального буфера и не выходит за его границы.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                                      std::chars_format::fixed, 3);
    return std::string(buffer.data(), result.ptr);
}

}  // namespace

std::vector<std::string> formatContour(const Contour &contour, double scale_x) {
    std::vector<std::string> output;
    for (std::size_t index = 0; index < contour.size(); ++index) {
        if (contour.statusOf(index) != SolveStatus::Solved) {
            break;
        }

        const Element current = contour.block(index);
        const std::size_t number = index + 1;
        // Уточнение №3 D-009 (2026-11-20): каждый решённый блок выводит одну
        // строку. Отрезок — это отдельное перемещение G01, его конечная точка
        // обязательна в списке; правило «отрезок не выводится» отменено
        // (находка владельца: контур из одних линий выводил только начальную
        // точку).

        const std::string prefix = current.kind == ElementKind::Arc ? "R" : "P";
        std::string line = prefix + std::to_string(number) + " - X" +
                           formatNumber(current.x.value * scale_x) + " Z" +
                           formatNumber(current.z.value);
        if (current.kind == ElementKind::Arc) {
            line += " R" + formatNumber(current.radius.value);
        }
        output.push_back(line);
    }
    return output;
}

}  // namespace contour
