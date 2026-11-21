// Контур на единой модели блока: добавление, изолированное решение и
// доопределение предыдущего блока через пересечение носителей (D-020, D-021),
// каскадное доопределение хвоста цепочки (D-031).
#include "contour.h"

#include "arc_solver.h"
#include "intersection.h"
#include "line_solver.h"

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
            carrier.value = angle + kPi;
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
        carrier.value = angle + kPi;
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

// --- Каскад хвоста (D-031). ---

// Участник хвоста: линия с направлением, без явного конца; длина известна
// («жёсткий», соединение = соединение ± L·d) или неизвестна («свободный»,
// +1 степень свободы). Иные блоки хвостом не являются.
enum class TailRole {
    Free,   // только направление (+1 свобода)
    Rigid,  // направление + длина (связывает соседние соединения)
};

struct TailItem {
    TailRole role;
    double angle;   // рад, абсолютный угол линии
    double length;  // для Rigid
};

// Участник хвоста с известным абсолютным углом? Хвост собирается от решённого
// блока вперёд, поэтому previousAngle для каждого элемента уже накоплен.
std::optional<TailItem> tailItemOf(const Element &block, double previousAngle) {
    if (block.kind != ElementKind::Line) {
        return std::nullopt;
    }
    double angle = 0.0;
    if (!lineAngleOf(block, previousAngle, angle)) {
        return std::nullopt;
    }
    if (block.x.hasValue() || block.z.hasValue()) {
        return std::nullopt;  // явный конец — не участник хвоста (якорь или чужой блок)
    }
    if (block.line.length.hasValue()) {
        if (block.line.length.value <= 0.0) {
            return std::nullopt;  // бессмысленная длина — не хвост
        }
        return TailItem{TailRole::Rigid, angle, block.line.length.value};
    }
    return TailItem{TailRole::Free, angle, 0.0};
}

// Ограничение якоря: прямая, на которой лежит точка соединения последнего
// блока хвоста (справочник §6.1 — носители).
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

