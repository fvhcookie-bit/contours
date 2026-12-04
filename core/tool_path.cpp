#include "tool_path.h"

#include "allowance.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace contour {
namespace {

constexpr double pi = 3.1415926535897932384626433832795;
constexpr double eps = 1e-8;

Point sub(Point a, Point b) {
    return {a.x - b.x, a.z - b.z};
}
Point add(Point a, Point b) {
    return {a.x + b.x, a.z + b.z};
}
Point mul(Point a, double n) {
    return {a.x * n, a.z * n};
}
double dot(Point a, Point b) {
    return a.x * b.x + a.z * b.z;
}
double cross(Point a, Point b) {
    return a.z * b.x - a.x * b.z;
}
double norm(Point a) {
    return std::hypot(a.x, a.z);
}
bool finite(Point p) {
    return std::isfinite(p.x) && std::isfinite(p.z);
}

Point unit(Point p) {
    const double n = norm(p);
    return n > eps ? mul(p, 1.0 / n) : Point{};
}

// X/Z orientation follows the core's positive-left convention used by allowance.cpp.
Point leftNormal(Point direction) {
    return {direction.z, -direction.x};
}

Point centre(const ProfilePart &part) {
    return {part.arc.i.value, part.arc.k.value};
}

double directionSign(const ProfilePart &part) {
    return part.arc.direction == ArcDirection::CounterClockwise ? 1.0 : -1.0;
}

double sweep(const ProfilePart &part) {
    if (part.arc.b2.hasValue() && std::isfinite(part.arc.b2.value) && part.arc.b2.value > 0)
        return part.arc.b2.value * pi / 180.0;
    const Point c = centre(part);
    const Point a = sub(part.start, c), b = sub(part.end, c);
    double angle = directionSign(part) * std::atan2(cross(a, b), dot(a, b));
    if (angle < 0)
        angle += 2 * pi;
    return angle;
}

bool onArc(const ProfilePart &part, Point p) {
    const Point c = centre(part);
    const Point a = sub(part.start, c), b = sub(p, c);
    const double total = sweep(part);
    if (!std::isfinite(total) || total <= eps || total > 2 * pi + eps)
        return false;
    double travelled = directionSign(part) * std::atan2(cross(a, b), dot(a, b));
    if (travelled < 0)
        travelled += 2 * pi;
    return travelled <= total + 1e-7;
}

bool onLineForward(const ProfilePart &part, Point p) {
    const Point d = unit(sub(part.end, part.start));
    return norm(d) > 0 && dot(sub(p, part.start), d) >= -1e-7;
}

bool lineLine(const ProfilePart &a, const ProfilePart &b, Point &result) {
    const Point da = sub(a.end, a.start), db = sub(b.end, b.start);
    const double determinant = cross(da, db);
    if (std::abs(determinant) <= eps)
        return false;  // Parallel carriers are deliberately left ambiguous.
    const double t = cross(sub(b.start, a.start), db) / determinant;
    result = add(a.start, mul(da, t));
    return finite(result) && onLineForward(a, result) && onLineForward(b, result);
}

bool lineCircle(const ProfilePart &line, const ProfilePart &arc, Point &result) {
    const Point c = centre(arc), d = sub(line.end, line.start);
    const double length = norm(d);
    if (length <= eps || !std::isfinite(arc.radius) || arc.radius <= eps)
        return false;
    const Point u = mul(d, 1.0 / length), q = sub(c, line.start);
    const double along = dot(q, u);
    const double height2 = arc.radius * arc.radius - dot(q, q) + along * along;
    if (height2 < -eps)
        return false;
    const double height = std::sqrt(std::max(0.0, height2));
    const Point normal = leftNormal(u);
    const std::array<Point, 2> candidates = {
        add(line.start, add(mul(u, along), mul(normal, height))),
        add(line.start, add(mul(u, along), mul(normal, -height)))};
    bool found = false;
    double best = std::numeric_limits<double>::infinity();
    for (const Point candidate : candidates) {
        if (onLineForward(line, candidate) && onArc(arc, candidate)) {
            const double distance = norm(sub(candidate, line.start));
            if (distance < best) {
                result = candidate;
                best = distance;
                found = true;
            }
        }
    }
    return found;
}

bool circleCircle(const ProfilePart &a, const ProfilePart &b, Point &result) {
    const Point ca = centre(a), cb = centre(b), delta = sub(cb, ca);
    const double distance = norm(delta);
    if (distance <= eps || distance > a.radius + b.radius + eps ||
        distance < std::abs(a.radius - b.radius) - eps)
        return false;
    const Point axis = mul(delta, 1.0 / distance);
    const double along =
        (a.radius * a.radius - b.radius * b.radius + distance * distance) / (2 * distance);
    const double height2 = a.radius * a.radius - along * along;
    if (height2 < -eps)
        return false;
    const Point foot = add(ca, mul(axis, along));
    const Point normal = leftNormal(axis);
    const std::array<Point, 2> candidates = {
        add(foot, mul(normal, std::sqrt(std::max(0.0, height2)))),
        add(foot, mul(normal, -std::sqrt(std::max(0.0, height2))))};
    bool found = false;
    double best = std::numeric_limits<double>::infinity();
    for (const Point candidate : candidates) {
        if (onArc(a, candidate) && onArc(b, candidate)) {
            const double distanceFromVertex = norm(sub(candidate, a.end));
            if (distanceFromVertex < best) {
                result = candidate;
                best = distanceFromVertex;
                found = true;
            }
        }
    }
    return found;
}

ProfilePart shiftedPart(const ProfilePart &source, double radius, bool left) {
    ProfilePart result = source;
    if (source.kind == ElementKind::Line) {
        const Point direction = unit(sub(source.end, source.start));
        const Point offset = mul(leftNormal(direction), left ? radius : -radius);
        result.start = add(source.start, offset);
        result.end = add(source.end, offset);
    } else if (source.kind == ElementKind::Arc) {
        const double signedRadius =
            left ? -radius * directionSign(source) : radius * directionSign(source);
        result.radius = source.radius + signedRadius;
        const Point c = centre(source);
        result.start = add(c, mul(unit(sub(source.start, c)), result.radius));
        result.end = add(c, mul(unit(sub(source.end, c)), result.radius));
    }
    return result;
}

bool validPart(const ProfilePart &part) {
    if (!finite(part.start) || !finite(part.end))
        return false;
    if (part.kind == ElementKind::Line)
        return norm(sub(part.end, part.start)) > eps;
    if (part.kind != ElementKind::Arc || !std::isfinite(part.radius) || part.radius <= eps ||
        !finite(centre(part)))
        return false;
    return sweep(part) > eps && sweep(part) <= 2 * pi + eps;
}

ProfilePart roundJoin(Point vertex, Point start, Point end, double radius,
                      const ProfilePart &incoming) {
    ProfilePart join{};
    join.kind = ElementKind::Arc;
    join.start = start;
    join.end = end;
    join.radius = radius;
    join.source = incoming.source;
    join.arc.i = {vertex.x, FieldState::Computed};
    join.arc.k = {vertex.z, FieldState::Computed};
    join.arc.direction = cross(sub(start, vertex), sub(end, vertex)) >= 0
                             ? ArcDirection::CounterClockwise
                             : ArcDirection::Clockwise;
    const double angle = std::abs(std::atan2(cross(sub(start, vertex), sub(end, vertex)),
                                             dot(sub(start, vertex), sub(end, vertex))));
    join.arc.b2 = {angle * 180.0 / pi, FieldState::Computed};
    return join;
}

bool translate(ProfilePart &part, double radius, int tip) {
    auto move = [&](Point p) -> std::optional<Point> { return toolTipFromCenter(p, radius, tip); };
    const auto start = move(part.start), end = move(part.end);
    if (!start || !end)
        return false;
    part.start = *start;
    part.end = *end;
    if (part.kind == ElementKind::Arc) {
        const auto c = move(centre(part));
        if (!c)
            return false;
        part.arc.i.value = c->x;
        part.arc.k.value = c->z;
    }
    return true;
}

}  // namespace

