#include "arc_solver.h"

#include "arc_geom.h"

#include <cmath>

namespace contour {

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
        result.status = ArcSolveStatus::Solved;
        result.center = center;
        result.end = Point{arc.x.value, arc.z.value};
        result.radius = r1;
        return result;
    }

    // Случай 2: заданы конечная точка и радиус.
    // Геометрия как в arc_geom: 0/1/2 возможных центра.
    if (hasEnd && hasR) {
        const ArcCase c = arcCase(context.start, Point{arc.x.value, arc.z.value},
                                  arc.radius.value);
        if (c == ArcCase::Impossible) {
            result.status = ArcSolveStatus::Contradiction;
            return result;
        }
        if (c == ArcCase::One) {
            const Point center =
                arcCenter(context.start, Point{arc.x.value, arc.z.value},
                          arc.radius.value, true);
            result.status = ArcSolveStatus::Solved;
            result.center = center;
            result.end = Point{arc.x.value, arc.z.value};
            result.radius = arc.radius.value;
            return result;
        }
        // Два центра — нужен выбор стороны.
        result.status = ArcSolveStatus::Multiple;
        return result;
    }

    // Случай 3: задан центр и радиус — конечная точка ещё не определена.
    // Нужен угол раскрытия (b2) или конечная точка. Данных пока мало.
    if (hasCenter && hasR) {
        result.status = ArcSolveStatus::Underdetermined;
        return result;
    }

    // Остальные комбинации — недостаточно данных или поэтапно не реализовано.
    result.status = ArcSolveStatus::Underdetermined;
    return result;
}

}  // namespace contour
