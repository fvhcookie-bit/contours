// Контур на единой модели блока: добавление, изолированное решение и
// доопределение предыдущего блока через пересечение носителей (D-020, D-021).
#include "contour.h"

#include "arc_solver.h"
#include "intersection.h"
#include "line_solver.h"

#include <cmath>

namespace contour {

namespace {

constexpr double kPi = 3.14159265358979323846;

double toRadians(double degrees) {
    return degrees * kPi / 180.0;
}

// Угол направления линии блока (рад): a1 от оси Z, либо a2 от направления
// предыдущего элемента (D-021, D-023). Возвращает false, если угла нет
// или заданы оба сразу (D-024 запрещает одновременный ввод).
bool lineAngleOf(const Element &block, double previousAngle, double &out) {
    const bool hasA1 = block.line.a1.hasValue();
    const bool hasA2 = block.line.a2.hasValue();
    if (hasA1 && hasA2) {
        return false;
    }
    if (hasA1) {
        out = toRadians(block.line.a1.value);
        return true;
    }
    if (hasA2) {
        out = previousAngle + toRadians(block.line.a2.value);
        return true;
    }
    return false;
}

// Носитель блока — геометрическое место его возможной конечной точки P2
// (D-021, уточнение плана 2026-11-20): луч или окружность.
struct Carrier {
    enum class Kind {
        None,
        Ray,
        Circle,
    };
    Kind kind = Kind::None;
    Point origin{};      // начало луча / центр окружности
    double value = 0.0;  // угол луча (рад) / радиус окружности
};

// Носитель предыдущего блока. start — его известная начальная точка,
// previousAngle — угол направления элемента перед ним (для a2).
Carrier carrierOfPrevious(const Element &block, Point start, double previousAngle) {
    Carrier carrier;
    if (block.kind == ElementKind::Line) {
        double angle = 0.0;
        if (!lineAngleOf(block, previousAngle, angle)) {
            // Длина без угла или пустая линия — носителя нет.
            return carrier;
        }
        if (block.x.hasValue() && block.z.hasValue()) {
            // Явный конец P2: якорь носителя — сам P2, луч в обратную сторону
            // (уточнение плана 2026-11-20: якорь следующего блока — его явный конец).
            carrier.kind = Carrier::Kind::Ray;
            carrier.origin = Point{block.x.value, block.z.value};
            carrier.value = snappedAngle(angle + kPi);
        } else {
            // Линия-луч из начальной точки под углом (с длиной или без).
            carrier.kind = Carrier::Kind::Ray;
            carrier.origin = start;
            carrier.value = angle;
        }
        return carrier;
    }
    if (block.kind == ElementKind::Arc && block.arc.i.hasValue() && block.arc.k.hasValue() &&
        block.radius.hasValue()) {
        carrier.kind = Carrier::Kind::Circle;
        carrier.origin = Point{block.arc.i.value, block.arc.k.value};
        carrier.value = block.radius.value;
    }
    return carrier;
}

// Носитель нового блока при доопределении предыдущего: только явный конец P2
// (обратный луч) или дуга с центром и радиусом (окружность).
Carrier carrierOfNext(const Element &block, double previousAngle) {
    Carrier carrier;
    if (block.kind == ElementKind::Line && block.x.hasValue() && block.z.hasValue()) {
        double angle = 0.0;
        if (!lineAngleOf(block, previousAngle, angle)) {
            return carrier;  // без направления обратный луч не построить
        }
        carrier.kind = Carrier::Kind::Ray;
        carrier.origin = Point{block.x.value, block.z.value};
        carrier.value = snappedAngle(angle + kPi);
    } else if (block.kind == ElementKind::Arc && block.arc.i.hasValue() && block.arc.k.hasValue() &&
               block.radius.hasValue()) {
        carrier.kind = Carrier::Kind::Circle;
        carrier.origin = Point{block.arc.i.value, block.arc.k.value};
        carrier.value = block.radius.value;
    }
    return carrier;
}

// Направление решённой линии в её конечной точке (рад).
double solvedLineAngle(const Element &block, Point start, double previousAngle, Point end) {
    double angle = 0.0;
    if (lineAngleOf(block, previousAngle, angle)) {
        return angle;
    }
    return snappedAngle(std::atan2(end.x - start.x, end.z - start.z));  // по хорде start → P2
}

// Касательная решённой дуги в конечной точке (рад): радиус центра к P2,
// повёрнутый на 90° по направлению обхода (K1 справочника: касательная
// перпендикулярна радиусу).
double solvedArcAngle(const Element &block, Point center, Point end) {
    const double radial = snappedAngle(std::atan2(end.x - center.x, end.z - center.z));
    const double quarter = kPi / 2.0;
    return block.arc.direction == ArcDirection::CounterClockwise ? radial + quarter
                                                                 : radial - quarter;
}

// Записывает найденную конечную точку в блок: x/z со статусом Computed.
void setComputedEnd(Element &block, Point end) {
    if (!block.x.hasValue()) {
        block.x.value = end.x;
        block.x.state = FieldState::Computed;
    }
    if (!block.z.hasValue()) {
        block.z.value = end.z;
        block.z.state = FieldState::Computed;
    }
}

}  // namespace

AppendResult Contour::append(const Element &block) {
    // Шаг 0: пустой контур — первый блок обязан быть точкой с координатами.
    if (blocks_.empty()) {
        if (block.kind != ElementKind::Point || !block.x.hasValue() || !block.z.hasValue()) {
            return AppendResult::Empty;
        }
        blocks_.push_back(block);
        starts_.push_back(Point{block.x.value, block.z.value});
        statuses_.push_back(SolveStatus::Solved);
        angles_.push_back(0.0);  // у точки направления нет
        return AppendResult::Ok;
    }

    Point start{};
    if (statuses_.back() == SolveStatus::Solved) {
        // Шаг 1: предыдущий решён — начало нового блока есть.
        start = Point{blocks_.back().x.value, blocks_.back().z.value};
    } else {
        // Шаг 2: доопределение предыдущего блока. Все вектора синхронны
        // по длине, поэтому работаем с последним элементом через back().
        Element &previous = blocks_.back();
        const Point previousStart = starts_.back();
        const std::size_t last = blocks_.size() - 1;
        const double previousAngle =
            last > 0 ? angles_.at(last - 1) : 0.0;  // угол элемента перед доопределяемым

        // Ветка примера 5 (examples.md): предыдущая линия задана только длиной,
        // новый блок — только углом. Угол следующего шага доопределяет линию
        // (механика SinuTrain: «решается углом следующего блока»).
        const bool previousIsLengthOnlyLine =
            previous.kind == ElementKind::Line && previous.line.length.hasValue() &&
            !previous.line.a1.hasValue() && !previous.line.a2.hasValue() &&
            !previous.x.hasValue() && !previous.z.hasValue();
        const bool nextIsAngleOnlyLine = block.kind == ElementKind::Line &&
                                         block.line.a1.hasValue() != block.line.a2.hasValue() &&
                                         !block.line.length.hasValue() && !block.x.hasValue() &&
                                         !block.z.hasValue();
        if (previousIsLengthOnlyLine && nextIsAngleOnlyLine) {
            Element solved = previous;
            if (block.line.a1.hasValue()) {
                solved.line.a1 = block.line.a1;
            } else {
                solved.line.a2 = block.line.a2;
            }
            const LineContext context{previousStart, previousAngle};
            const SolveResult result = solveLine(solved, context);
            if (result.status != SolveStatus::Solved) {
                return AppendResult::UnresolvedPrevious;
            }
            setComputedEnd(solved, result.end);
            double angle = 0.0;
            lineAngleOf(solved, previousAngle, angle);
            previous = solved;
            statuses_.back() = SolveStatus::Solved;
            angles_.back() = angle;
            start = result.end;
        } else {
            // Шаг 2a: носитель предыдущего блока.
            const Carrier previousCarrier =
                carrierOfPrevious(previous, previousStart, previousAngle);
            if (previousCarrier.kind == Carrier::Kind::None) {
                return AppendResult::UnresolvedPrevious;
            }
            // Шаг 2b: носитель нового блока (нужен явный конец или дуга-окружность).
            const Carrier nextCarrier = carrierOfNext(block, previousAngle);
            if (nextCarrier.kind == Carrier::Kind::None) {
                return AppendResult::UnresolvedPrevious;
            }
            // Шаг 2c: пересечение носителей (задачи 4–5).
            std::vector<Point> points;
            IntersectStatus status = IntersectStatus::None;
            if (previousCarrier.kind == Carrier::Kind::Ray &&
                nextCarrier.kind == Carrier::Kind::Ray) {
                status = intersectLineLine(previousCarrier.origin, previousCarrier.value,
                                           nextCarrier.origin, nextCarrier.value, points);
            } else if (previousCarrier.kind == Carrier::Kind::Ray &&
                       nextCarrier.kind == Carrier::Kind::Circle) {
                status = intersectLineArc(previousCarrier.origin, previousCarrier.value,
                                          nextCarrier.origin, nextCarrier.value, points);
            } else if (previousCarrier.kind == Carrier::Kind::Circle &&
                       nextCarrier.kind == Carrier::Kind::Ray) {
                status = intersectArcLine(previousCarrier.origin, previousCarrier.value,
                                          nextCarrier.origin, nextCarrier.value, points);
            } else {
                // Окружность × окружность в этой задаче не реализуется.
                return AppendResult::UnresolvedPrevious;
            }
            // Шаг 2d: исход пересечения.
            if (status == IntersectStatus::One && points.size() == 1) {
                const Point connection = points.front();
                setComputedEnd(previous, connection);
                double angle = 0.0;
                if (previous.kind == ElementKind::Line) {
                    angle = solvedLineAngle(previous, previousStart, previousAngle, connection);
                } else {
                    angle = solvedArcAngle(previous, previousCarrier.origin, connection);
                }
                statuses_.back() = SolveStatus::Solved;
                angles_.back() = angle;
                start = connection;
            } else if (status == IntersectStatus::Two) {
                statuses_.back() = SolveStatus::Multiple;
                return AppendResult::Ambiguous;
            } else {
                // None или Parallel — пересечение вне лучей или носители параллельны.
                return AppendResult::UnresolvedPrevious;
            }
        }
    }

    // Шаг 4: изолированное решение нового блока от найденной начальной точки.
    Element appended = block;
    SolveStatus status = SolveStatus::Underdetermined;
    double angle = 0.0;
    if (appended.kind == ElementKind::Point) {
        if (!appended.x.hasValue() || !appended.z.hasValue()) {
            return AppendResult::Empty;
        }
        status = SolveStatus::Solved;
        angle = 0.0;  // точка не задаёт направления
    } else if (appended.kind == ElementKind::Line) {
        const LineContext context{start, angles_.empty() ? 0.0 : angles_.back()};
        const SolveResult result = solveLine(appended, context);
        status = result.status;
        if (status == SolveStatus::Solved) {
            setComputedEnd(appended, result.end);
            angle = solvedLineAngle(appended, start, context.previousAngle, result.end);
        }
    } else {
        const ArcContext context{start};
        const SolveResult result = solveArc(appended, context);
        status = result.status;
        if (status == SolveStatus::Solved) {
            setComputedEnd(appended, result.end);
            if (!appended.radius.hasValue()) {
                appended.radius.value = result.radius;
                appended.radius.state = FieldState::Computed;
            }
            angle = solvedArcAngle(appended, result.center, result.end);
        }
    }
    if (status == SolveStatus::Contradiction) {
        return AppendResult::Contradiction;
    }

    blocks_.push_back(appended);
    starts_.push_back(start);
    statuses_.push_back(status);
    angles_.push_back(status == SolveStatus::Solved ? angle : 0.0);
    return AppendResult::Ok;
}

std::size_t Contour::size() const {
    return blocks_.size();
}

SolveStatus Contour::statusOf(std::size_t index) const {
    if (index >= statuses_.size()) {
        return SolveStatus::Underdetermined;
    }
    return statuses_.at(index);
}

Element Contour::block(std::size_t index) const {
    if (index >= blocks_.size()) {
        return Element{};
    }
    return blocks_.at(index);
}

Point Contour::startOf(std::size_t index) const {
    if (index >= starts_.size()) {
        return Point{0.0, 0.0};
    }
    return starts_.at(index);
}

}  // namespace contour