bool toolPath(const std::vector<ProfilePart> &stock, double radius, bool left, int tip,
              std::vector<ProfilePart> &out, std::size_t &failedSource) {
    out.clear();
    failedSource = 0;
    if (!std::isfinite(radius) || radius < 0 || tip < 1 || tip > 8)
        return false;
    if (stock.empty())
        return true;
    const std::size_t first = stock.front().kind == ElementKind::Point ? 1 : 0;
    if (first && (!finite(stock.front().end) || (stock.size() == 1 && radius > 0))) {
        failedSource = stock.front().source;
        return false;
    }
    std::vector<ProfilePart> shifted;
    shifted.reserve(stock.size() - first);
    for (std::size_t i = first; i < stock.size(); ++i) {
        const auto &part = stock.at(i);
        if (!validPart(part)) {
            failedSource = part.source;
            return false;
        }
        shifted.push_back(shiftedPart(part, radius, left));
        if (!validPart(shifted.back())) {
            failedSource = part.source;
            return false;
        }
    }
    for (std::size_t i = 1; i < stock.size(); ++i) {
        if (!nearlyEqual(stock.at(i - 1).end, stock.at(i).start)) {
            failedSource = stock.at(i).source;
            return false;
        }
    }

    if (radius == 0) {
        out = stock;
        return true;
    }
    std::vector<ProfilePart> result;
    result.reserve(stock.size() * 2);
    for (std::size_t i = 0; i < shifted.size(); ++i) {
        ProfilePart current = shifted.at(i);
        if (i > 0) {
            Point join{};
            bool intersected = false;
            const auto &previous = result.back();
            bool outside = false;
            if (nearlyEqual(previous.end, current.start)) {
                join = previous.end;
                intersected = true;
            } else if (previous.kind == ElementKind::Line && current.kind == ElementKind::Line) {
                const Point a = sub(previous.end, previous.start),
                            b = sub(current.end, current.start);
                outside = cross(a, b) * (left ? 1 : -1) < 0;
                intersected = !outside && lineLine(previous, current, join) &&
                              dot(sub(join, previous.start), a) > 0 &&
                              dot(sub(current.end, join), b) > 0;
            } else if (previous.kind == ElementKind::Line)
                intersected = lineCircle(previous, current, join);
            else if (current.kind == ElementKind::Line)
                intersected = lineCircle(current, previous, join);
            else
                intersected = circleCircle(previous, current, join);
            if (intersected) {
                result.back().end = join;
                current.start = join;
            } else if (outside) {
                const Point vertex = stock.at(first + i).start;
                result.push_back(roundJoin(vertex, result.back().end, current.start, radius,
                                           stock.at(first + i - 1)));
            } else {
                failedSource = stock.at(first + i).source;
                out.clear();
                return false;
            }
        }
        result.push_back(current);
    }
    for (auto &part : result) {
        if (!translate(part, radius, tip)) {
            failedSource = part.source;
            out.clear();
            return false;
        }
    }
    if (first) {
        auto origin = stock.front();
        origin.start = origin.end = result.front().start;
        result.insert(result.begin(), origin);
    }
    out = std::move(result);
    return true;
}

}  // namespace contour
