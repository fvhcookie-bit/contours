// Форматирование решённой части контура по правилам D-009.
#include "output.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>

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

constexpr std::array<Point, 4> directions = {Point{0, 1}, Point{1, 0}, Point{0, -1}, Point{-1, 0}};

bool trimToDirection(ProfilePart &incoming, Point v, double after, Transition t,
                     ProfilePart &insert, bool terminal = false) {
    const Point b = incoming.end;
    const bool initial = incoming.kind == ElementKind::Point;
    const double before = std::hypot(b.x - incoming.start.x, b.z - incoming.start.z);
    if ((!initial && incoming.kind != ElementKind::Line) ||
        (!initial && before <= kStorageTolerance))
        return false;
    const Point u =
        initial ? directions.at(static_cast<std::size_t>(t.approach))
                : Point{(b.x - incoming.start.x) / before, (b.z - incoming.start.z) / before};
    const double turn = cross(u, v);
    if (std::abs(turn) < 1e-12)
        return false;
    double back = t.size, forward = 0;
    if (t.kind == TransitionKind::Chamfer) {
        // H4: направление прямой +45 градусов, делитель из P3.
        const double sign = terminal && turn < 0 ? -1.0 : 1.0;
        const Point w{u.x + sign * u.z, u.z - sign * u.x};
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
    return true;
}

bool trimCorner(ProfilePart &incoming, ProfilePart &outgoing, Transition t, ProfilePart &insert) {
    const Point b = incoming.end;
    const double after = std::hypot(outgoing.end.x - b.x, outgoing.end.z - b.z);
    if (outgoing.kind != ElementKind::Line || after <= kStorageTolerance)
        return false;
    const Point v{(outgoing.end.x - b.x) / after, (outgoing.end.z - b.z) / after};
    if (!trimToDirection(incoming, v, after, t, insert))
        return false;
    outgoing.start = insert.end;
    return true;
}

double arcTravel(Point a, Point b, double sense) {
    const double angle = std::atan2(sense * cross(a, b), a.x * b.x + a.z * b.z);
    const double pi = std::acos(-1.0);
    return angle < 0 ? angle + 2 * pi : angle;
}

// Centre of a terminal fillet is on both the offset exit ray and a circle
// concentric with the incoming arc. Retain only a directed tangency on both.
bool roundArcEnd(ProfilePart &part, Point exit, double radius, ProfilePart &insert) {
    const Point origin{part.arc.i.value, part.arc.k.value};
    const Point radial{part.end.x - origin.x, part.end.z - origin.z};
    const double r = part.radius;
    if (!(r > kStorageTolerance))
        return false;
    const double sense = part.arc.direction == ArcDirection::CounterClockwise ? 1 : -1;
    const Point tangent{sense * radial.z / r, -sense * radial.x / r};
    const double turn = cross(tangent, exit);
    if (std::abs(turn) < 1e-12)
        return false;
    const double side = std::copysign(1.0, turn);
    const double locus = r - side * sense * radius;
    if (std::abs(locus) <= kStorageTolerance)
        return false;
    const Point normal{exit.z, -exit.x};
    const Point base = offset(part.end, normal, side * radius);
    const Point relative{base.x - origin.x, base.z - origin.z};
    const double distance = std::abs(cross(exit, relative));
    if (distance > std::abs(locus) + kStorageTolerance)
        return false;
    const double h =
        std::sqrt(std::max(0.0, std::abs(locus) - distance) * (std::abs(locus) + distance));
    const double alongRay = -(relative.x * exit.x + relative.z * exit.z);
    const double pi = std::acos(-1.0);
    const Point start{part.start.x - origin.x, part.start.z - origin.z};
    const double sweep = nearlyEqual(part.start, part.end) && part.arc.b2.value >= 360
                             ? 2 * pi
                             : arcTravel(start, radial, sense);
    std::optional<ProfilePart> candidate;
    double remaining = 0;
    for (const double advance : {alongRay - h, alongRay + h}) {
        if (!(advance > kStorageTolerance) || !std::isfinite(advance))
            continue;
        const Point center = offset(base, exit, advance);
        const Point unit{(center.x - origin.x) / locus, (center.z - origin.z) / locus};
        const Point join = offset(origin, unit, r);
        const Point end = offset(part.end, exit, advance);
        const Point filletStart{join.x - center.x, join.z - center.z};
        const Point filletEnd{end.x - center.x, end.z - center.z};
        const double filletSweep = arcTravel(filletStart, filletEnd, side);
        const double removed = arcTravel(unit, radial, sense);
        if (removed > sweep + kStorageTolerance / r || filletSweep >= pi ||
            filletSweep * radius <= kStorageTolerance)
            continue;
        if (candidate && !nearlyEqual(candidate->start, join))
            return false;
        remaining = std::max(0.0, sweep - removed);
        candidate = ProfilePart{ElementKind::Arc, join, end, {}, radius, part.source};
        candidate->arc.i = {center.x, FieldState::Computed};
        candidate->arc.k = {center.z, FieldState::Computed};
        candidate->arc.direction =
            side > 0 ? ArcDirection::CounterClockwise : ArcDirection::Clockwise;
        candidate->arc.b2 = {filletSweep * 180 / pi, FieldState::Computed};
    }
    if (!candidate)
        return false;
    part.end = candidate->start;
    part.arc.b2 = {remaining * 180 / pi, FieldState::Computed};
    insert = *candidate;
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
    const auto end = contour.endTransition();
    if (end.kind != TransitionKind::None && contour.size() > 1 &&
        contour.statusOf(contour.size() - 1) == SolveStatus::Solved) {
        if (consumedOutgoing || parts.empty())
            return std::nullopt;
        ProfilePart insert{};
        const Point exit = directions.at(static_cast<std::size_t>(end.approach));
        const bool ok =
            parts.back().kind == ElementKind::Arc && end.kind == TransitionKind::Round
                ? roundArcEnd(parts.back(), exit, end.size, insert)
                : trimToDirection(parts.back(), exit, std::numeric_limits<double>::infinity(), end,
                                  insert, true);
        if (!ok)
            return std::nullopt;
        if (nearlyEqual(parts.back().start, parts.back().end))
            parts.pop_back();
        parts.push_back(insert);
    }
    return parts;
}

std::vector<std::string> formatContour(const Contour &contour, double scale_x) {
    const auto profile = buildProfile(contour);
    return profile ? formatProfile(*profile, scale_x) : std::vector<std::string>{};
}

std::vector<std::string> formatProfile(const std::vector<ProfilePart> &profile, double scale_x) {
    std::vector<std::string> output;
    for (const auto &current : profile) {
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
