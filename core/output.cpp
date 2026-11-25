// Форматирование решённой части контура по правилам D-009.
#include "output.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>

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

double cross(Point a, Point b) {
    return a.z * b.x - a.x * b.z;
}
Point offset(Point p, Point u, double d) {
    return {p.x + d * u.x, p.z + d * u.z};
}

bool trimCorner(ProfilePart &incoming, ProfilePart &outgoing, Transition t, ProfilePart &insert) {
    const Point b = incoming.end;
    const bool initial = incoming.kind == ElementKind::Point;
    const double before = std::hypot(b.x - incoming.start.x, b.z - incoming.start.z);
    const double after = std::hypot(outgoing.end.x - b.x, outgoing.end.z - b.z);
    if (outgoing.kind != ElementKind::Line || (!initial && incoming.kind != ElementKind::Line) ||
        (!initial && before <= kStorageTolerance) || after <= kStorageTolerance)
        return false;
    const std::array<Point, 4> directions = {Point{0, 1}, Point{1, 0}, Point{0, -1}, Point{-1, 0}};
    const Point u =
        initial ? directions.at(static_cast<std::size_t>(t.approach))
                : Point{(b.x - incoming.start.x) / before, (b.z - incoming.start.z) / before};
    const Point v{(outgoing.end.x - b.x) / after, (outgoing.end.z - b.z) / after};
    const double turn = cross(u, v);
    if (std::abs(turn) < 1e-12)
        return false;
    double back = t.size, forward = 0;
    if (t.kind == TransitionKind::Chamfer) {
        // H4: направление прямой +45 градусов, делитель из P3.
        const Point w{u.x + u.z, u.z - u.x};
        const double det = cross(v, w);
        if (std::abs(det) < 1e-12)
            return false;
        forward = -back * cross(u, w) / det;
    } else {
        const double dot = u.x * v.x + u.z * v.z;
        back = t.size * std::tan(std::atan2(std::abs(turn), dot) / 2);
        forward = back;
    }
    if (!std::isfinite(forward) || !std::isfinite(back) || forward <= 0 ||
        (!initial && back > before + kStorageTolerance) || forward > after + kStorageTolerance)
        return false;
    const Point p = offset(b, u, -(initial ? back : std::min(back, before)));
    const Point q = offset(b, v, std::min(forward, after));
    insert = {ElementKind::Line, p, q, {}, 0, incoming.source};
    if (t.kind == TransitionKind::Round) {
        const Point center = offset(p, {u.z, -u.x}, std::copysign(t.size, turn));
        insert.kind = ElementKind::Arc;
        insert.arc.i = {center.x, FieldState::Computed};
        insert.arc.k = {center.z, FieldState::Computed};
        insert.arc.direction = turn > 0 ? ArcDirection::CounterClockwise : ArcDirection::Clockwise;
        insert.radius = t.size;
    }
    incoming.end = p;
    if (initial)
        incoming.start = p;
    outgoing.start = q;
    return true;
}
}  // namespace

std::optional<std::vector<ProfilePart>> buildProfile(const Contour &contour) {
    std::vector<ProfilePart> parts;
    Transition previous;
    bool consumedOutgoing = false;
    for (std::size_t i = 0; i < contour.size() && contour.statusOf(i) == SolveStatus::Solved; ++i) {
        const auto b = contour.block(i);
        ProfilePart part{b.kind, contour.startOf(i), {b.x.value, b.z.value},
                         b.arc,  b.radius.value,     i};
        consumedOutgoing = false;
        if (previous.kind != TransitionKind::None) {
            ProfilePart insert{};
            if (!trimCorner(parts.back(), part, previous, insert))
                return std::nullopt;
            if (parts.back().kind == ElementKind::Line &&
                nearlyEqual(parts.back().start, parts.back().end))
                parts.pop_back();
            parts.push_back(insert);
            consumedOutgoing = nearlyEqual(part.start, part.end);
        }
        parts.push_back(part);
        previous = b.transition;
    }
    if (consumedOutgoing)
        parts.pop_back();
    return parts;
}

std::vector<std::string> formatContour(const Contour &contour, double scale_x) {
    std::vector<std::string> output;
    const auto profile = buildProfile(contour);
    if (!profile)
        return output;
    for (const auto &current : *profile) {
        const auto number = output.size() + 1;
        const std::string prefix = current.kind == ElementKind::Arc ? "R" : "P";
        std::string line = prefix + std::to_string(number) + " - X" +
                           formatNumber(current.end.x * scale_x) + " Z" +
                           formatNumber(current.end.z);
        if (current.kind == ElementKind::Arc) {
            line += " R" + formatNumber(current.radius);
        }
        output.push_back(line);
    }
    return output;
}

}  // namespace contour
