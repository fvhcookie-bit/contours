// Цепочка блоков с доопределением предыдущего блока через новый (D-020, D-021).
// Имя временное: переименование в contour — задача 8 плана перестройки.
#pragma once

#include "element.h"
#include "point.h"
#include "solve.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace contour {

// Результат добавления блока в контур.
enum class AppendResult {
    Ok,                  // блок добавлен
    Empty,               // первый блок не точка (или без координат) — отклонён
    Ambiguous,           // предыдущий доопределился до двух вариантов — выбор за пользователем
    UnresolvedPrevious,  // предыдущий не доопределился — новый блок НЕ добавлен
    Contradiction,       // новый блок противоречив — НЕ добавлен
    InvalidTransition = 6,
    TailUnresolved = 5,  // хвост неструктурный или нечему закрывать (D-031) — НЕ добавлен
};

// Контур на единой модели блока. Хранит блоки и состояние каждого блока
// цепочки (D-020). Недоопределённый блок остаётся в контуре и доопределяется
// следующим шагом пользователя (механика SinuTrain, пример 5 examples.md).
class Contour {
public:
    Contour() = default;
    bool setEnd(Transition end);
    Transition endTransition() const { return end_; }

    AppendResult append(const Element &block);
    std::size_t size() const;

    // Статус блока index. Вне диапазона → SolveStatus::Underdetermined.
    SolveStatus statusOf(std::size_t index) const;

    // Копия блока с заполненными полями. Вне диапазона → блок по умолчанию (kind=Point).
    Element block(std::size_t index) const;

    // Начальная точка блока index (конец предыдущего). Для index 0 — точка первого блока.
    // Вне диапазона → {0,0}.
    Point startOf(std::size_t index) const;
    double angleOf(std::size_t index) const;

    // Индекс варианта кандидата Multiple-блока (0 или 1). Сильный тип:
    // перестановка с индексом блока — ошибка компиляции (F2, Q-02).
    enum class Variant : std::size_t {};

    // Число кандидатов Multiple-блока index (0..2). Вне диапазона → 0.
    std::size_t alternativeCount(std::size_t index) const;
    std::size_t arcCenterAlternativeCount(std::size_t index) const;
    Point arcCenterAlternative(std::size_t index, Variant which) const;
    bool resolveArcCenterAlternative(std::size_t index, Variant which);

    // Кандидат which (0/1) Multiple-блока index. Вне диапазона → {0,0}.
    Point alternative(std::size_t index, Variant which) const;

    // Доопределить Multiple-блок index выбранным кандидатом (этап 1 плана
    // 2026-11-22): конец Computed, длина/угол по D-032.2, статус Solved.
    // Только для ПОСЛЕДНЕГО блока (пересчёт последующих — не входит).
    // false — блок не Multiple, не последний или кандидата нет.
    bool resolveAlternative(std::size_t index, Variant which);

    // Чистый ввод: копия блока index без Computed-полей (Given и пустые
    // остаются). Правка и пересборка цепочки идут по чистым вводам —
    // Computed является кэшем, а не данными (решение 2026-11-22).
    Element blockGiven(std::size_t index) const;

private:
    // Состояние блока цепочки: один вектор структур вместо трёх параллельных
    // векторов стартов/статусов/углов (аудит 2026-11-22, раздел 10) —
    // синхронность больше не держится «на честном слове».
    struct BlockState {
        // Начало блока. nullopt — начало неизвестно: блок добавлен в хвост
        // при недоопределённом предыдущем (D-031). Явное состояние вместо
        // магической заглушки (0,0) — находка З1 аудита 2026-11-22; до
        // фикса в шаге 3 плана startOf для таких блоков возвращает (0,0)
        // (поведение сохранено, фиксирует зелёный тест
        // ChamferTailContinuationStubStart).
        std::optional<Point> start;
        SolveStatus status = SolveStatus::Underdetermined;  // статус решения блока
        double angle = 0.0;  // направление решённого блока (рад), для a2 следующего
        // Блок добавлен УЧАСТНИКОМ хвоста (appendTailMember). Якорь и решённые
        // блоки — не участники: пополнение хвоста за ними запрещено (З1, S14).
        // Различает носитель-участник (D-032.1/D-033) и якорь-прямую
        // (D-031c) — по форме ввода они одинаковы.
        bool tailMember = false;
        bool closesTail = false;
        Field inputDeltaX;
        Field inputDeltaZ;
        // Кандидаты Multiple-блока (до двух точек; выбор через
        // resolveAlternative). Заполняются решателем, терялись до этапа 1
        // плана 2026-11-22 — выбор из двух решений был невозможен.
        std::vector<Point> alternatives;
        std::vector<Point> arcCenterAlternatives;
    };

    // --- Модель хвоста (D-031, D-033). ---