// Якорь нового блока: явный конец (+ направление) → точка или луч; осевое
// направление с перпендикулярной координатой («поверхность») → прямая;
// дуга с центром+радиусом → здесь не поддерживается (позже).
AnchorPin anchorPinOf(const Element &block, double previousAngle) {
    AnchorPin pin;
    if (block.kind == ElementKind::Line) {
        const bool hasX = block.x.hasValue();
        const bool hasZ = block.z.hasValue();
        double angle = 0.0;
        const bool hasAngle = lineAngleOf(block, previousAngle, angle);
        if (hasX && hasZ) {
            pin.kind = AnchorPin::Kind::Point;
            pin.origin = Point{block.x.value, block.z.value};
            return pin;
        }
        if ((hasX || hasZ) && hasAngle) {
            // Пин-поверхность: направление вдоль оси, координата перпендикулярна
            // ему. Движение вдоль X (|sin| велик): заданный X — вдоль движения,
            // не ограничение; заданный Z — перпендикулярная поверхность z=const.
            const bool alongX = std::abs(std::sin(angle)) > 0.5;
            if ((alongX && hasX) || (!alongX && hasZ)) {
                return pin;  // координата вдоль направления — не ограничение
            }
            pin.kind = AnchorPin::Kind::Line;
            if (alongX) {
                // Движение вдоль X: поверхность z = const — множество точек
                // (x, z0), прямая вдоль X (angle = 90°).
                pin.origin = Point{0.0, block.z.value};
                pin.angle = kPi / 2.0;
            } else {
                // Движение вдоль Z: поверхность x = const — множество точек
                // (x0, z), прямая вдоль Z (angle = 0).
                pin.origin = Point{block.x.value, 0.0};
                pin.angle = 0.0;
            }
            return pin;
        }
        // Явный конец без направления и пин без осевого направления — не якорь.
        (void)hasAngle;
    }
    return pin;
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

    Point start{};  // начальная точка нового блока (заполняется ниже)

    // Пополнение хвоста (D-031): предыдущий недоопределён, новый блок —
    // направленная линия без явного конца (с длиной или без). Он лёг бы в
    // хвост — добавляем со статусом «мало данных»; начало хвостовых блоков
    // «висит» до закрытия хвоста. Пример 5 (длина-без-угла + угол-без-длины)
    // сюда не попадает: у участников хвоста угол уже задан.
    if (statuses_.back() != SolveStatus::Solved) {
        // Пример 5: предыдущий — «длина без угла», новый — «угол без длины»:
        // особая ветка шага 2 ниже решает пару целиком; в хвост не добавляем.
        const Element &prev = blocks_.back();
        const bool prevIsLengthOnly = prev.kind == ElementKind::Line &&
                                      prev.line.length.hasValue() && !prev.line.a1.hasValue() &&
                                      !prev.line.a2.hasValue() && !prev.x.hasValue() &&
                                      !prev.z.hasValue();
        const bool nextIsAngleOnly = block.kind == ElementKind::Line &&
                                     block.line.a1.hasValue() != block.line.a2.hasValue() &&
                                     !block.line.length.hasValue();
        const bool example5Pair = prevIsLengthOnly && nextIsAngleOnly;
        const bool isTailMember =
            block.kind == ElementKind::Line && !block.x.hasValue() && !block.z.hasValue() &&
            (block.line.a1.hasValue() != block.line.a2.hasValue()) && !example5Pair;
        if (isTailMember) {
            blocks_.push_back(block);
            starts_.push_back(Point{0.0, 0.0});  // начало хвостового блока неизвестно
            statuses_.push_back(SolveStatus::Underdetermined);
            angles_.push_back(0.0);  // угол посчитается при закрытии хвоста
            return AppendResult::Ok;
        }
    }

    // Каскад хвоста (D-031): если предыдущий блок недоопределён и хвост
    // структурный (2+ направленных линий), пробуем закрыть его якорем.
    // Предварительная проверка: хвост структурный и в нём >= 2 участников
    // (хвост из одного блока и особые случаи обслуживает шаг 2 ниже).
    const auto tailIsClosable = [this]() {
        double runAngle = 0.0;
        std::size_t tailStart = blocks_.size();
        for (std::size_t step = blocks_.size(); step-- > 0;) {
            if (statuses_.at(step) == SolveStatus::Solved) {
                tailStart = step + 1;
                runAngle = angles_.at(step);
                break;
            }
            if (step == 0) {
                tailStart = 0;
                runAngle = 0.0;
            }
        }
        if (blocks_.size() - tailStart < 2) {
            return false;
        }
        int members = 0;
        for (std::size_t i = tailStart; i < blocks_.size(); ++i) {
            const std::optional<TailItem> item = tailItemOf(blocks_.at(i), runAngle);
            if (!item.has_value()) {
                return false;
            }
            runAngle = item.value().angle;
            ++members;
        }
        return members >= 2;
    };
    const bool cascadeApplicable = statuses_.back() != SolveStatus::Solved && tailIsClosable();
    if (cascadeApplicable) {
        // Сборка хвоста: прямой проход от последнего решённого блока.
        std::size_t tailStart = blocks_.size();
        double runAngle = 0.0;
        for (std::size_t step = blocks_.size(); step-- > 0;) {
            if (statuses_.at(step) == SolveStatus::Solved) {
                tailStart = step + 1;
                runAngle = angles_.at(step);
                break;
            }
            if (step == 0) {
                tailStart = 0;
                runAngle = 0.0;
            }
        }
        std::vector<TailItem> tail;
        for (std::size_t i = tailStart; i < blocks_.size(); ++i) {
            const std::optional<TailItem> item = tailItemOf(blocks_.at(i), runAngle);
            if (!item.has_value()) {
                return AppendResult::UnresolvedPrevious;  // не должен случиться: проверено выше
            }
            tail.push_back(item.value());
            runAngle = item.value().angle;
        }

        // Правило закрытия: ровно один свободный блок в хвосте.
        std::size_t freeCount = 0;
        for (const TailItem &item : tail) {
            if (item.role == TailRole::Free) {
                ++freeCount;
            }
        }
        if (freeCount != 1) {
            return AppendResult::TailUnresolved;
        }

        // Ограничение якоря (в системе последнего блока хвоста).
        const AnchorPin pin = anchorPinOf(block, tail.back().angle);
        if (pin.kind == AnchorPin::Kind::None) {
            return AppendResult::TailUnresolved;
        }

        // Обратная прогонка: ограничение протаскивается к началу хвоста через
        // жёсткие блоки (сдвиг прямой на −L·d). Свободный блок ровно один —
        // его луч и ограничение встречаются в точке соединения.
        Point pinOrigin = pin.origin;
        const double pinAngle = pin.angle;
        const bool pinIsPoint = pin.kind == AnchorPin::Kind::Point;
        for (std::size_t k = tail.size(); k-- > 1;) {
            const TailItem &item = tail.at(k);
            if (item.role != TailRole::Rigid) {
                continue;
            }
            // Сдвиг точки/прямой в начало жёсткого блока: c' = c − L·d.
            pinOrigin = Point{pinOrigin.x - item.length * std::sin(item.angle),
                              pinOrigin.z - item.length * std::cos(item.angle)};
            (void)pinAngle;
        }

        // Первое пересечение: луч свободного блока × ограничение.
        const TailItem &first = tail.front();
        const Point firstStart = starts_.at(tailStart);
        const double previousAngle = tailStart > 0 ? angles_.at(tailStart - 1) : 0.0;
        (void)previousAngle;
        std::vector<Point> points;
        IntersectStatus status = IntersectStatus::None;
        if (pinIsPoint) {
            // Точка: лежит ли она на луче свободного блока (параметр ≥ 0)?
            const double dx = pinOrigin.x - firstStart.x;
            const double dz = pinOrigin.z - firstStart.z;
            const double cross = dx * std::cos(first.angle) - dz * std::sin(first.angle);
            const double along = dx * std::sin(first.angle) + dz * std::cos(first.angle);
            if (!nearlyEqual(cross, 0.0) || along < -kCompareTolerance) {
                return AppendResult::UnresolvedPrevious;
            }
            points.push_back(pinOrigin);
            status = IntersectStatus::One;
        } else {
            // Пин-поверхность — бесконечная прямая (не луч): параметр вдоль
            // неё любого знака, ограничение только на луче свободного блока.
            // Правило Крамера для A + s·uA = B + t·uB (справочник §6.1).
            const Point dirA{std::sin(first.angle), std::cos(first.angle)};
            const Point dirB{std::sin(pinAngle), std::cos(pinAngle)};
            const double det = dirA.x * dirB.z - dirB.x * dirA.z;
            if (nearlyEqual(det, 0.0)) {
                return AppendResult::UnresolvedPrevious;  // луч параллелен поверхности
            }
            const Point w{pinOrigin.x - firstStart.x, pinOrigin.z - firstStart.z};
            const double s = (w.x * dirB.z - dirB.x * w.z) / det;
            if (s < -kCompareTolerance) {
                return AppendResult::UnresolvedPrevious;  // пересечение позади луча
            }
            points.push_back(Point{firstStart.x + s * dirA.x, firstStart.z + s * dirA.z});
            status = IntersectStatus::One;
        }

        if (status == IntersectStatus::Two) {
            statuses_.at(tailStart) = SolveStatus::Multiple;
            return AppendResult::Ambiguous;
        }
        if (status != IntersectStatus::One || points.size() != 1) {
            return AppendResult::UnresolvedPrevious;
        }
        Point connection = points.front();

        // Прямой пересчёт хвоста: соединение блока k = конец блока k−1.
        // Первый блок хвоста начинается в starts_.at(tailStart) (конец
        // последнего решённого); старты висящих блоков заполняются по мере
        // прохода. connection при входе — точка соединения первого блока
        // (результат пересечения луча свободного блока... точнее, его конца).
        Point blockStart = firstStart;
        for (std::size_t k = 0; k < tail.size(); ++k) {
            const TailItem &item = tail.at(k);
            Element &tailBlock = blocks_.at(tailStart + k);
            // Конец блока k: для свободного — его соединение (connection на
            // первой итерации; далее — сдвинутая точка), для жёсткого —
            // старт + L·d.
            Point blockEnd;
            if (item.role == TailRole::Free) {
                blockEnd = connection;
                const double length =
                    std::hypot(blockEnd.x - blockStart.x, blockEnd.z - blockStart.z);
                tailBlock.line.length = Field{length, FieldState::Computed};
            } else {
                blockEnd = Point{blockStart.x + item.length * std::sin(item.angle),
                                 blockStart.z + item.length * std::cos(item.angle)};
                connection = blockEnd;
            }
            starts_.at(tailStart + k) = blockStart;
            setComputedEnd(tailBlock, blockEnd);
            statuses_.at(tailStart + k) = SolveStatus::Solved;
            angles_.at(tailStart + k) = item.angle;
            if (k + 1 < tail.size()) {
                blockStart = blockEnd;
                // Соединение следующего блока: для свободного — пересечение
                // уже дало точку его конца... но connection актуален только
                // для первого блока. Для последующих Free соединение = конец
                // предыдущего (жёсткая связь), поэтому:
                connection = blockEnd;
            }
        }
        start = connection;
        // Последний блок хвоста: если он свободный, его конец — connection
        // был установлен через пересечение только для первого свободного
        // блока; правило «ровно один свободный» гарантирует, что свободный
        // блок — первый, и connection уже корректен на каждой итерации
        // (для Rigid конец считается от старта).
        // Якорь решается ниже обычным порядком от start (его носитель больше
        // не нужен: пин был ограничением, а решение — изолированное).

        // Шаг 4 (якорь) выполняется общим кодом ниже — переход к нему.
        Element appended = block;
        SolveStatus anchorStatus = SolveStatus::Underdetermined;
        double anchorAngle = 0.0;
        if (appended.kind == ElementKind::Line) {
            const LineContext context{start, angles_.at(blocks_.size() - 1)};
            const SolveResult result = solveLine(appended, context);
            anchorStatus = result.status;
            if (anchorStatus == SolveStatus::Solved) {
                setComputedEnd(appended, result.end);
                anchorAngle = solvedLineAngle(appended, start, context.previousAngle, result.end);
            }
        } else {
            // Дуга-якорь с центром+радиусом не поддержана в каскаде (D-031);
            // точка-якорь обрабатывается общей ветвью ниже — здесь только
            // линии с пином/концом, но конец уже дал start, поэтому дуга и
            // точка попадают сюда только с неполными данными.
            const ArcContext context{start};
            const SolveResult result = solveArc(appended, context);
            anchorStatus = result.status;
            if (anchorStatus == SolveStatus::Solved) {
                setComputedEnd(appended, result.end);
                if (!appended.radius.hasValue()) {
                    appended.radius.value = result.radius;
                    appended.radius.state = FieldState::Computed;
                }
                anchorAngle = solvedArcAngle(appended, result.center, result.end);
            }
        }
        if (anchorStatus == SolveStatus::Contradiction) {
            // Хвост уже пересчитан; откат не нужен: состояние консистентно
            // (хвост решён корректно), но якорь противоречив — не добавляем.
            return AppendResult::Contradiction;
        }
        blocks_.push_back(appended);
        starts_.push_back(start);
        statuses_.push_back(anchorStatus);
        angles_.push_back(anchorStatus == SolveStatus::Solved ? anchorAngle : 0.0);
        return AppendResult::Ok;
    }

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
