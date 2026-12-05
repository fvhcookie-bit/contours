#include "allowance.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace contour {
namespace {

Point difference(Point a, Point b) {
    return {a.x - b.x, a.z - b.z};
}

Point along(Point p, Point direction, double distance) {
    return {p.x + direction.x * distance, p.z + direction.z * distance};
}

double cross(Point a, Point b) {
    return a.z * b.x - a.x * b.z;
}

double dot(Point a, Point b) {
    return a.x * b.x + a.z * b.z;
}

bool finite(Point p) {
    return std::isfinite(p.x) && std::isfinite(p.z);
}

bool valid(const Allowance &setting) {
    if (!std::isfinite(setting.x) || !std::isfinite(setting.z))
        return false;
    switch (setting.mode) {
    case AllowanceMode::Axes:
        return true;
    case AllowanceMode::Normal:
        return setting.z == 0;
    case AllowanceMode::StockLeft:
    case AllowanceMode::StockRight:
        return setting.x >= 0 && setting.z >= 0;
    }
    return false;
}

double stockComponent(double amount, double normalComponent) {
    return normalComponent == 0 ? 0 : std::copysign(amount, normalComponent);
}

Point displacement(const Allowance &setting, Point left) {
    if (setting.mode == AllowanceMode::Axes)
        return {setting.x, setting.z};
    if (setting.mode == AllowanceMode::Normal)
        return along({}, left, setting.x);
    const double sign = setting.mode == AllowanceMode::StockLeft ? 1 : -1;
    return {sign * stockComponent(setting.x, left.x), sign * stockComponent(setting.z, left.z)};
}

struct Carrier {
    Point direction;
    Point left;
    Point shift;
    double distance;  // Signed perpendicular distance from the original line.
};

// Both carriers pass near the original contour vertex, so solve in coordinates
// relative to that vertex. An axial shift along a cone then has no spurious
// effect on its ends other than the perpendicular component of the shift.
bool joint(Point vertex, const Carrier &a, const Carrier &b, Point &result) {
    const Point onA = along({}, a.left, a.distance);
    const Point onB = along({}, b.left, b.distance);
    const double determinant = cross(a.direction, b.direction);
    if (std::abs(determinant) <= 16 * std::numeric_limits<double>::epsilon()) {
        // For coincident carriers retain the perpendicular projection of the
        // old vertex. Parallel, distinct carriers would require a new step.
        if (!nearlyEqual(dot(onA, b.left), b.distance))
            return false;
        result = along(vertex, a.left, a.distance);
    } else {
        const double t = cross(difference(onB, onA), b.direction) / determinant;
        result = along(along(vertex, a.left, a.distance), a.direction, t);
    }
    return finite(result);
}

Point freeEnd(Point p, const Carrier &line) {
    if (line.direction.z == 0)  // A face moves with its axial allowance.
        return along(p, line.shift, 1);
    // Intersect the displaced infinite line with the original boundary Z.
    return {p.x + line.distance / line.direction.z, p.z};
}

constexpr double pi = 3.14159265358979323846;

Point center(const ProfilePart &p) {
    return {p.arc.i.value, p.arc.k.value};
}

double length(Point p) {
    return std::hypot(p.x, p.z);
}

bool makeCarrier(const ProfilePart &p, const Allowance &setting, ProfilePart &shifted,
                 Carrier &line) {
    if (p.kind == ElementKind::Arc) {
        if (!std::isfinite(p.radius) || p.radius <= 0 || !finite(center(p)))
            return false;
        if (setting.mode == AllowanceMode::Axes) {
            shifted.arc.i.value += setting.x;
            shifted.arc.k.value += setting.z;
        } else {
            double left = setting.x;
            if (setting.mode != AllowanceMode::Normal)
                left = std::max(setting.x, setting.z) *
                       (setting.mode == AllowanceMode::StockLeft ? 1 : -1);
            shifted.radius += (p.arc.direction == ArcDirection::Clockwise ? left : -left);
        }
        return finite(center(shifted)) && std::isfinite(shifted.radius) &&
               shifted.radius > kStorageTolerance;
    }
    const Point delta = difference(p.end, p.start);
    const double extent = length(delta);
    if (p.kind != ElementKind::Line || !std::isfinite(extent) || extent <= kStorageTolerance)
        return false;
    line.direction = {delta.x / extent, delta.z / extent};
    line.left = {line.direction.z, -line.direction.x};
    line.shift = displacement(setting, line.left);
    line.distance = dot(line.shift, line.left);
    return finite(line.shift) && std::isfinite(line.distance);
}

// A transverse intersection keeps its branch under displacement. At an
// original tangency the two new intersections can both be continuations.
bool sameBranch(double before, double after) {
    return std::abs(before) <= kCompareTolerance || std::abs(after) <= kCompareTolerance ||
           std::signbit(before) == std::signbit(after);
}

std::vector<Point> lineCircle(Point vertex, const Carrier &line, const ProfilePart &arc,
                              const ProfilePart &shifted) {
    const Point c = center(shifted);
    const double signedDistance = dot(difference(c, vertex), line.left) - line.distance;
    const double d = std::abs(signedDistance);
    if (d > shifted.radius + kStorageTolerance)
        return {};
    const Point foot = along(c, line.left, -signedDistance);
    const double h = std::sqrt(std::max(0.0, shifted.radius - d) * (shifted.radius + d));
    const double oldSide = dot(difference(vertex, center(arc)), line.direction);
    std::vector<Point> candidates;
    for (const double t : {-h, h}) {
        const Point candidate = along(foot, line.direction, t);
        if (finite(candidate) && sameBranch(oldSide, t) &&
            (candidates.empty() || !nearlyEqual(candidates.front(), candidate)))
            candidates.push_back(candidate);
    }
    return candidates;
}

std::vector<Point> circles(Point vertex, const ProfilePart &a, const ProfilePart &b,
                           const ProfilePart &sa, const ProfilePart &sb) {
    const Point ca = center(sa), cb = center(sb);
    const Point delta = difference(cb, ca);
    const double d = length(delta);
    if (d <= kStorageTolerance) {
        if (!nearlyEqual(sa.radius, sb.radius) || !nearlyEqual(center(a), center(b)))
            return {};
        const Point radial = difference(vertex, center(a));
        const double norm = length(radial);
        if (norm <= kStorageTolerance)
            return {};
        return {along(ca, radial, sa.radius / norm)};
    }
    if (d > sa.radius + sb.radius + kStorageTolerance ||
        d < std::abs(sa.radius - sb.radius) - kStorageTolerance)
        return {};
    const Point axis{delta.x / d, delta.z / d}, perpendicular{axis.z, -axis.x};
    const double mid = 0.5 * (d + (sa.radius - sb.radius) * (sa.radius + sb.radius) / d);
    const Point foot = along(ca, axis, mid);
    const double h =
        std::sqrt(std::max(0.0, sa.radius - std::abs(mid)) * (sa.radius + std::abs(mid)));
    const Point oldAxis = difference(center(b), center(a));
    const double oldDistance = length(oldAxis);
    const double before = oldDistance > kStorageTolerance
                              ? cross(oldAxis, difference(vertex, center(a))) / oldDistance
                              : 0;
    std::vector<Point> candidates;
    for (const double t : {-h, h}) {
        const Point candidate = along(foot, perpendicular, t);
        if (finite(candidate) && sameBranch(before, t) &&
            (candidates.empty() || !nearlyEqual(candidates.front(), candidate)))
            candidates.push_back(candidate);
    }
    return candidates;
}

double signedAngle(Point from, Point to) {
    return std::atan2(cross(from, to), dot(from, to));
}

// Unwrap relative to the original endpoints. A short arc trimmed past its
// opposite endpoint cannot reappear as a nearly complete revolution.
double adjustedSweep(const ProfilePart &p, const ProfilePart &shifted, Point start, Point end) {
    const Point ca = center(p), cb = center(shifted);
    const Point a = difference(p.start, ca), b = difference(p.end, ca);
    const double sign = p.arc.direction == ArcDirection::Clockwise ? -1 : 1;
    double original = sign * signedAngle(a, b);
    if (original < 0)
        original += 2 * pi;
    if (nearlyEqual(p.start, p.end) && p.arc.b2.value >= 360) {
        return nearlyEqual(start, end) ? 2 * pi : 0;
    }
    return original +
           sign * (signedAngle(b, difference(end, cb)) - signedAngle(a, difference(start, cb)));
}

bool ordered(const ProfilePart &p, const ProfilePart &shifted, Point start, Point end) {
    if (!finite(start) || !finite(end))
        return false;
    if (p.kind == ElementKind::Arc) {
        const double sweep = adjustedSweep(p, shifted, start, end);
        return sweep > 0 && sweep <= 2 * pi && sweep * shifted.radius > kStorageTolerance;
    }
    const Point delta = difference(end, start);
    const double extent = length(delta);
    return std::isfinite(extent) && extent > kStorageTolerance &&
           dot(difference(p.end, p.start), {delta.x / extent, delta.z / extent}) > 0;
}
}  // namespace