    // Участники хвоста. Иные блоки хвостом не являются.
    enum class TailRole {
        Free,       // только направление (+1 свобода): конец = пересечение луча
                    // с ограничением; допустим только первым участником
        Rigid,      // направление + длина: соединения соседей сдвинуты на L·d
        PinnedEnd,  // направление + одна координата конца (D-033): конец лежит
                    // на прямой-координате (z = const / x = const), новое
                    // ограничение для предыдущих — прямая наклона через конец
    };
    struct TailItem {
        TailRole role;
        double angle;             // рад, абсолютный угол линии (наклон mod 180)
        double length = 0.0;      // для Rigid
        double coordValue = 0.0;  // для PinnedEnd: координата конца
        bool coordIsX = false;    // для PinnedEnd: true — координата X, false — Z
        // Вырожденная координата (вдоль движения): новый блок с ней — не
        // участник, а якорь-прямая D-031c (например, a1=180 + X=50).
        // Для ХРАНИМЫХ носителей (D-032.1: координата = текущей позиции)
        // вырожденность допустима — участник.
        bool degenerateCoord = false;
    };

    // Суффикс недоопределённых блоков от последнего решённого.
    struct TailSpan {
        std::size_t start = 0;   // индекс первого блока хвоста
        double baseAngle = 0.0;  // угол направления последнего решённого блока (рад)
    };

    // --- Шаги добавления блока (диспетчер — в append). ---

    // Шаг 0: первый блок контура — точка с координатами; иначе отказ Empty.
    Transition end_;
    bool hasTransitions_ = false;
    AppendResult appendChecked(const Element &input);
    bool applyAlternative(std::size_t index, Variant which);
    bool applyArcCenter(std::size_t index, Variant which);
    AppendResult appendInput(const Element &block);
    bool validSolvedJoints() const;
    AppendResult appendBlock(const Element &block);
    AppendResult appendFirstPoint(const Element &block);

    // Пополнение хвоста (D-031): направленная линия без явного конца
    // добавляется к недоопределённому предыдущему со статусом «мало данных»;
    // её начало неизвестно до закрытия хвоста. true — блок добавлен в хвост.
    bool appendTailMember(const Element &block, AppendResult &failure);

    // Каскад закрытия хвоста якорем (D-031). nullopt — каскад не применим
    // (хвост короче двух блоков или содержит не-участника), продолжается
    // общий путь добавления; иначе — результат добавления якоря.
    std::optional<AppendResult> tryCloseTailByAnchor(const Element &anchor);

    // Шаг 2: доопределение предыдущего блока новым (пара примера 5 или
    // пересечение носителей). При успехе возвращает точку соединения —
    // начало нового блока (предыдущий помечается решённым). При отказе
    // возвращает nullopt и записывает в failure код результата
    // (Ambiguous или UnresolvedPrevious) — новый блок не добавляется.
    std::optional<Point> resolvePreviousByNew(const Element &block, AppendResult &failure);

    // Шаг 4 и якорь каскада: изолированное решение блока от известной
    // начальной точки и запись в контур; статус «мало данных» допустим.
    AppendResult appendSolvedFrom(Point start, const Element &block);

    // --- Хвост: границы, сборка участников, пересчёт при закрытии. ---

    // Границы хвоста: первый блок после последнего решённого и угол
    // последнего решённого (база переноса a2). Блок 0 — всегда решённая
    // точка (шаг 0), поэтому решённый блок находится всегда.
    TailSpan tailSpanOf() const;

    // Конец решённого блока: у решённого блока обе координаты конца
    // заполнены (Given или Computed). Вызывать только для блоков со
    // статусом Solved. Используется и как начало следующего блока
    // (непрерывность D-005) — в том числе начало первого блока хвоста.
    Point solvedEndOf(std::size_t index) const;

    // Участник хвоста с известным абсолютным углом (a2 переводится в
    // абсолютный через previousAngle). nullopt — блок не участник хвоста.
    static std::optional<TailItem> tailItemOf(const Element &block, double previousAngle);

    // Сборка хвоста от span.start до конца цепочки с переносом угла через
    // цепочку. nullopt — в хвосте не-участник (хвост неструктурный).
    std::optional<std::vector<TailItem>> assembleTail(const TailSpan &span) const;

    // Прямой пересчёт хвоста от точки соединения: соединение блока — конец
    // предыдущего; свободный блок получает вычисленную длину, жёсткие идут
    // от своих стартов на L·d, PinnedEnd берёт конец из обратной прогонки.
    // Возвращает конец последнего блока хвоста — начало якоря.
    Point recalcTail(const TailSpan &span, const std::vector<TailItem> &tail, Point connection,
                     const std::vector<std::optional<Point>> &resolvedEnds);

    AppendResult closeOrientedTail(const Element &anchor, const TailSpan &span,
                                   const std::vector<TailItem> &tail);
    std::vector<Contour> tailChoices_;
    std::vector<Element> blocks_;     // блоки цепочки
    std::vector<BlockState> states_;  // состояние блоков, параллельно blocks_
};

// Эвристика порядка вариантов для токарной обработки (уточнение D-007,
// этап 1 плана 2026-11-22). Первый вариант — точка, продолжающая
// монотонное движение по Z (знак ΔZ кандидата совпадает с направлением
// последнего решённого блока; при движении чисто вдоль X критерий
// вырождается); второе условие — X > 0 (положительный радиус).
// Возвращает 0 или 1 — индекс предпочтительного кандидата, −1 — не
// различает (варианты равноправны). Функция чистая и без состояния:
// применяет решение приложение (токарный режим), ядро — никогда.
int turningPreferred(Point start, double previousAngle, Point first, Point second);

}  // namespace contour
