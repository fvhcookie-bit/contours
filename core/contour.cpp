// Контур на единой модели блока: добавление, изолированное решение и
// доопределение предыдущего блока через пересечение носителей (D-020, D-021),
// каскадное доопределение хвоста цепочки (D-031).
#include "contour.h"

#include "arc_solver.h"
#include "intersection.h"
#include "line_solver.h"
#include "output.h"

#include <cmath>
#include <optional>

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
        Ray,     // луч: origin + s·(sin a, cos a), s ≥ 0
        Line,    // бесконечная прямая: origin + t·(sin a, cos a), t — любой
        Circle,  // окружность: центр origin, радиус value
    };
    Kind kind = Kind::None;
    Point origin{};      // начало луча / точка прямой / центр окружности
    double value = 0.0;  // угол (рад) / радиус окружности
};

// Носитель предыдущего блока. start — его известная начальная точка,
// previousAngle — угол направления элемента перед ним (для a2).
Carrier carrierOfPrevious(const Element &block, Point start, double previousAngle) {
    Carrier carrier;
    if (block.kind == ElementKind::Line) {
        // Правило владельца (D-032): линия с одной координатой, без углов
        // и длины — прямая-носитель. Прямая x = const — вдоль Z;
        // прямая z = const — вдоль X.
        const bool oneCoordinate = block.x.hasValue() != block.z.hasValue();
        const bool noOtherConstraints = !block.line.a2.hasValue() && !block.line.length.hasValue();
        const bool angleMatchesCarrier =
            !block.line.a1.hasValue() ||
            (block.x.hasValue()
                 ? nearlyEqual(std::abs(std::sin(toRadians(block.line.a1.value))), 0.0)
                 : nearlyEqual(std::abs(std::cos(toRadians(block.line.a1.value))), 0.0));
        const bool oneCoordLine = oneCoordinate && noOtherConstraints && angleMatchesCarrier;
        if (oneCoordLine && !block.tangentToPrevious) {
            carrier.kind = Carrier::Kind::Line;
            if (block.x.hasValue()) {
                carrier.origin = Point{block.x.value, 0.0};
                carrier.value = 0.0;  // прямая x = const: направление вдоль Z
            } else {
                carrier.origin = Point{0.0, block.z.value};
                carrier.value = kPi / 2.0;  // прямая z = const: направление вдоль X
            }
            return carrier;
        }
        double angle = 0.0;
        if (!lineAngleOf(block, previousAngle, angle)) {
            // Длина без угла или пустая линия — носителя нет.
            return carrier;
        }
        if (block.x.hasValue() && block.z.hasValue()) {
            // Явный конец P2 + угол: наклон ПРЯМОЙ через конец (D-032) —
            // соединение лежит на этой прямой, t любого знака (§6.4, H2).
            // Направление движения определится фактической хордой после
            // решения (solvedLineAngle по хорде).
            carrier.kind = Carrier::Kind::Line;
            carrier.origin = Point{block.x.value, block.z.value};
            carrier.value = angle;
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
            return carrier;  // без угла прямую не построить
        }
        // Явный конец + угол: наклон прямой через конец (D-032, фикс З2).
        carrier.kind = Carrier::Kind::Line;
        carrier.origin = Point{block.x.value, block.z.value};
        carrier.value = angle;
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
    if (start.x != end.x || start.z != end.z) {
        return std::atan2(end.x - start.x, end.z - start.z);
    }
    double angle = 0.0;
    if (lineAngleOf(block, previousAngle, angle)) {
        return angle;
    }
    return std::atan2(end.x - start.x, end.z - start.z);  // по хорде start → P2
}

// Касательная решённой дуги в конечной точке (рад): радиус центра к P2,
// повёрнутый на 90° по направлению обхода (K1 справочника: касательная
// перпендикулярна радиусу).
double solvedArcAngle(const Element &block, Point center, Point end) {
    const double radial = std::atan2(end.x - center.x, end.z - center.z);
    const double quarter = kPi / 2.0;
    return block.arc.direction == ArcDirection::CounterClockwise ? radial + quarter
                                                                 : radial - quarter;
}

// A10/K1: нормаль к направлению движения указывает от стыка к центру.
Point centerNormal(Point unit, ArcDirection direction) {
    return direction == ArcDirection::Clockwise ? Point{-unit.z, unit.x} : Point{unit.z, -unit.x};
}

std::optional<Point> endDirection(const Element &b, Point start) {
    Point v{b.x.value - start.x, b.z.value - start.z};
    if (b.kind == ElementKind::Point)
        return std::nullopt;
    if (b.kind == ElementKind::Arc) {
        if (!b.arc.i.hasValue() || !b.arc.k.hasValue())
            return std::nullopt;
        v = centerNormal({b.x.value - b.arc.i.value, b.z.value - b.arc.k.value}, b.arc.direction);
    }
    const double length = std::hypot(v.x, v.z);
    if (length <= kStorageTolerance)
        return std::nullopt;
    return Point{v.x / length, v.z / length};
}

bool constrainField(Field &field, double value) {
    if (!std::isfinite(value))
        return false;
    if (field.hasValue())
        return nearlyEqual(field.value, value);
    field = {value, FieldState::Computed};
    return true;
}

// Вдоль касательной допустимо только положительное перемещение.
// Проекция на координату с нулевой компонентой проверяется без деления.
bool projectDistance(double delta, double component, Field &distance) {
    if (distance.hasValue())
        return nearlyEqual(delta, distance.value * component);
    if (std::abs(component) < 1e-12)
        return nearlyEqual(delta, 0.0);
    return constrainField(distance, delta / component);
}

bool constrainJoint(Element &b, Point start, Point unit, double previousAngle) {
    if (b.kind == ElementKind::Line) {
        double angle = 0;
        if (b.line.a1.hasValue() || b.line.a2.hasValue()) {
            if (!lineAngleOf(b, previousAngle, angle) ||
                !nearlyEqual(unit.x * std::cos(angle) - unit.z * std::sin(angle), 0.0))
                return false;
        } else {
            b.line.a1 = {std::atan2(unit.x, unit.z) * 180.0 / kPi, FieldState::Computed};
        }
        Field travel = b.line.length;
        if ((b.x.hasValue() && !projectDistance(b.x.value - start.x, unit.x, travel)) ||
            (b.z.hasValue() && !projectDistance(b.z.value - start.z, unit.z, travel)))
            return false;
        if (!travel.hasValue())
            return true;
        return travel.value > kStorageTolerance &&
               constrainField(b.x, start.x + travel.value * unit.x) &&
               constrainField(b.z, start.z + travel.value * unit.z);
    }
    if (b.kind != ElementKind::Arc)
        return false;
    const Point n = centerNormal(unit, b.arc.direction);
    Field radius = b.radius;
    if ((b.arc.i.hasValue() && !projectDistance(b.arc.i.value - start.x, n.x, radius)) ||
        (b.arc.k.hasValue() && !projectDistance(b.arc.k.value - start.z, n.z, radius)))
        return false;
    if (!radius.hasValue() && b.x.hasValue() && b.z.hasValue()) {
        const double dx = b.x.value - start.x, dz = b.z.value - start.z;
        const double projection = dx * n.x + dz * n.z;
        if (std::hypot(dx, dz) > kStorageTolerance) {
            if (projection <= 0)
                return false;
            radius = {(dx * dx + dz * dz) / (2 * projection), FieldState::Computed};
        }
    }
    if (!radius.hasValue())
        return true;
    b.radius = radius;
    return radius.value > kStorageTolerance &&
           constrainField(b.arc.i, start.x + radius.value * n.x) &&
           constrainField(b.arc.k, start.z + radius.value * n.z);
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

// --- Предикаты блоков: один источник правды (аудит 2026-11-22, раздел 10). ---
// Раньше «линия только с углом» и «длина без угла» были описаны дважды с
// чуть разными условиями — в пополнении хвоста и в доопределении одного
// шага. Теперь условия записаны один раз; различия предикатов — в именах
// и комментариях здесь.

// «Направленная линия без конца»: ровно один угол (a1 или a2; оба сразу
// запрещает D-024) и нет явного конца. Длина допустима — при пополнении
// хвоста такой блок становится его «жёстким» участником (D-031).
bool lineIsDirectedNoEnd(const Element &block) {
    return block.kind == ElementKind::Line && !block.x.hasValue() && !block.z.hasValue() &&
           (block.line.a1.hasValue() != block.line.a2.hasValue());
}

// «Только направление»: направленная линия без конца И без длины —
// «свободный» участник хвоста (+1 свобода) и вторая половина пары
// примера 5 (examples.md).
bool lineIsAngleOnly(const Element &block) {
    return lineIsDirectedNoEnd(block) && !block.line.length.hasValue();
}

// «Длина без угла»: линия задана только длиной — ни угла, ни конца.
// Первая половина пары примера 5: доопределяется углом следующего блока
// (механика SinuTrain).
bool lineIsLengthOnly(const Element &block) {
    return block.kind == ElementKind::Line && block.line.length.hasValue() &&
           !block.line.a1.hasValue() && !block.line.a2.hasValue() && !block.x.hasValue() &&
           !block.z.hasValue();
}

// Ограничение якоря: прямая, на которой лежит точка соединения последнего
// блока хвоста (справочник §6.1 и §6.4 — носители).
struct AnchorPin {
    enum class Kind {
        None,
        Point,  // соединение = заданная точка
        Line,   // соединение на прямой: origin + t·(sin a, cos a)
    };
    Kind kind = Kind::None;
    Point origin{};
    double angle = 0.0;
};

// Якорь нового блока (D-031, D-033):
//  - блок-точка с координатами → ограничение-точка (соединение = точка);
//  - линия «явный конец + направление» → ограничение-ПРЯМАЯ через конец
//    (D-032: наклон mod 180, §6.4 H2/H4) — соединение лежит на этой прямой,
//    длина якоря Computed от соединения до конца;
//  - линия «осевое направление + перпендикулярная координата» → прямая
//    (x = const или z = const);
//  - дуга с центром+радиусом → не поддерживается (позже).
AnchorPin anchorPinOf(const Element &block, double previousAngle) {
    AnchorPin pin;
    // Блок-точка: соединение обязано совпасть с точкой (S7).
    if (block.kind == ElementKind::Point && block.x.hasValue() && block.z.hasValue()) {
        pin.kind = AnchorPin::Kind::Point;
        pin.origin = Point{block.x.value, block.z.value};
        return pin;
    }
    if (block.kind == ElementKind::Line) {
        const bool hasX = block.x.hasValue();
        const bool hasZ = block.z.hasValue();
        double angle = 0.0;
        const bool hasAngle = lineAngleOf(block, previousAngle, angle);
        if (hasX && hasZ) {
            if (!hasAngle) {
                return pin;  // конец без направления — не якорь (носитель не построить)
            }
            // Явный конец + направление — ограничение-ПРЯМАЯ через конец
            // (D-032: наклон mod 180, параметр любого знака). Направленный
            // «обратный луч» из фикса З2 заменён прямой по D-032: владелец
            // вводит отрицательные углы (−A ≡ 180−A, одна и та же прямая).
            pin.kind = AnchorPin::Kind::Line;
            pin.origin = Point{block.x.value, block.z.value};
            pin.angle = angle;
            return pin;
        }
        if ((hasX || hasZ) && hasAngle) {
            // Пин-прямая — только осевое направление (D-031c): угол
            // кратен 90° (движение точно вдоль X или Z). О3 (аудит): неосевой
            // угол — не пин, явный отказ вместо эвристики |sin|>0.5.
            const bool axisAligned = nearlyEqual(std::abs(std::sin(angle)), 1.0) ||
                                     nearlyEqual(std::abs(std::cos(angle)), 1.0);
            if (!axisAligned) {
                return pin;  // неосевое направление — не пин-прямая
            }
            const bool alongX = nearlyEqual(std::abs(std::sin(angle)), 1.0);
            if ((alongX && hasX) || (!alongX && hasZ)) {
                return pin;  // координата вдоль направления — не ограничение
            }
            pin.kind = AnchorPin::Kind::Line;
            if (alongX) {
                // Движение вдоль X: прямая z = const — множество точек
                // (x, z0), вдоль X (angle = 90°).
                pin.origin = Point{0.0, block.z.value};
                pin.angle = kPi / 2.0;
            } else {
                // Движение вдоль Z: прямая x = const — множество точек
                // (x0, z), вдоль Z (angle = 0).
                pin.origin = Point{block.x.value, 0.0};
                pin.angle = 0.0;
            }
            return pin;
        }
        // Явный конец без направления и пин без осевого направления — не якорь.
    }
    return pin;
}

}  // namespace

// --- Диспетчер добавления блока ---

bool Contour::validSolvedJoints() const {
    for (std::size_t i = 1; i < blocks_.size(); ++i) {
        Element b = blocks_.at(i);
        if (!b.tangentToPrevious || states_.at(i).status != SolveStatus::Solved)
            continue;
        auto unit = endDirection(blocks_.at(i - 1), startOf(i - 1));
        if (!unit || !constrainJoint(b, startOf(i), *unit, states_.at(i - 1).angle))
            return false;
    }
    return true;
}

bool Contour::setEnd(Transition end) {
    if ((end.kind != TransitionKind::None && end.kind != TransitionKind::Chamfer &&
         end.kind != TransitionKind::Round) ||
        !std::isfinite(end.size) || end.approach < 0 || end.approach > 3 ||
        (end.kind == TransitionKind::None ? end.size != 0 : end.size <= 0))
        return false;
    Contour trial = *this;
    trial.end_ = end;
    if (!buildProfile(trial))
        return false;
    end_ = end;
    return true;
}

AppendResult Contour::append(const Element &input) {
    const auto t = input.transition;
    if (!hasTransitions_ && end_.kind == TransitionKind::None && t.kind == TransitionKind::None)
        return appendChecked(input);
    if (t.kind != TransitionKind::None &&
        (!std::isfinite(t.size) || t.size <= 0 || t.approach < 0 || t.approach > 3))
        return AppendResult::InvalidTransition;
    // После блока с переходом допустимы отрезок и дуга (D-053); исходящая
    // точка вырождена — стык не построить. Фактическая геометрия стыка
    // проверяется пробной сборкой профиля ниже.
    if (!blocks_.empty() && blocks_.back().transition.kind != TransitionKind::None &&
        input.kind == ElementKind::Point)
        return AppendResult::InvalidTransition;
    Contour trial = *this;
    auto result = trial.appendChecked(input);
    if (result != AppendResult::Ok && result != AppendResult::Ambiguous)
        return result;
    if (!buildProfile(trial))
        return AppendResult::InvalidTransition;
    trial.hasTransitions_ =
        hasTransitions_ || (result == AppendResult::Ok && t.kind != TransitionKind::None);
    *this = std::move(trial);
    return result;
}

AppendResult Contour::appendChecked(const Element &input) {
    if (!states_.empty() && states_.back().status != SolveStatus::Solved) {
        const auto span = tailSpanOf();
        for (std::size_t i = span.start; i < blocks_.size(); ++i) {
            if (!blocks_.at(i).tangentToPrevious)
                continue;
            Contour trial = *this;
            const auto result = trial.appendInput(input);
            if (!trial.validSolvedJoints())
                return AppendResult::Contradiction;
            if (result == AppendResult::Ok || result == AppendResult::Ambiguous)
                *this = std::move(trial);
            return result;
        }
    }
    return appendInput(input);
}

AppendResult Contour::appendInput(const Element &input) {
    if (!input.deltaX.hasValue() && !input.deltaZ.hasValue())
        return appendBlock(input);
    if (blocks_.empty())
        return AppendResult::Empty;
    Element block = input;
    const Element &previous = blocks_.back();
    auto resolveKnown = [](Field &coordinate, Field &increment, const Field &base) {
        if (increment.hasValue() && base.hasValue()) {
            coordinate = {base.value + increment.value, FieldState::Given};
            increment = {};
        }
    };
    resolveKnown(block.x, block.deltaX, previous.x);
    resolveKnown(block.z, block.deltaZ, previous.z);
    const auto result = appendBlock(block);
    if (result == AppendResult::Ok) {
        states_.back().inputDeltaX = input.deltaX;
        states_.back().inputDeltaZ = input.deltaZ;
    }
    return result;
}

AppendResult Contour::appendBlock(const Element &block) {
    // Шаг 0: пустой контур — первый блок обязан быть точкой с координатами.
    if (block.tangentToPrevious && (blocks_.empty() || blocks_.back().kind == ElementKind::Point ||
                                    block.kind == ElementKind::Point))
        return AppendResult::Contradiction;
    if (block.tangentToPrevious && states_.back().status != SolveStatus::Solved)
        return AppendResult::UnresolvedPrevious;
    if (blocks_.empty()) {
        return appendFirstPoint(block);
    }

    const bool relative = block.deltaX.hasValue() || block.deltaZ.hasValue();
    if (!tailChoices_.empty())
        return AppendResult::Ambiguous;
    if (states_.back().status != SolveStatus::Solved) {
        // Пополнение хвоста (D-031): направленная линия без конца ложится
        // в хвост со статусом «мало данных» и неизвестным началом; при
        // неструктурном хвосте — отказ без изменения состояния (З1).
        AppendResult tailFailure = AppendResult::Ok;
        if (appendTailMember(block, tailFailure)) {
            return AppendResult::Ok;
        }
        if (tailFailure != AppendResult::Ok) {
            return tailFailure;
        }
        // Каскад закрытия хвоста (D-031): хвост структурный (2+ участников) —
        // пробуем закрыть его якорем. Хвост из одного блока и особые случаи
        // обслуживает доопределение одного шага ниже.
        if (relative)
            return AppendResult::TailUnresolved;
        const std::optional<AppendResult> closed = tryCloseTailByAnchor(block);
        if (closed.has_value()) {
            return closed.value();
        }
    }

    // Начало нового блока: от решённого предыдущего (шаг 1) или
    // доопределением предыдущего новым (шаг 2).
    Point start;
    if (states_.back().status == SolveStatus::Solved) {
        start = solvedEndOf(blocks_.size() - 1);
    } else {
        AppendResult failure = AppendResult::Ok;
        const std::optional<Point> connection = resolvePreviousByNew(block, failure);
        if (!connection.has_value()) {
            return failure;  // Ambiguous или UnresolvedPrevious — блок не добавлен
        }
        start = connection.value();
    }

    // Шаг 4: изолированное решение нового блока от найденного начала.
    return appendSolvedFrom(start, block);
}

// Шаг 0: первый блок контура — точка с координатами (D-005: начало цепочки
// задаётся отдельно). Точка решена сразу, направления у неё нет.
AppendResult Contour::appendFirstPoint(const Element &block) {
    if (block.kind != ElementKind::Point || !block.x.hasValue() || !block.z.hasValue()) {
        return AppendResult::Empty;
    }
    blocks_.push_back(block);
    BlockState state;
    state.start = Point{block.x.value, block.z.value};
    state.status = SolveStatus::Solved;
    states_.push_back(state);
    return AppendResult::Ok;
}

// Пополнение хвоста (D-031). Пара примера 5 (длина-без-угла + угол-без-длины)
// сюда не попадает: её целиком решает доопределение одного шага
// (resolvePreviousByNew), в хвост угол-без-длины не добавляется.
//
// З1 (аудит 2026-11-22): хвост обязан оставаться структурным. Новый блок
// добавляется только если весь суффикс нерешённых блоков состоит из
// участников хвоста и длины положительны; иначе — отказ TailUnresolved
// (блок не добавляется, состояние контура не меняется).
bool Contour::appendTailMember(const Element &block, AppendResult &failure) {
    const bool example5Pair = lineIsLengthOnly(blocks_.back()) && lineIsAngleOnly(block);
    if (example5Pair) {
        return false;
    }
    // Длина нового жёсткого блока — положительна (Н5-согласованность с
    // tailItemOf; свободный и PinnedEnd длины не имеют).
    if (block.line.length.hasValue() && block.line.length.value <= 0.0) {
        failure = AppendResult::Contradiction;
        return false;
    }
    // Черновой прогон суффикса для угла a2 (нестрогий: не-участники
    // прерывают цепочку — строгая проверка ниже, только для участников).
    const TailSpan span = tailSpanOf();
    double runAngle = span.baseAngle;
    for (std::size_t i = span.start; i < blocks_.size(); ++i) {
        if (!states_.at(i).tailMember) {
            break;  // не-участник (якорь-носитель, дуга) — классифицируем нового без него
        }
        const std::optional<Contour::TailItem> item = tailItemOf(blocks_.at(i), runAngle);
        if (!item.has_value()) {
            break;
        }
        runAngle = item.value().angle;
    }
    const std::optional<Contour::TailItem> newItem = tailItemOf(block, runAngle);
    if (!newItem.has_value() || newItem.value().degenerateCoord) {
        // Не участник: явный конец, дуга, якорь-прямая D-031c
        // (вырожденная координата вдоль движения) — путь якоря/шага 2.
        return false;
    }
    // Строгая структурная проверка суффикса (З1): все блоки хвоста —
    // участники с классифицируемой формой.
    double strictAngle = span.baseAngle;
    for (std::size_t i = span.start; i < blocks_.size(); ++i) {
        if (!states_.at(i).tailMember) {
            failure = AppendResult::TailUnresolved;
            return false;
        }
        const std::optional<Contour::TailItem> item = tailItemOf(blocks_.at(i), strictAngle);
        if (!item.has_value()) {
            failure = AppendResult::TailUnresolved;
            return false;
        }
        strictAngle = item.value().angle;
    }
    blocks_.push_back(block);
    // Начало неизвестно (start = nullopt), угол посчитается при закрытии
    // хвоста; статус — «мало данных».
    states_.push_back(BlockState{});
    states_.back().tailMember = true;
    return true;
}

// Каскад закрытия хвоста якорем (D-031): в хвосте ровно один свободный
// блок; ограничение якоря проталкивается назад через жёсткие блоки и
// пересекается с лучом свободного, затем хвост пересчитывается прямо, а
// якорь решается от конца хвоста обычным порядком.
std::optional<AppendResult> Contour::tryCloseTailByAnchor(const Element &anchor) {
    const TailSpan span = tailSpanOf();
    if (blocks_.size() - span.start < 2) {
        return std::nullopt;  // хвост короче двух блоков — каскад не применим
    }
    const std::optional<std::vector<TailItem>> assembled = assembleTail(span);
    if (!assembled.has_value()) {
        // В хвосте не-участник — хвост неструктурный, каскад не применим
        // (известный дефект З1 аудита: общий путь продолжит работу от
        // заглушки; отказ на этом месте — шаг 3 плана фиксов).
        return std::nullopt;
    }
    auto tail = *assembled;
    std::vector<std::size_t> rigid;
    for (std::size_t i = 0; i < tail.size(); ++i) {
        const Element &source = blocks_.at(span.start + i);
        if (tail.at(i).role == TailRole::Rigid && !source.deltaX.hasValue() &&
            !source.deltaZ.hasValue())
            rigid.push_back(i);
    }
    if (rigid.empty())
        return closeOrientedTail(anchor, span, tail);
    if (!tailChoices_.empty())
        return AppendResult::Ambiguous;
    std::vector<Contour> choices;
    std::vector<Point> ends;
    std::vector<bool> reversed(rigid.size(), false);
    AppendResult failure = AppendResult::UnresolvedPrevious;
    for (;;) {
        for (std::size_t i = 0; i < rigid.size(); ++i) {
            const auto k = rigid.at(i);
            tail.at(k).angle = assembled->at(k).angle + (reversed.at(i) ? kPi : 0.0);
        }
        Contour candidate = *this;
        const auto result = candidate.closeOrientedTail(anchor, span, tail);
        if (result == AppendResult::Ok && !candidate.validSolvedJoints()) {
            failure = AppendResult::Contradiction;
        } else if (result == AppendResult::Ok) {
            ends.push_back(candidate.solvedEndOf(blocks_.size() - 1));
            choices.push_back(std::move(candidate));
        } else {
            failure = result;
            if (result == AppendResult::TailUnresolved)
                return result;
        }
        std::size_t i = 0;
        while (i < reversed.size() && reversed.at(i))
            reversed.at(i++) = false;
        if (i == reversed.size())
            break;
        reversed.at(i) = true;
    }
    if (choices.empty())
        return failure;
    if (choices.size() == 1) {
        *this = std::move(choices.front());
        return AppendResult::Ok;
    }
    for (auto &choice : choices) {
        choice.blocks_.pop_back();
        choice.states_.pop_back();
    }
    states_.back().status = SolveStatus::Multiple;
    states_.back().alternatives = std::move(ends);
    tailChoices_ = std::move(choices);
    return AppendResult::Ambiguous;
}

AppendResult Contour::closeOrientedTail(const Element &anchor, const TailSpan &span,
                                        const std::vector<TailItem> &tail) {

    // Правило закрытия: свободных участников — не более одного и только
    // первым (участник после свободного не разрешается: его ограничение
    // «съедается» свободным). PinnedEnd закрывает свою координату сам.
    std::size_t freeCount = 0;
    bool freeNotFirst = false;
    for (std::size_t i = 0; i < tail.size(); ++i) {
        if (tail.at(i).role == TailRole::Free) {
            ++freeCount;
            freeNotFirst = freeNotFirst || i != 0;
        }
    }
    if (freeCount > 1 || freeNotFirst) {
        return AppendResult::TailUnresolved;
    }
    const bool hasFree = freeCount == 1;

    // Ограничение якоря (в системе последнего блока хвоста).
    const AnchorPin pin = anchorPinOf(anchor, tail.back().angle);
    if (pin.kind == AnchorPin::Kind::None) {
        return AppendResult::TailUnresolved;
    }

    // Обратная прогонка: ограничение-ПРЯМАЯ (origin + угол; наклон mod 180 —
    // H4) протаскивается к началу хвоста. Жёсткий сдвигает на −L·d (H1);
    // PinnedEnd (D-033): конец = пересечение ограничения с прямой-координатой
    // (P3), новое ограничение — прямая наклона блока через этот конец (H2).
    Point pinOrigin = pin.origin;
    double pinAngle = pin.angle;
    const bool pinIsPoint = pin.kind == AnchorPin::Kind::Point;
    std::vector<std::optional<Point>> resolvedEnds(tail.size());
    for (std::size_t k = tail.size(); k-- > (hasFree ? 1u : 0u);) {
        const TailItem &item = tail.at(k);
        if (item.role == TailRole::Free) {
            continue;  // свободный — только первый; соединение после цикла
        }
        if (item.role == TailRole::Rigid) {
            // Сдвиг прямой в начало жёсткого блока: c' = c − L·d.
            pinOrigin = Point{pinOrigin.x - item.length * std::sin(item.angle),
                              pinOrigin.z - item.length * std::cos(item.angle)};
            continue;
        }
        // PinnedEnd: прямая-координата конца (z = const — вдоль X, угол π/2;
        // x = const — вдоль Z, угол 0).
        const double coordAngle = item.coordIsX ? 0.0 : kPi / 2.0;
        const Point coordOrigin =
            item.coordIsX ? Point{item.coordValue, 0.0} : Point{0.0, item.coordValue};
        if (pinIsPoint) {
            // Точка обязана лежать на прямой-координате (H3): отклонение ≈ 0.
            const double dx = pinOrigin.x - coordOrigin.x;
            const double dz = pinOrigin.z - coordOrigin.z;
            const double cross = dx * std::cos(coordAngle) - dz * std::sin(coordAngle);
            if (!nearlyEqual(cross, 0.0)) {
                return AppendResult::UnresolvedPrevious;
            }
            resolvedEnds.at(k) = pinOrigin;
        } else {
            const Point dirA{std::sin(pinAngle), std::cos(pinAngle)};
            const Point dirB{std::sin(coordAngle), std::cos(coordAngle)};
            const double det = dirA.x * dirB.z - dirB.x * dirA.z;
            if (nearlyEqual(det, 0.0)) {
                // Ограничение параллельно прямой-координате — конца нет.
                return AppendResult::UnresolvedPrevious;
            }
            const Point w{coordOrigin.x - pinOrigin.x, coordOrigin.z - pinOrigin.z};
            const double s = (w.x * dirB.z - dirB.x * w.z) / det;
            resolvedEnds.at(k) = Point{pinOrigin.x + s * dirA.x, pinOrigin.z + s * dirA.z};
        }
        pinOrigin = *resolvedEnds.at(k);
        pinAngle = item.angle;
    }

    // Соединение: у свободного первого участника — пересечение его луча с
    // ограничением; без свободного конец первого участника уже найден
    // обратной прогонкой. Начало первого блока хвоста — конец последнего
    // решённого блока (непрерывность D-005): у решённого блока координаты
    // конца всегда заполнены, поэтому начало берётся из геометрии цепочки,
    // а не из «висящего» состояния хвоста.
    const TailItem &firstItem = tail.front();
    const Point freeStart = solvedEndOf(span.start - 1);
    std::optional<Point> connection;
    if (hasFree) {
        if (pinIsPoint) {
            // Ограничение-точка: точка обязана лежать на луче свободного
            // блока — перпендикулярное отклонение ≈ 0, продольная проекция
            // ≥ 0 (справочник §6.4, H3).
            const double dx = pinOrigin.x - freeStart.x;
            const double dz = pinOrigin.z - freeStart.z;
            const double cross = dx * std::cos(firstItem.angle) - dz * std::sin(firstItem.angle);
            const double along = dx * std::sin(firstItem.angle) + dz * std::cos(firstItem.angle);
            if (nearlyEqual(cross, 0.0) && along >= -kCompareTolerance) {
                connection = pinOrigin;
            }
        } else {
            // Ограничение-прямая (пин-прямая): параметр вдоль прямой любого
            // знака, параметр луча — только ≥ 0. Правило Крамера для
            // A + s·uA = B + t·uB (справочник §6.1 P1–P4; смешанные
            // ограничения — §6.4, H2).
            const Point dirA{std::sin(firstItem.angle), std::cos(firstItem.angle)};
            const Point dirB{std::sin(pinAngle), std::cos(pinAngle)};
            const double det = dirA.x * dirB.z - dirB.x * dirA.z;
            if (!nearlyEqual(det, 0.0)) {
                const Point w{pinOrigin.x - freeStart.x, pinOrigin.z - freeStart.z};
                const double s = (w.x * dirB.z - dirB.x * w.z) / det;
                if (s >= -kCompareTolerance) {
                    connection = Point{freeStart.x + s * dirA.x, freeStart.z + s * dirA.z};
                }
            }
        }
        if (!connection.has_value()) {
            // Пересечение пусто, лежит позади луча или луч параллелен
            // ограничению.
            return AppendResult::UnresolvedPrevious;
        }
    } else {
        connection = resolvedEnds.front();
    }
    if (!connection.has_value()) {
        // Без свободного участника конец первого найден обратной прогонкой;
        // страховка для анализатора (F2 — код, а не подавление).
        return AppendResult::UnresolvedPrevious;
    }

    // Снимок хвоста для отката: Н6 (аудит 2026-11-22) — при отказе якоря
    // контракт «отказ = ничего не изменилось», пересчитанный хвост
    // восстанавливается к недоопределённому состоянию.
    const std::vector<Element> tailBlocksBackup(blocks_.begin() + static_cast<long>(span.start),
                                                blocks_.end());
    const std::vector<BlockState> tailStatesBackup(states_.begin() + static_cast<long>(span.start),
                                                   states_.end());

    // Прямой пересчёт хвоста; конец хвоста — начало якоря.
    const Point tailEnd = recalcTail(span, tail, *connection, resolvedEnds);

    // Якорь решается от конца хвоста обычным порядком (шаг 4).
    states_.back().closesTail = true;
    const AppendResult anchorResult = appendSolvedFrom(tailEnd, anchor);
    if (anchorResult == AppendResult::Ok && anchor.kind == ElementKind::Line &&
        states_.back().status == SolveStatus::Solved && !anchor.line.length.hasValue()) {
        // D-031a: длина якоря «явный конец + направление» — расстояние от
        // соединения (конца хвоста) до конца якоря, статус Computed.
        Element &added = blocks_.back();
        added.line.length = Field{std::hypot(added.x.value - tailEnd.x, added.z.value - tailEnd.z),
                                  FieldState::Computed};
    }
    if (anchorResult == AppendResult::Contradiction ||
        anchorResult == AppendResult::UnresolvedPrevious) {
        // Н6: якорь не добавлен — откат хвоста к исходному состоянию.
        for (std::size_t k = 0; k < tailBlocksBackup.size(); ++k) {
            blocks_.at(span.start + k) = tailBlocksBackup.at(k);
            states_.at(span.start + k) = tailStatesBackup.at(k);
        }
    }
    return anchorResult;
}

// Шаг 2: доопределение предыдущего блока новым — пара примера 5
// (длина-без-угла + угол-без-длины, механика SinuTrain: «решается углом
// следующего блока») или пересечение носителей (D-021).
std::optional<Point> Contour::resolvePreviousByNew(const Element &block, AppendResult &failure) {
    Element &previous = blocks_.back();
    // З1 (аудит 2026-11-22, исправлено в шаге 3): у висящего блока хвоста
    // начало неизвестно — доопределение «шагом 2» от фальшивой точки
    // запрещено. Известный старт бывает только у решённого предыдущего
    // (но тогда шаг 2 не вызывается) или у блока после решённого.
    const BlockState &previousState = states_.back();
    if (!previousState.start.has_value()) {
        failure = AppendResult::TailUnresolved;
        return std::nullopt;
    }
    const Point previousStart = previousState.start.value();
    const std::size_t last = blocks_.size() - 1;
    // Угол элемента перед доопределяемым (для a2). У висящего соседа угол
    // неизвестен — такой случай отсечён проверкой старта выше: шаг 2
    // работает только с блоком, у которого известен старт.
    const double previousAngle = last > 0 ? states_.at(last - 1).angle : 0.0;

    if (lineIsLengthOnly(previous) && lineIsAngleOnly(block)) {
        // Пара примера 5: угол нового блока доопределяет предыдущую линию.
        Element solved = previous;
        if (block.line.a1.hasValue()) {
            solved.line.a1 = block.line.a1;
        } else {
            solved.line.a2 = block.line.a2;
        }
        const LineContext context{previousStart, previousAngle};
        const SolveResult result = solveLine(solved, context);
        if (result.status == SolveStatus::Multiple) {
            states_.back().alternatives = result.solutions;
            states_.back().status = SolveStatus::Multiple;
            failure = AppendResult::Ambiguous;
            return std::nullopt;
        }
        if (result.status != SolveStatus::Solved) {
            failure = AppendResult::UnresolvedPrevious;
            return std::nullopt;
        }
        setComputedEnd(solved, result.end);
        const double angle = solvedLineAngle(solved, previousStart, previousAngle, result.end);
        previous = solved;
        states_.back().status = SolveStatus::Solved;
        states_.back().angle = angle;
        states_.back().alternatives.clear();
        return result.end;
    }

    // Шаг 2a: носитель предыдущего блока.
    const Carrier previousCarrier = carrierOfPrevious(previous, previousStart, previousAngle);
    if (previousCarrier.kind == Carrier::Kind::None) {
        failure = AppendResult::UnresolvedPrevious;
        return std::nullopt;
    }
    // Шаг 2b: носитель нового блока (нужен явный конец или дуга-окружность).
    const Carrier nextCarrier = carrierOfNext(block, previousAngle);
    if (nextCarrier.kind == Carrier::Kind::None) {
        failure = AppendResult::UnresolvedPrevious;
        return std::nullopt;
    }
    // Шаг 2c: пересечение носителей (задачи 4–5). Луч × прямая / прямая ×
    // луч (D-032): прямая — бесконечная (§6.4, H2), ограничение параметра
    // ≥ 0 только у луча. Правило Крамера (§6.1, P1–P4).
    const auto isRay = [](Carrier::Kind k) { return k == Carrier::Kind::Ray; };
    const auto isLine = [](Carrier::Kind k) { return k == Carrier::Kind::Line; };
    std::vector<Point> points;
    IntersectStatus status = IntersectStatus::None;
    if (previousCarrier.kind == Carrier::Kind::Ray && nextCarrier.kind == Carrier::Kind::Ray) {
        status = intersectLineLine(previousCarrier.origin, previousCarrier.value,
                                   nextCarrier.origin, nextCarrier.value, points);
    } else if ((isRay(previousCarrier.kind) && isLine(nextCarrier.kind)) ||
               (isLine(previousCarrier.kind) && isRay(nextCarrier.kind))) {
        // Ровно один луч и одна прямая.
        const Carrier &rayC = isRay(previousCarrier.kind) ? previousCarrier : nextCarrier;
        const Carrier &lineC = isRay(previousCarrier.kind) ? nextCarrier : previousCarrier;
        const Point dirRay{std::sin(rayC.value), std::cos(rayC.value)};
        const Point dirLine{std::sin(lineC.value), std::cos(lineC.value)};
        const double det = dirRay.x * dirLine.z - dirLine.x * dirRay.z;
        if (nearlyEqual(det, 0.0)) {
            status = IntersectStatus::Parallel;
        } else {
            // A + s·uA = B + t·uB; A/B — начала луча/прямой.
            const Point w{lineC.origin.x - rayC.origin.x, lineC.origin.z - rayC.origin.z};
            const double sRay = (w.x * dirLine.z - dirLine.x * w.z) / det;
            if (sRay >= -kCompareTolerance) {
                points.push_back(
                    Point{rayC.origin.x + sRay * dirRay.x, rayC.origin.z + sRay * dirRay.z});
                status = IntersectStatus::One;
            } else {
                status = IntersectStatus::None;
            }
        }
    } else if (previousCarrier.kind == Carrier::Kind::Ray &&
               nextCarrier.kind == Carrier::Kind::Circle) {
        status = intersectLineArc(previousCarrier.origin, previousCarrier.value, nextCarrier.origin,
                                  nextCarrier.value, points);
    } else if (previousCarrier.kind == Carrier::Kind::Circle &&
               nextCarrier.kind == Carrier::Kind::Ray) {
        status = intersectArcLine(previousCarrier.origin, previousCarrier.value, nextCarrier.origin,
                                  nextCarrier.value, points);
    } else if ((previousCarrier.kind == Carrier::Kind::Circle &&
                nextCarrier.kind == Carrier::Kind::Line) ||
               (previousCarrier.kind == Carrier::Kind::Line &&
                nextCarrier.kind == Carrier::Kind::Circle)) {
        // Окружность × прямая (D-032): прямая бесконечна — оба корня,
        // параметр любого знака. Подстановка §6.2 (L1–L5) без отсечения.
        const Carrier &circleC =
            previousCarrier.kind == Carrier::Kind::Circle ? previousCarrier : nextCarrier;
        const Carrier &lineC =
            previousCarrier.kind == Carrier::Kind::Circle ? nextCarrier : previousCarrier;
        const Point dir{std::sin(lineC.value), std::cos(lineC.value)};
        const Point offset{lineC.origin.x - circleC.origin.x, lineC.origin.z - circleC.origin.z};
        const double b = offset.x * dir.x + offset.z * dir.z;
        const double c = offset.x * offset.x + offset.z * offset.z - circleC.value * circleC.value;
        const double discriminant = b * b - c;
        const double toleranceSquared = kCompareTolerance * kCompareTolerance;
        if (discriminant < -toleranceSquared) {
            status = IntersectStatus::None;
        } else {
            const double rootDistance = std::sqrt(std::max(discriminant, 0.0));
            const double root1 = -b - rootDistance;
            const double root2 = -b + rootDistance;
            const auto pushRoot = [&](double root) {
                points.push_back(
                    Point{lineC.origin.x + root * dir.x, lineC.origin.z + root * dir.z});
            };
            pushRoot(root1);
            pushRoot(root2);
            if (points.size() == 2 && nearlyEqual(root1, root2)) {
                points.resize(1);
            }
            if (points.empty()) {
                status = IntersectStatus::None;
            } else if (points.size() == 1) {
                status = IntersectStatus::One;
            } else {
                status = IntersectStatus::Two;
            }
        }
    } else if (isLine(previousCarrier.kind) && isLine(nextCarrier.kind)) {
        // Прямая × прямая (D-032): обе бесконечные, параметры любого знака.
        // Одна точка при det ≠ 0; параллельны → Parallel (§6.1, P1–P4).
        const Point dA{std::sin(previousCarrier.value), std::cos(previousCarrier.value)};
        const Point dB{std::sin(nextCarrier.value), std::cos(nextCarrier.value)};
        const double det = dA.x * dB.z - dB.x * dA.z;
        if (nearlyEqual(det, 0.0)) {
            status = IntersectStatus::Parallel;
        } else {
            const Point w{nextCarrier.origin.x - previousCarrier.origin.x,
                          nextCarrier.origin.z - previousCarrier.origin.z};
            const double s = (w.x * dB.z - dB.x * w.z) / det;
            points.push_back(
                Point{previousCarrier.origin.x + s * dA.x, previousCarrier.origin.z + s * dA.z});
            status = IntersectStatus::One;
        }
    } else {
        // Окружность × окружность в этой задаче не реализуется.
        failure = AppendResult::UnresolvedPrevious;
        return std::nullopt;
    }
    // Шаг 2d: исход пересечения.
    if (status == IntersectStatus::One && points.size() == 1) {
        const Point connection = points.front();
        setComputedEnd(previous, connection);
        double angle = 0.0;
        if (previous.kind == ElementKind::Line) {
            angle = solvedLineAngle(previous, previousStart, previousAngle, connection);
            if (!previous.line.length.hasValue()) {
                previous.line.length = Field{
                    std::hypot(connection.x - previousStart.x, connection.z - previousStart.z),
                    FieldState::Computed};
            }
            if (!previous.line.a1.hasValue() && !previous.line.a2.hasValue()) {
                previous.line.a1 = Field{angle * 180.0 / kPi, FieldState::Computed};
            }
        } else {
            angle = solvedArcAngle(previous, previousCarrier.origin, connection);
        }
        states_.back().status = SolveStatus::Solved;
        states_.back().angle = angle;
        return connection;
    }
    if (status == IntersectStatus::Two) {
        states_.back().status = SolveStatus::Multiple;
        states_.back().alternatives = points;  // кандидаты хранятся (этап 1 плана)
        failure = AppendResult::Ambiguous;
        return std::nullopt;
    }
    // None или Parallel — пересечение вне лучей или носители параллельны.
    failure = AppendResult::UnresolvedPrevious;
    return std::nullopt;
}

// Шаг 4 и якорь каскада: изолированное решение нового блока от известной
// начальной точки. Точка с координатами решена сразу; «мало данных»
// допустимо (блок ждёт доопределения). Противоречие — блок не добавляется.
AppendResult Contour::appendSolvedFrom(Point start, const Element &block) {
    Element appended = block;
    if (block.deltaX.hasValue())
        appended.x = {start.x + block.deltaX.value, FieldState::Computed};
    if (block.deltaZ.hasValue())
        appended.z = {start.z + block.deltaZ.value, FieldState::Computed};
    if (appended.tangentToPrevious) {
        const auto direction = endDirection(blocks_.back(), startOf(blocks_.size() - 1));
        if (!direction || !constrainJoint(appended, start, *direction, states_.back().angle))
            return AppendResult::Contradiction;
    }
    SolveStatus status = SolveStatus::Underdetermined;
    double angle = 0.0;
    std::vector<Point> solutions;  // кандидаты Multiple (этап 1 плана 2026-11-22)
    std::vector<Point> centerSolutions;
    if (appended.kind == ElementKind::Point) {
        if (!appended.x.hasValue() || !appended.z.hasValue()) {
            return AppendResult::Empty;
        }
        status = SolveStatus::Solved;
        angle = 0.0;  // точка не задаёт направления
    } else if (appended.kind == ElementKind::Line) {
        // Правила владельца (D-032 уточнение, шаг «ступенчатый вал»): линия
        // с одной координатой, без углов и длины. Никаких Computed-подстановок
        // при вводе; записи — только после принятия блока, и только Given.
        // Углы не пишутся вовсе; направление фиксируется внутренне (для a2).
        const bool oneCoordOnly = appended.x.hasValue() != appended.z.hasValue() &&
                                  !appended.line.a1.hasValue() && !appended.line.a2.hasValue() &&
                                  !appended.line.length.hasValue();
        if (oneCoordOnly && appended.x.hasValue()) {
            // Задан X. Предыдущая координата той же оси — start.x.
            if (nearlyEqual(appended.x.value, start.x)) {
                // Та же координата → прямая-носитель x = const:
                // «мало данных» (конец не вычисляется явно — D-032.2 запрет
                // Computed), пустые поля остаются пустыми до закрытия хвоста.
                BlockState tailState;
                tailState.start = start;
                tailState.status = SolveStatus::Underdetermined;
                appended.line.a1 = Field{0.0, FieldState::Given};
                tailState.angle = toRadians(0.0);  // прямая x = const, вдоль Z
                tailState.tailMember = true;       // носитель — участник хвоста (D-033)
                blocks_.push_back(appended);
                states_.push_back(tailState);
                return AppendResult::Ok;
            }
            // Другая координата → осевое движение: конец вычисляется явно
            // (X задан, Z = старт) → D-032.2: все пустые ячейки Computed.
            appended.z = Field{start.z, FieldState::Given};
            appended.line.a1 = Field{90.0, FieldState::Computed};
            appended.line.length =
                Field{std::abs(appended.x.value - start.x), FieldState::Computed};
            blocks_.push_back(appended);
            BlockState solvedState;
            solvedState.start = start;
            solvedState.status = SolveStatus::Solved;
            solvedState.angle = toRadians(90.0);
            states_.push_back(solvedState);
            return AppendResult::Ok;
        }
        if (oneCoordOnly && appended.z.hasValue()) {
            // Задан Z: зеркально (движение вдоль Z).
            if (nearlyEqual(appended.z.value, start.z)) {
                BlockState tailState;
                tailState.start = start;
                tailState.status = SolveStatus::Underdetermined;
                appended.line.a1 = Field{90.0, FieldState::Given};
                tailState.angle = toRadians(90.0);  // прямая z = const, вдоль X
                tailState.tailMember = true;        // носитель — участник хвоста (D-033)
                blocks_.push_back(appended);
                states_.push_back(tailState);
                return AppendResult::Ok;
            }
            appended.x = Field{start.x, FieldState::Given};
            appended.line.a1 = Field{0.0, FieldState::Computed};
            appended.line.length =
                Field{std::abs(appended.z.value - start.z), FieldState::Computed};
            blocks_.push_back(appended);
            BlockState solvedState;
            solvedState.start = start;
            solvedState.status = SolveStatus::Solved;
            solvedState.angle = toRadians(0.0);
            states_.push_back(solvedState);
            return AppendResult::Ok;
        }

        // previousAngle — направление последнего блока цепочки (для якоря
        // каскада это последний блок пересчитанного хвоста).
        const LineContext context{start, states_.empty() ? 0.0 : states_.back().angle};
        const SolveResult result = solveLine(appended, context);
        status = result.status;
        solutions = result.solutions;
        if (status == SolveStatus::Solved) {
            setComputedEnd(appended, result.end);
            if (!appended.line.a1.hasValue() && !appended.line.a2.hasValue()) {
                appended.line.a1 =
                    Field{solvedLineAngle(appended, start, context.previousAngle, result.end) *
                              180.0 / kPi,
                          FieldState::Computed};
            }
            if (!appended.line.length.hasValue()) {
                const double length =
                    result.computedLength > 0.0
                        ? result.computedLength
                        : std::hypot(result.end.x - start.x, result.end.z - start.z);
                appended.line.length = Field{length, FieldState::Computed};
            }
            // Длина из проекции (запрос владельца: на чертеже известна
            // проекция на ось, не длина) — записывается как Computed.
            if (!appended.line.length.hasValue() && result.computedLength > 0.0) {
                appended.line.length = Field{result.computedLength, FieldState::Computed};
            }
            angle = solvedLineAngle(appended, start, context.previousAngle, result.end);
        }
    } else {
        const ArcContext context{start};
        const SolveResult result = solveArc(appended, context);
        status = result.status;
        solutions = result.solutions;
        centerSolutions = result.centerSolutions;
        if (status == SolveStatus::Multiple && centerSolutions.empty() &&
            !appended.radius.hasValue())
            appended.radius = {result.radius, FieldState::Computed};
        if (status == SolveStatus::Solved) {
            setComputedEnd(appended, result.end);
            if (!appended.arc.i.hasValue()) {
                appended.arc.i = Field{result.center.x, FieldState::Computed};
            }
            if (!appended.arc.k.hasValue()) {
                appended.arc.k = Field{result.center.z, FieldState::Computed};
            }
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
    BlockState state;
    state.start = start;
    state.status = status;
    state.angle = status == SolveStatus::Solved ? angle : 0.0;
    if (status == SolveStatus::Multiple) {
        state.alternatives = solutions;  // кандидаты хранятся (этап 1 плана)
        if (appended.kind == ElementKind::Arc) {
            // Multiple с двумя центрами: точки конца уже заданы и не меняются.
            // Старый API alternatives по-прежнему описывает точки конца.
            state.arcCenterAlternatives = centerSolutions;
        }
    }
    // Участник хвоста (D-031/D-033): «только направление» и носитель
    // (одна координата, вырожденная относительно угла — D-032.1/D-033;
    // статус Underdetermined для такой линии возможен только в
    // согласованном случае). «Длина без угла» (пример 5) — не участник:
    // пару закрывает шаг 2.
    if (appended.kind == ElementKind::Line && status == SolveStatus::Underdetermined) {
        const bool angleOnly =
            !appended.line.length.hasValue() && !appended.x.hasValue() && !appended.z.hasValue();
        const bool nositel =
            !appended.line.length.hasValue() && (appended.x.hasValue() != appended.z.hasValue());
        state.tailMember = !states_.back().closesTail && (angleOnly || nositel);
    }
    states_.push_back(state);
    return AppendResult::Ok;
}

// --- Хвост: границы, сборка, пересчёт ---

Contour::TailSpan Contour::tailSpanOf() const {
    for (std::size_t step = blocks_.size(); step-- > 0;) {
        if (states_.at(step).status == SolveStatus::Solved) {
            return TailSpan{step + 1, states_.at(step).angle};
        }
    }
    return TailSpan{};  // недостижимо: блок 0 — всегда решённая точка (шаг 0)
}

Point Contour::solvedEndOf(std::size_t index) const {
    return Point{blocks_.at(index).x.value, blocks_.at(index).z.value};
}

std::optional<Contour::TailItem> Contour::tailItemOf(const Element &block, double previousAngle) {
    if (block.kind != ElementKind::Line) {
        return std::nullopt;
    }
    double angle = 0.0;
    const bool hasAngle = lineAngleOf(block, previousAngle, angle);
    if (block.deltaX.hasValue() || block.deltaZ.hasValue()) {
        if (!hasAngle || block.x.hasValue() || block.z.hasValue())
            return std::nullopt;
        const double dx = std::sin(angle);
        const double dz = std::cos(angle);
        const bool useX = block.deltaX.hasValue() && !nearlyEqual(dx, 0.0);
        if (!useX && (!block.deltaZ.hasValue() || nearlyEqual(dz, 0.0)))
            return std::nullopt;
        const double travel = useX ? block.deltaX.value / dx : block.deltaZ.value / dz;
        if ((block.deltaX.hasValue() && !nearlyEqual(dx * travel, block.deltaX.value)) ||
            (block.deltaZ.hasValue() && !nearlyEqual(dz * travel, block.deltaZ.value)) ||
            (block.line.length.hasValue() &&
             !nearlyEqual(std::abs(travel), block.line.length.value)))
            return std::nullopt;
        return TailItem{TailRole::Rigid, travel < 0.0 ? angle + kPi : angle, std::abs(travel)};
    }
    if (block.x.hasValue() && block.z.hasValue()) {
        return std::nullopt;  // явный конец — не участник хвоста (якорь или чужой блок)
    }
    if (block.line.length.hasValue()) {
        // «Жёсткий»: направление + длина, без координат.
        if (block.x.hasValue() || block.z.hasValue()) {
            return std::nullopt;
        }
        if (block.line.length.value <= 0.0) {
            return std::nullopt;  // бессмысленная длина — не хвост
        }
        return TailItem{TailRole::Rigid, angle, block.line.length.value};
    }
    if (block.x.hasValue() != block.z.hasValue()) {
        // «Направление + одна координата конца» (D-033): координата закрепляет
        // конец на прямой z = const / x = const — PinnedEnd. Вырожденный
        // случай (координата вдоль движения: X при |sin a| ≈ 0, Z при
        // |cos a| ≈ 0) ничего не закрепляет — свободный участник.
        if (!hasAngle) {
            return std::nullopt;
        }
        if (block.x.hasValue()) {
            if (nearlyEqual(std::abs(std::sin(angle)), 0.0)) {
                return TailItem{TailRole::Free, angle, 0.0, block.x.value, true, true};
            }
            return TailItem{TailRole::PinnedEnd, angle, 0.0, block.x.value, true};
        }
        if (nearlyEqual(std::abs(std::cos(angle)), 0.0)) {
            return TailItem{TailRole::Free, angle, 0.0, block.z.value, false, true};
        }
        return TailItem{TailRole::PinnedEnd, angle, 0.0, block.z.value, false};
    }
    if (hasAngle) {
        return TailItem{TailRole::Free, angle};
    }
    return std::nullopt;
}

std::optional<std::vector<Contour::TailItem>> Contour::assembleTail(const TailSpan &span) const {
    std::vector<TailItem> tail;
    double runAngle = span.baseAngle;
    for (std::size_t i = span.start; i < blocks_.size(); ++i) {
        if (!states_.at(i).tailMember) {
            return std::nullopt;  // не-участник (якорь-носитель, дуга) — хвост неструктурный
        }
        const std::optional<TailItem> item = tailItemOf(blocks_.at(i), runAngle);
        if (!item.has_value()) {
            return std::nullopt;
        }
        runAngle = item.value().angle;
        tail.push_back(item.value());
    }
    return tail;
}

Point Contour::recalcTail(const TailSpan &span, const std::vector<TailItem> &tail, Point connection,
                          const std::vector<std::optional<Point>> &resolvedEnds) {
    // Начало первого блока хвоста — конец последнего решённого блока
    // (solvedEndOf): блок с неизвестным началом появляется только при
    // недоопределённом предыдущем и не может быть первым в хвосте.
    Point blockStart = solvedEndOf(span.start - 1);
    for (std::size_t k = 0; k < tail.size(); ++k) {
        const TailItem &item = tail.at(k);
        Element &tailBlock = blocks_.at(span.start + k);
        Point blockEnd;
        if (item.role == TailRole::Free) {
            // Конец свободного блока — точка соединения; длина вычисляется.
            blockEnd = connection;
            tailBlock.line.length =
                Field{std::hypot(blockEnd.x - blockStart.x, blockEnd.z - blockStart.z),
                      FieldState::Computed};
        } else if (item.role == TailRole::PinnedEnd) {
            // Конец PinnedEnd найден обратной прогонкой (пересечение с
            // прямой-координатой, D-033); длина — гипотенуза хорды (C2/C8),
            // направление движения — хорда (D-032), не введённый наклон.
            blockEnd = *resolvedEnds.at(k);
            tailBlock.line.length =
                Field{std::hypot(blockEnd.x - blockStart.x, blockEnd.z - blockStart.z),
                      FieldState::Computed};
            states_.at(span.start + k).angle =
                std::atan2(blockEnd.x - blockStart.x, blockEnd.z - blockStart.z);
        } else {
            // Жёсткий блок идёт от своего начала на L·d — параметрическая
            // форма прямой (справочник §6.1, P1).
            blockEnd = Point{blockStart.x + item.length * std::sin(item.angle),
                             blockStart.z + item.length * std::cos(item.angle)};
        }
        states_.at(span.start + k).start = blockStart;
        setComputedEnd(tailBlock, blockEnd);
        states_.at(span.start + k).status = SolveStatus::Solved;
        if (item.role != TailRole::PinnedEnd) {
            states_.at(span.start + k).angle = item.angle;
        }
        // D-032.2: закрываемый хвост — все пустые ячейки Computed (начало
        // определено, конец вычислен): угол движения и длина.
        if (!tailBlock.line.a1.hasValue() && !tailBlock.line.a2.hasValue()) {
            tailBlock.line.a1 = Field{item.angle * 180.0 / kPi, FieldState::Computed};
        }
        if (!tailBlock.line.length.hasValue() &&
            !(tailBlock.line.a1.hasValue() && tailBlock.line.a2.hasValue())) {
            tailBlock.line.length =
                Field{std::hypot(blockEnd.x - blockStart.x, blockEnd.z - blockStart.z),
                      FieldState::Computed};
        }
        blockStart = blockEnd;
    }
    return blockStart;  // конец последнего блока хвоста — начало якоря
}

// --- Простой доступ ---

std::size_t Contour::size() const {
    return blocks_.size();
}

double Contour::angleOf(std::size_t index) const {
    if (index >= states_.size() || states_.at(index).status != SolveStatus::Solved) {
        return 0.0;
    }
    return states_.at(index).angle;
}

SolveStatus Contour::statusOf(std::size_t index) const {
    if (index >= states_.size()) {
        return SolveStatus::Underdetermined;
    }
    return states_.at(index).status;
}

Element Contour::block(std::size_t index) const {
    if (index >= blocks_.size()) {
        return Element{};
    }
    return blocks_.at(index);
}

Point Contour::startOf(std::size_t index) const {
    if (index >= states_.size()) {
        return Point{0.0, 0.0};
    }
    // З1 (аудит 2026-11-22): у висящего блока хвоста начало неизвестно
    // (nullopt); до фикса в шаге 3 плана публичный API возвращает заглушку
    // (0,0) — дефектное поведение сохранено и фиксируется зелёным тестом
    // ChamferTailContinuationStubStart.
    return states_.at(index).start.value_or(Point{0.0, 0.0});
}

std::size_t Contour::alternativeCount(std::size_t index) const {
    if (index >= states_.size()) {
        return 0;
    }
    return states_.at(index).alternatives.size();
}

Point Contour::alternative(std::size_t index, Variant which) const {
    if (index >= states_.size()) {
        return Point{0.0, 0.0};
    }
    const auto &alternatives = states_.at(index).alternatives;
    const auto whichIndex = static_cast<std::size_t>(which);
    if (whichIndex >= alternatives.size()) {
        return Point{0.0, 0.0};
    }
    return alternatives.at(whichIndex);
}

bool Contour::resolveAlternative(std::size_t index, Variant which) {
    if (!hasTransitions_ && end_.kind == TransitionKind::None)
        return applyAlternative(index, which);
    Contour trial = *this;
    if (!trial.applyAlternative(index, which) || !buildProfile(trial))
        return false;
    *this = std::move(trial);
    return true;
}

bool Contour::applyAlternative(std::size_t index, Variant which) {
    if (states_.empty() || index != states_.size() - 1) {
        return false;  // доопределяется только последний блок
    }
    auto &st = states_.at(index);
    const auto whichIndex = static_cast<std::size_t>(which);
    if (!tailChoices_.empty()) {
        if (whichIndex >= tailChoices_.size())
            return false;
        Contour selected = std::move(tailChoices_.at(whichIndex));
        *this = std::move(selected);
        return true;
    }
    if (st.status != SolveStatus::Multiple || !st.start.has_value() ||
        !st.arcCenterAlternatives.empty() || whichIndex >= st.alternatives.size()) {
        return false;
    }
    const Point end = st.alternatives.at(whichIndex);
    Element &b = blocks_.at(index);
    setComputedEnd(b, end);
    if (b.kind == ElementKind::Line) {
        if (!b.line.length.hasValue()) {
            b.line.length =
                Field{std::hypot(end.x - st.start->x, end.z - st.start->z), FieldState::Computed};
        }
        if (!b.line.a1.hasValue() && !b.line.a2.hasValue()) {
            b.line.a1 = Field{std::atan2(end.x - st.start->x, end.z - st.start->z) * 180.0 / kPi,
                              FieldState::Computed};
        }
        st.angle = solvedLineAngle(b, *st.start, 0.0, end);
    } else if (b.arc.i.hasValue() && b.arc.k.hasValue()) {
        st.angle = solvedArcAngle(b, Point{b.arc.i.value, b.arc.k.value}, end);
    }
    st.status = SolveStatus::Solved;
    st.alternatives.clear();
    return true;
}

std::size_t Contour::arcCenterAlternativeCount(std::size_t index) const {
    if (index >= states_.size())
        return 0;
    return states_.at(index).arcCenterAlternatives.size();
}

Point Contour::arcCenterAlternative(std::size_t index, Variant which) const {
    if (index >= states_.size())
        return Point{0.0, 0.0};
    const auto &centers = states_.at(index).arcCenterAlternatives;
    const auto whichIndex = static_cast<std::size_t>(which);
    return whichIndex < centers.size() ? centers.at(whichIndex) : Point{0.0, 0.0};
}

bool Contour::resolveArcCenterAlternative(std::size_t index, Variant which) {
    if (!hasTransitions_ && end_.kind == TransitionKind::None)
        return applyArcCenter(index, which);
    Contour trial = *this;
    if (!trial.applyArcCenter(index, which) || !buildProfile(trial))
        return false;
    *this = std::move(trial);
    return true;
}

bool Contour::applyArcCenter(std::size_t index, Variant which) {
    if (states_.empty() || index != states_.size() - 1)
        return false;
    auto &st = states_.at(index);
    const auto whichIndex = static_cast<std::size_t>(which);
    if (st.status != SolveStatus::Multiple || !st.start.has_value() ||
        whichIndex >= st.arcCenterAlternatives.size())
        return false;
    Element &b = blocks_.at(index);
    const Point center = st.arcCenterAlternatives.at(whichIndex);
    // Заданные координаты уже учтены при выборе кандидатов. Заполняем пустые.
    if (!b.arc.i.hasValue())
        b.arc.i = Field{center.x, FieldState::Computed};
    if (!b.arc.k.hasValue())
        b.arc.k = Field{center.z, FieldState::Computed};
    const Point end{b.x.value, b.z.value};
    st.angle = solvedArcAngle(b, center, end);
    st.status = SolveStatus::Solved;
    st.arcCenterAlternatives.clear();
    return true;
}

Element Contour::blockGiven(std::size_t index) const {
    if (index >= size())
        return {};
    Element given = block(index);
    const auto keepGiven = [](Field &field) {
        if (field.state == FieldState::Computed) {
            field = Field{};
        }
    };
    keepGiven(given.x);
    keepGiven(given.z);
    given.deltaX = states_.at(index).inputDeltaX;
    given.deltaZ = states_.at(index).inputDeltaZ;
    if (given.deltaX.hasValue())
        given.x = {};
    if (given.deltaZ.hasValue())
        given.z = {};
    keepGiven(given.radius);
    keepGiven(given.line.length);
    keepGiven(given.line.a1);
    keepGiven(given.line.a2);
    keepGiven(given.arc.i);
    keepGiven(given.arc.k);
    keepGiven(given.arc.b1);
    keepGiven(given.arc.b2);
    return given;
}

int turningPreferred(Point start, double previousAngle, Point first, Point second) {
    // Знак движения по Z последнего решённого блока.
    const double dz = std::cos(previousAngle);
    const bool zDegenerate = nearlyEqual(std::abs(dz), 0.0);
    const auto continuesZ = [&start, dz, zDegenerate](const Point &candidate) {
        return zDegenerate || (candidate.z - start.z) * dz >= 0.0;
    };
    const bool firstContinues = continuesZ(first);
    const bool secondContinues = continuesZ(second);
    if (firstContinues != secondContinues) {
        return firstContinues ? 0 : 1;  // главный критерий: монотонное Z
    }
    if (!firstContinues) {
        return -1;  // главный критерий не выполняется ни для кого
    }
    const bool firstPositive = first.x > 0.0;
    const bool secondPositive = second.x > 0.0;
    if (firstPositive != secondPositive) {
        return firstPositive ? 0 : 1;  // второе условие: X > 0
    }
    return -1;  // варианты равноправны
}

}  // namespace contour
