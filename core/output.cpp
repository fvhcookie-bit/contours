// Форматирование решённой части контура по правилам D-009.
#include "output.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <optional>

#include "intersection.h"

namespace contour {

namespace {

const double kPi = std::acos(-1.0);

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

double arcTravel(Point a, Point b, double sense) {
    const double angle = std::atan2(sense * cross(a, b), a.x * b.x + a.z * b.z);
    return angle < 0 ? angle + 2 * kPi : angle;
}

// Поворот вектора на угол против часовой на чертеже (Z вправо, X вверх,
// U7 справочника §3; положительное направление — от +Z к +X, D-041).
Point rotateCCW(Point p, double alpha) {
    const double c = std::cos(alpha);
    const double s = std::sin(alpha);
    return {p.x * c + p.z * s, p.z * c - p.x * s};
}

// Обход дуги в радианах. Полный круг задаётся совпадением начала и конца при
// b2 ≥ 360° (D-021; образец учёта — roundArcEnd).
double arcSweep(const ProfilePart &part) {
    if (!(part.radius > kStorageTolerance))
        return 0.0;
    const Point center{part.arc.i.value, part.arc.k.value};
    const Point radialStart{part.start.x - center.x, part.start.z - center.z};
    const Point radialEnd{part.end.x - center.x, part.end.z - center.z};
    const double sense = part.arc.direction == ArcDirection::CounterClockwise ? 1.0 : -1.0;
    return nearlyEqual(part.start, part.end) && part.arc.b2.value >= 360
               ? 2 * kPi
               : arcTravel(radialStart, radialEnd, sense);
}

// Касательная дуги в её конце (atEnd) или начале по D-041: радиус, повёрнутый
// на четверть оборота по направлению обхода.
Point arcTangent(const ProfilePart &part, bool atEnd) {
    const double sense = part.arc.direction == ArcDirection::CounterClockwise ? 1.0 : -1.0;
    const Point p = atEnd ? part.end : part.start;
    const Point radial{p.x - part.arc.i.value, p.z - part.arc.k.value};
    return {sense * radial.z / part.radius, -sense * radial.x / part.radius};
}

// Точка на дуге на заданной длине дуги назад от её конца (V1: отсчёт размера
// по дуге, U1–U2; поворот радиуса — U7).
Point arcPointBack(const ProfilePart &part, double distance) {
    const double sense = part.arc.direction == ArcDirection::CounterClockwise ? 1.0 : -1.0;
    const Point center{part.arc.i.value, part.arc.k.value};
    const Point radialEnd{part.end.x - center.x, part.end.z - center.z};
    return offset(center, rotateCCW(radialEnd, -sense * distance / part.radius), 1.0);
}

// Обрезка конца дуги до новой точки с пересчётом остатка обхода в b2
// (D-042: укороченные участки не записываются обратно в исходные блоки).
// false — остаток вырожден: переход съедает весь участок.
bool trimArcEnd(ProfilePart &part, Point newEnd) {
    const double sense = part.arc.direction == ArcDirection::CounterClockwise ? 1.0 : -1.0;
    const Point center{part.arc.i.value, part.arc.k.value};
    const Point radialStart{part.start.x - center.x, part.start.z - center.z};
    const Point radialNew{newEnd.x - center.x, newEnd.z - center.z};
    // Остаток — обход от начала до новой точки конца; для полного круга
    // начало совпадает со старым концом, и остаток корректен здесь же.
    const double remaining = arcTravel(radialStart, radialNew, sense);
    if (remaining <= kStorageTolerance / part.radius)
        return false;
    part.end = newEnd;
    part.arc.b2 = {remaining * 180 / kPi, FieldState::Computed};
    return true;
}

// Обрезка начала дуги: остаток — обход от новой точки до конца дуги.
bool trimArcStart(ProfilePart &part, Point newStart) {
    const double sense = part.arc.direction == ArcDirection::CounterClockwise ? 1.0 : -1.0;
    const Point center{part.arc.i.value, part.arc.k.value};
    const Point radialNew{newStart.x - center.x, newStart.z - center.z};
    const Point radialEnd{part.end.x - center.x, part.end.z - center.z};
    const double remaining = arcTravel(radialNew, radialEnd, sense);
    if (remaining <= kStorageTolerance / part.radius)
        return false;
    part.start = newStart;
    part.arc.b2 = {remaining * 180 / kPi, FieldState::Computed};
    return true;
}

// Сторона стыка: направление движения и доступная длина участка.
struct JointSide {
    Point direction{};  // единичное направление движения
    double length = 0;  // доступная длина до/от вершины
};

// Входящая сторона стыка: начальная точка задаёт направление подходом
// (D-042), отрезок — хордой, дуга — касательной в конце (D-041). Длина
// начальной точки не ограничена: входящая сторона подхода — луч.
JointSide incomingSide(const ProfilePart &part, Transition t, bool initial) {
    JointSide side;
    if (initial) {
        side.direction = directions.at(static_cast<std::size_t>(t.approach));
        side.length = std::numeric_limits<double>::infinity();
        return side;
    }
    if (part.kind == ElementKind::Line) {
        side.length = std::hypot(part.end.x - part.start.x, part.end.z - part.start.z);
        if (side.length > kStorageTolerance)
            side.direction = {(part.end.x - part.start.x) / side.length,
                              (part.end.z - part.start.z) / side.length};
    } else if (part.kind == ElementKind::Arc) {
        side.length = arcSweep(part) * part.radius;  // U2: длина дуги
        if (side.length > kStorageTolerance)
            side.direction = arcTangent(part, true);
    }
    return side;
}

// Исходящая сторона стыка: направление от вершины — хорда отрезка или
// касательная дуги в её начале (D-041).
JointSide outgoingSide(const ProfilePart &part, Point vertex) {
    JointSide side;
    if (part.kind == ElementKind::Line) {
        side.length = std::hypot(part.end.x - vertex.x, part.end.z - vertex.z);
        if (side.length > kStorageTolerance)
            side.direction = {(part.end.x - vertex.x) / side.length,
                              (part.end.z - vertex.z) / side.length};
    } else if (part.kind == ElementKind::Arc) {
        side.length = arcSweep(part) * part.radius;
        if (side.length > kStorageTolerance)
            side.direction = arcTangent(part, false);
    }
    return side;
}

// Фаска (V3/V4). Прямая ±45° к входящему направлению; знак поворота — по
// стороне поворота контура (D-046/D-053), ранее фиксированный +45° по D-042.
// Отступ размера — по пути входящего участка (V1: по дуге для дуги); точка Q —
// пересечение прямой фаски с носителем исходящего участка (V4), для дуги —
// ближайший корень в пределах оставшегося обхода.
bool chamferJoin(ProfilePart &incoming, ProfilePart &outgoing, Point vertex, const JointSide &in,
                 const JointSide &out, double turn, Transition t, ProfilePart &insert) {
    const bool initial = incoming.kind == ElementKind::Point;
    if (!std::isfinite(t.size) || t.size <= 0 || t.size > in.length + kStorageTolerance)
        return false;
    const double sign = turn < 0 ? -1.0 : 1.0;
    const Point w{in.direction.x + sign * in.direction.z, in.direction.z - sign * in.direction.x};

    // Точка P — отступ по пути входящего участка (V1).
    const Point p = incoming.kind == ElementKind::Arc ? arcPointBack(incoming, t.size)
                                                      : offset(vertex, in.direction, -t.size);

    // Точка Q на исходящем участке (V4).
    Point q{};
    if (outgoing.kind == ElementKind::Line) {
        // Правило Крамера (§6.1 P3/P4): P + s·w = B + t·v; параметр вдоль v
        // положителен и не выходит за участок.
        const double det = cross(out.direction, w);
        if (std::abs(det) < 1e-12)
            return false;
        const Point d{vertex.x - p.x, vertex.z - p.z};
        const double forward = cross(w, d) / det;
        if (!std::isfinite(forward) || forward <= 0 || forward > out.length + kStorageTolerance)
            return false;
        q = offset(vertex, out.direction, std::min(forward, out.length));
    } else {
        // Луч фаски против окружности-носителя дуги (§6.2 L1–L5).
        const Point center{outgoing.arc.i.value, outgoing.arc.k.value};
        std::vector<Point> roots;
        intersectLineArc(p, std::atan2(w.x, w.z), center, outgoing.radius, roots);
        const double sense = outgoing.arc.direction == ArcDirection::CounterClockwise ? 1.0 : -1.0;
        const double sweep = arcSweep(outgoing);
        const Point radialStart{outgoing.start.x - center.x, outgoing.start.z - center.z};
        bool found = false;
        for (const Point root : roots) {
            if ((root.x - p.x) * w.x + (root.z - p.z) * w.z <= 0)
                continue;  // вперёд по лучу
            const Point radialRoot{root.x - center.x, root.z - center.z};
            // Корень — в пределах обхода дуги и не съедает её целиком.
            const double advance = arcTravel(radialStart, radialRoot, sense);
            if (advance > sweep + kStorageTolerance / outgoing.radius)
                continue;
            if (sweep - advance <= kStorageTolerance / outgoing.radius)
                continue;
            q = root;
            found = true;
            break;
        }
        if (!found)
            return false;
    }

    // Обрезка участков (D-042: укороченные участки не возвращаются в блоки).
    if (incoming.kind == ElementKind::Arc) {
        if (!trimArcEnd(incoming, p))
            return false;
    } else {
        incoming.end = p;
        if (initial)
            incoming.start = p;
    }
    if (outgoing.kind == ElementKind::Arc) {
        if (!trimArcStart(outgoing, q))
            return false;
    } else {
        outgoing.start = q;
    }
    insert = {ElementKind::Line, p, q, {}, 0, incoming.source};
    return true;
}

// Скругление (V5–V7). Центр — пересечение носителей, смещённых на R в сторону
// поворота: для отрезка — параллельная прямая, для дуги — концентрическая
// окружность радиуса |r − side·sense·R| (V5). Точки касания — основание
// перпендикуляра на отрезке и точка на линии центров дуги (V7); плавное
// продолжение движения по D-041, обход филлет-дуги — в сторону поворота.
// Из двух центров берётся дающий направленную касательность; два различных
// допустимых центра — отказ как неоднозначность (как в roundArcEnd).
bool roundJoin(ProfilePart &incoming, ProfilePart &outgoing, Point vertex, const JointSide &in,
               const JointSide &out, double turn, bool initial, Transition t, ProfilePart &insert) {
    if (!std::isfinite(t.size) || t.size <= 0)
        return false;
    const double radius = t.size;
    const double side = turn > 0 ? 1.0 : -1.0;

    // Носитель центра у стороны стыка (V5).
    struct Carrier {
        bool circle = false;
        Point point{};  // точка на прямой; для окружности — её центр
        Point direction{};
        double radius = 0;  // радиус окружности-носителя (|locus|)
        double locus = 0;   // знаковой r − side·sense·R: задаёт сторону касания (V7)
    };
    const auto carrierOf = [&](const JointSide &joint, const ProfilePart &part, bool isArc,
                               double sense) -> std::optional<Carrier> {
        const Point normal{joint.direction.z, -joint.direction.x};  // влево от движения
        if (!isArc) {
            Carrier carrier;
            carrier.point = offset(vertex, normal, side * radius);
            carrier.direction = joint.direction;
            return carrier;
        }
        const double locus = part.radius - side * sense * radius;
        if (std::abs(locus) <= kStorageTolerance)
            return std::nullopt;  // филлет совпадает с дугой
        Carrier carrier;
        carrier.circle = true;
        carrier.point = {part.arc.i.value, part.arc.k.value};
        carrier.radius = std::abs(locus);
        carrier.locus = locus;
        return carrier;
    };
    const double senseIn = incoming.arc.direction == ArcDirection::CounterClockwise ? 1.0 : -1.0;
    const double senseOut = outgoing.arc.direction == ArcDirection::CounterClockwise ? 1.0 : -1.0;
    const std::optional<Carrier> inCarrier =
        carrierOf(in, incoming, incoming.kind == ElementKind::Arc, senseIn);
    const std::optional<Carrier> outCarrier =
        carrierOf(out, outgoing, outgoing.kind == ElementKind::Arc, senseOut);
    if (!inCarrier || !outCarrier)
        return false;

    // Центр — пересечение носителей (V6).
    std::vector<Point> centers;
    if (!inCarrier->circle && !outCarrier->circle) {
        // Прямая × прямая (§6.1 P3/P4): обе смещённые прямые бесконечны.
        const Point d{outCarrier->point.x - inCarrier->point.x,
                      outCarrier->point.z - inCarrier->point.z};
        const double det = cross(inCarrier->direction, outCarrier->direction);
        if (std::abs(det) < 1e-12)
            return false;
        const double parameter = cross(d, outCarrier->direction) / det;
        centers.push_back(offset(inCarrier->point, inCarrier->direction, parameter));
    } else if (inCarrier->circle && outCarrier->circle) {
        intersectCircleCircle(inCarrier->point, inCarrier->radius, outCarrier->point,
                              outCarrier->radius, centers);
    } else {
        const Carrier &lineCarrier = inCarrier->circle ? *outCarrier : *inCarrier;
        const Carrier &circleCarrier = inCarrier->circle ? *inCarrier : *outCarrier;
        intersectLineCircle(lineCarrier.point,
                            std::atan2(lineCarrier.direction.x, lineCarrier.direction.z),
                            circleCarrier.point, circleCarrier.radius, centers);
    }
    if (centers.empty())
        return false;

    std::optional<ProfilePart> candidate;
    Point tangentIn{};
    Point tangentOut{};
    for (const Point center : centers) {
        // Точки касания (V7): основание перпендикуляра на отрезке, точка на
        // линии центров дуги — с учётом знака locus (внутреннее касание при
        // R > r даёт точку по другую сторону центра дуги).
        Point tIn{};
        Point tOut{};
        if (incoming.kind == ElementKind::Arc) {
            const Point radial{(center.x - inCarrier->point.x) / inCarrier->locus,
                               (center.z - inCarrier->point.z) / inCarrier->locus};
            tIn = offset(inCarrier->point, radial, incoming.radius);
        } else {
            const Point rel{center.x - vertex.x, center.z - vertex.z};
            tIn = offset(vertex, in.direction, rel.x * in.direction.x + rel.z * in.direction.z);
        }
        if (outgoing.kind == ElementKind::Arc) {
            const Point radial{(center.x - outCarrier->point.x) / outCarrier->locus,
                               (center.z - outCarrier->point.z) / outCarrier->locus};
            tOut = offset(outCarrier->point, radial, outgoing.radius);
        } else {
            const Point rel{center.x - vertex.x, center.z - vertex.z};
            tOut = offset(vertex, out.direction, rel.x * out.direction.x + rel.z * out.direction.z);
        }

        // Принадлежность касаний участкам (D-042: P и Q обязаны принадлежать
        // своим участкам; вырожденный остаток — отказ до сборки профиля).
        if (incoming.kind == ElementKind::Arc) {
            const Point centerIn{incoming.arc.i.value, incoming.arc.k.value};
            const double sweep = arcSweep(incoming);
            const double advance =
                arcTravel({incoming.start.x - centerIn.x, incoming.start.z - centerIn.z},
                          {tIn.x - centerIn.x, tIn.z - centerIn.z}, senseIn);
            if (advance <= kStorageTolerance / incoming.radius)
                continue;
            if (sweep - advance <= kStorageTolerance / incoming.radius)
                continue;
        } else {
            const double along =
                (tIn.x - vertex.x) * in.direction.x + (tIn.z - vertex.z) * in.direction.z;
            if (along > -kStorageTolerance)
                continue;  // касание не до вершины
            if (in.length + along <= kStorageTolerance)
                continue;  // съедает участок
        }
        if (outgoing.kind == ElementKind::Arc) {
            const Point centerOut{outgoing.arc.i.value, outgoing.arc.k.value};
            const double sweep = arcSweep(outgoing);
            const double advance =
                arcTravel({tOut.x - centerOut.x, tOut.z - centerOut.z},
                          {outgoing.end.x - centerOut.x, outgoing.end.z - centerOut.z}, senseOut);
            if (sweep - advance <= kStorageTolerance / outgoing.radius)
                continue;
        } else {
            const double along =
                (tOut.x - vertex.x) * out.direction.x + (tOut.z - vertex.z) * out.direction.z;
            if (along < kStorageTolerance)
                continue;  // касание не после вершины
            if (out.length - along <= kStorageTolerance)
                continue;  // съедает участок
        }

        // Дуга филлет-участка от T_in до T_out в сторону поворота; разворот
        // или вырожденная дуга скруглением не являются (как в roundArcEnd).
        const double filletSweep = arcTravel({tIn.x - center.x, tIn.z - center.z},
                                             {tOut.x - center.x, tOut.z - center.z}, side);
        if (filletSweep >= kPi || filletSweep * radius <= kStorageTolerance)
            continue;

        if (candidate && !nearlyEqual(candidate->start, tIn))
            return false;  // два решения
        candidate = ProfilePart{ElementKind::Arc, tIn, tOut, {}, radius, incoming.source};
        candidate->arc.i = {center.x, FieldState::Computed};
        candidate->arc.k = {center.z, FieldState::Computed};
        candidate->arc.direction =
            side > 0 ? ArcDirection::CounterClockwise : ArcDirection::Clockwise;
        candidate->arc.b2 = {filletSweep * 180 / kPi, FieldState::Computed};
        tangentIn = tIn;
        tangentOut = tOut;
    }
    if (!candidate)
        return false;

    // Обрезка участков (D-042: укороченные участки не возвращаются в блоки).
    if (incoming.kind == ElementKind::Arc) {
        if (!trimArcEnd(incoming, tangentIn))
            return false;
    } else {
        incoming.end = tangentIn;
        if (initial)
            incoming.start = tangentIn;
    }
    if (outgoing.kind == ElementKind::Arc) {
        if (!trimArcStart(outgoing, tangentOut))
            return false;
    } else {
        outgoing.start = tangentOut;
    }
    insert = *candidate;
    return true;
}

// Диспетчер стыка (D-053): направления сторон по D-041, затем построение по
// виду перехода. Входящий участок — точка (начало контура), отрезок или дуга;
// исходящий — отрезок или дуга. false — построение невозможно.
bool transitionJoin(ProfilePart &incoming, ProfilePart &outgoing, Transition t,
                    ProfilePart &insert) {
    if (outgoing.kind == ElementKind::Point)
        return false;
    const Point vertex = incoming.end;
    const bool initial = incoming.kind == ElementKind::Point;
    const JointSide in = incomingSide(incoming, t, initial);
    const JointSide out = outgoingSide(outgoing, vertex);
    if (in.length <= kStorageTolerance || out.length <= kStorageTolerance)
        return false;
    const double turn = cross(in.direction, out.direction);
    if (std::abs(turn) < 1e-12)
        return false;  // касательный стык или разворот
    if (t.kind == TransitionKind::Chamfer)
        return chamferJoin(incoming, outgoing, vertex, in, out, turn, t, insert);
    return roundJoin(incoming, outgoing, vertex, in, out, turn, initial, t, insert);
}

// Терминальный переход End на входящем отрезке (D-046): точка P — отступ
// размера по отрезку, точка Q — на луче выхода. Знак 45° у фаски — по стороне
// выхода (D-046); скругление строится касательно к лучу.
bool trimToDirection(ProfilePart &incoming, Point v, Transition t, ProfilePart &insert) {
    const Point b = incoming.end;
    const double before = std::hypot(b.x - incoming.start.x, b.z - incoming.start.z);
    if (incoming.kind != ElementKind::Line || before <= kStorageTolerance)
        return false;
    const Point u{(b.x - incoming.start.x) / before, (b.z - incoming.start.z) / before};
    const double turn = cross(u, v);
    if (std::abs(turn) < 1e-12)
        return false;
    double back = t.size, forward = 0;
    if (t.kind == TransitionKind::Chamfer) {
        // H4/V3: направление прямой ±45 градусов, знак — по стороне выхода.
        const double sign = turn < 0 ? -1.0 : 1.0;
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
        back > before + kStorageTolerance)
        return false;
    const Point p = offset(b, u, -std::min(back, before));
    const Point q = offset(b, v, forward);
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
    return true;
}

// Терминальная фаска после дуги (D-046, D-053): точка P — на дуге на длине
// дуги размера назад от конца (V1), прямая ±45° к касательной в конце — знак
// по стороне выхода (D-046); Q — на луче выхода (§6.1 P3/P4).
bool chamferArcEnd(ProfilePart &part, Point exit, double size, ProfilePart &insert) {
    if (!(part.radius > kStorageTolerance))
        return false;
    const double length = arcSweep(part) * part.radius;  // U2: длина дуги
    if (!std::isfinite(size) || size <= 0 || size > length + kStorageTolerance)
        return false;
    const Point u = arcTangent(part, true);
    const double turn = cross(u, exit);
    if (std::abs(turn) < 1e-12)
        return false;
    const double sign = turn < 0 ? -1.0 : 1.0;
    const Point w{u.x + sign * u.z, u.z - sign * u.x};
    const Point p = arcPointBack(part, size);
    const double det = cross(exit, w);
    if (std::abs(det) < 1e-12)
        return false;
    const Point d{part.end.x - p.x, part.end.z - p.z};
    const double forward = cross(w, d) / det;
    if (!std::isfinite(forward) || forward <= 0)
        return false;
    const Point q = offset(part.end, exit, forward);
    if (!trimArcEnd(part, p))
        return false;
    insert = {ElementKind::Line, p, q, {}, 0, part.source};
    return true;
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
    const Point start{part.start.x - origin.x, part.start.z - origin.z};
    const double sweep = nearlyEqual(part.start, part.end) && part.arc.b2.value >= 360
                             ? 2 * kPi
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
        if (removed > sweep + kStorageTolerance / r || filletSweep >= kPi ||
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
        candidate->arc.b2 = {filletSweep * 180 / kPi, FieldState::Computed};
    }
    if (!candidate)
        return false;
    part.end = candidate->start;
    part.arc.b2 = {remaining * 180 / kPi, FieldState::Computed};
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
            if (!transitionJoin(parts.back(), part, previous, insert))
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
        const bool ok = parts.back().kind == ElementKind::Arc
                            ? (end.kind == TransitionKind::Round
                                   ? roundArcEnd(parts.back(), exit, end.size, insert)
                                   : chamferArcEnd(parts.back(), exit, end.size, insert))
                            : trimToDirection(parts.back(), exit, end, insert);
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