std::optional<Point> toolTipFromCenter(Point center, double noseRadius, int orientation) {
    constexpr std::array<Point, 8> directions = {Point{1, 1},  Point{1, -1}, Point{-1, -1},
                                                 Point{-1, 1}, Point{0, 1},  Point{1, 0},
                                                 Point{0, -1}, Point{-1, 0}};
    if (orientation < 1 || orientation > 8 || !finite(center) || !std::isfinite(noseRadius) ||
        noseRadius < 0)
        return std::nullopt;
    const auto tip =
        along(center, directions.at(static_cast<std::size_t>(orientation - 1)), noseRadius);
    return finite(tip) ? std::optional<Point>(tip) : std::nullopt;
}

bool offsetProfile(const std::vector<ProfilePart> &input, const std::vector<Allowance> &bySource,
                   std::vector<ProfilePart> &output, std::size_t &failedSource) {
    AllowanceChoice pending;
    return offsetProfile(input, bySource, output, failedSource, {}, pending);
}

bool offsetProfile(const std::vector<ProfilePart> &input, const std::vector<Allowance> &bySource,
                   std::vector<ProfilePart> &output, std::size_t &failedSource,
                   const std::vector<int> &choices, AllowanceChoice &pending) {
    pending = {};
    auto fail = [&](std::size_t source) {
        failedSource = source;
        output.clear();
        return false;
    };
    bool displaced = false;
    for (const auto &part : input) {
        if (bySource.empty())
            break;
        if (part.source >= bySource.size())
            return fail(part.source);
        const auto &setting = bySource.at(part.source);
        if (!valid(setting))
            return fail(part.source);
        if (part.kind != ElementKind::Point || input.size() == 1)
            displaced |= setting.x != 0 || setting.z != 0;
    }
    if (!displaced) {
        output = input;
        return true;
    }

    const std::size_t first = input.front().kind == ElementKind::Point ? 1 : 0;
    if (first == input.size())
        return fail(input.front().source);
    std::vector<ProfilePart> result(input);
    const std::size_t count = result.size() - first;
    std::vector<Carrier> lines(count);
    std::vector<std::vector<Point>> boundaries(count + 1);
    for (std::size_t i = 0; i < count; ++i) {
        const auto &p = input.at(first + i);
        auto &q = result.at(first + i);
        auto &line = lines.at(i);
        if (!finite(p.start) || !finite(p.end) ||
            (first + i > 0 && !nearlyEqual(input.at(first + i - 1).end, p.start)) ||
            !makeCarrier(p, bySource.at(p.source), q, line))
            return fail(p.source);

        auto freeBoundary = [&](Point vertex) {
            if (p.kind == ElementKind::Line)
                return std::vector<Point>{freeEnd(vertex, line)};
            // The vertical line Z=Zendpoint is unlimited along X.
            const Carrier vertical{{1, 0}, {0, -1}, {}, 0};
            return lineCircle(vertex, vertical, p, q);
        };
        if (i == 0)
            boundaries.front() = freeBoundary(p.start);
        else {
            const auto &prev = input.at(first + i - 1);
            const auto &prevShifted = result.at(first + i - 1);
            auto &points = boundaries.at(i);
            if (prev.kind == ElementKind::Arc && p.kind == ElementKind::Arc)
                points = circles(p.start, prev, p, prevShifted, q);
            else if (p.kind == ElementKind::Arc)
                points = lineCircle(p.start, lines.at(i - 1), p, q);
            else if (prev.kind == ElementKind::Arc)
                points = lineCircle(p.start, line, prev, prevShifted);
            else {
                Point intersection;
                if (joint(p.start, lines.at(i - 1), line, intersection))
                    points.push_back(intersection);
            }
        }
        if (boundaries.at(i).empty())
            return fail(p.source);
        if (i + 1 == count)
            boundaries.back() = freeBoundary(p.end);
    }
    if (boundaries.back().empty())
        return fail(input.back().source);

    // Backwards filtering guarantees that every offered option has at least
    // one ordered, continuous continuation all the way to the final boundary.
    for (std::size_t i = count; i > 0; --i) {
        const auto &p = input.at(first + i - 1), &q = result.at(first + i - 1);
        auto &starts = boundaries.at(i - 1);
        const auto &ends = boundaries.at(i);
        starts.erase(std::remove_if(starts.begin(), starts.end(),
                                    [&](Point start) {
                                        return std::none_of(
                                            ends.begin(), ends.end(),
                                            [&](Point end) { return ordered(p, q, start, end); });
                                    }),
                     starts.end());
        if (starts.empty())
            return fail(p.source);
    }
    Point last{};
    for (std::size_t i = 0; i <= count; ++i) {
        auto &points = boundaries.at(i);
        if (i > 0) {
            const auto &p = input.at(first + i - 1), &q = result.at(first + i - 1);
            points.erase(std::remove_if(points.begin(), points.end(),
                                        [&](Point end) { return !ordered(p, q, last, end); }),
                         points.end());
        }
        const int selected = i < choices.size() ? choices.at(i) : -1;
        if (points.size() > 1 && selected < 0) {
            pending = {i, points};
            return fail(input.at(first + std::min(i, count - 1)).source);
        }
        if (selected < -1 || (selected >= 0 && static_cast<std::size_t>(selected) >= points.size()))
            return fail(input.at(first + std::min(i, count - 1)).source);
        const auto point = points.at(selected < 0 ? 0 : static_cast<std::size_t>(selected));
        if (i == 0 && first == 1)
            result.front().start = result.front().end = point;
        if (i < count)
            result.at(first + i).start = point;
        if (i > 0) {
            auto &q = result.at(first + i - 1);
            q.end = point;
            if (q.kind == ElementKind::Arc)
                q.arc.b2 = {adjustedSweep(input.at(first + i - 1), q, last, point) * 180 / pi,
                            FieldState::Computed};
        }
        last = point;
    }
    output = std::move(result);
    return true;
}

}  // namespace contour
