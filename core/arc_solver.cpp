#include "arc_solver.h"

#include "arc_geom.h"

#include <cmath>

namespace contour {

namespace {
constexpr double kPi = 3.14159265358979323846;
}  // namespace

ArcSolveResult solveArc(Arc arc, ArcContext context) {
    ArcSolveResult result;

    const bool hasX = arc.x.hasValue();
    const bool hasZ = arc.z.hasValue();
    const bool hasR = arc.radius.hasValue();
    const bool hasI = arc.i.hasValue();
    const bool hasK = arc.k.hasValue();
    const bool hasEnd = hasX && hasZ;
    const bool hasCenter = hasI && hasK;

    // Случай 1: заданы конечная точка и центр.
    // Радиус = расстояние от центра до конечной точки (и до начальной — совпадает).
    if (hasEnd && hasCenter) {
        const Point center{arc.i.value, arc.k.value};
        const double dx = arc.x.value - center.x;
        const double dz = arc.z.value - center.z;
        const double r1 = std::sqrt(dx * dx + dz * dz);
        const double sx = context.start.x - center.x;
        const double sz = context.start.z - center.z;
        const double r2 = std::sqrt(sx * sx + sz * sz);
        if (!nearlyEqual(r1, r2)) {
            // Начальная и конечная точки на разном расстоянии от центра —
            // одна дуга их обе охватить не может.
            result.status = ArcSolveStatus::Contradiction;
            return result;
        }
        // Если радиус задан, он должен согласовываться с расстоянием центр→точка.
        if (hasR && !nearlyEqual(r1, arc.radius.value)) {
            result.status = ArcSolveStatus::Contradiction;
            return result;
        }
        result.status = ArcSolveStatus::Solved;
        result.center = center;
        result.end = Point{arc.x.value, arc.z.value};
        result.radius = r1;
        return result;
    }

    // Случай 2: заданы конечная точка и радиус.
    // Геометрия как в arc_geom: 0/1/2 возможных центра.
    if (hasEnd && hasR) {
        const Point end{arc.x.value, arc.z.value};

        // Полный круг: конечная точка совпадает с начальной (P2 = P1, №27/29).
        // Требует радиус и центр.
        if (nearlyEqual(end, context.start) && hasCenter) {
            const Point center{arc.i.value, arc.k.value};
            const double dx = context.start.x - center.x;
            const double dz = context.start.z - center.z;
            const double r = std::sqrt(dx * dx + dz * dz);
            if (!nearlyEqual(r, arc.radius.value)) {
                result.status = ArcSolveStatus::Contradiction;
                return result;
            }
            result.status = ArcSolveStatus::Solved;
            result.center = center;
            result.end = context.start;  // конец совпадает с началом
            result.radius = r;
            return result;
        }

        const ArcCase c = arcCase(context.start, end, arc.radius.value);
        if (c == ArcCase::Impossible) {
            result.status = ArcSolveStatus::Contradiction;
            return result;
        }
        if (c == ArcCase::One) {
            const Point center =
                arcCenter(context.start, end, arc.radius.value, true);
            result.status = ArcSolveStatus::Solved;
            result.center = center;
            result.end = end;
            result.radius = arc.radius.value;
            return result;
        }
        // Два центра — нужен выбор стороны.
        result.status = ArcSolveStatus::Multiple;
        return result;
    }

    // Случай 3: задан центр и угол раскрытия b2.
    // Конечная точка = поворот начальной точки вокруг центра на угол b2
    // в направлении обхода. Радиус (если задан) проверяется на согласованность.
    if (hasCenter && arc.b2.hasValue()) {
        const Point center{arc.i.value, arc.k.value};
        const double sx = context.start.x - center.x;
        const double sz = context.start.z - center.z;
        const double r = std::sqrt(sx * sx + sz * sz);

        if (hasR && !nearlyEqual(r, arc.radius.value)) {
            result.status = ArcSolveStatus::Contradiction;
            return result;
        }

        // Направление обхода: по часовой — поворот на −b2.
        double sweep = arc.b2.value;
        const double sign =
            (arc.direction == ArcDirection::Clockwise) ? -1.0 : 1.0;
        sweep *= sign;
        sweep = sweep * kPi / 180.0;  // градусы → радианы

        const double cosT = std::cos(sweep);
        const double sinT = std::sin(sweep);
        const double ex = center.x + sx * cosT - sz * sinT;
        const double ez = center.z + sx * sinT + sz * cosT;

        result.status = ArcSolveStatus::Solved;
        result.center = center;
        result.end = Point{ex, ez};
        result.radius = r;
        return result;
    }

    // Случай 4: задан центр и радиус — конечная точка ещё не определена.
    // Это не обязательно полный круг: может быть дугой с незаданной конечной
    // точкой (доопределяется углом b2, который уже проверен выше).
    if (hasCenter && hasR) {
        result.status = ArcSolveStatus::Underdetermined;
        return result;
    }

    // Остальные комбинации — недостаточно данных или поэтапно не реализовано.
    result.status = ArcSolveStatus::Underdetermined;
    return result;
}

}  // namespace contour
