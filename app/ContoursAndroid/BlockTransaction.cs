using System.Globalization;

namespace ContoursApp;

internal static class BlockTransaction
{
    private sealed class ChoiceNeededException : Exception
    {
        internal ChoiceNeededException(int index, bool centers, string[] variants, int[] order)
        {
            Index = index;
            Centers = centers;
            Variants = variants;
            Order = order;
        }

        internal int Index { get; }
        internal bool Centers { get; }
        internal string[] Variants { get; }
        internal int[] Order { get; }
    }

    internal static async Task<ContourDocument?> Apply(
        ContourDocument original,
        int index,
        CcBlock input,
        Func<string, string[], Task<int?>> choose)
    {
        if (index < 0 || index > original.Blocks.Count)
            throw new ArgumentOutOfRangeException(nameof(index));

        if (original.Pending.HasValue)
            throw new InvalidDataException("Проект ожидает выбора стыка. Завершите этот выбор в Windows перед правкой на телефоне.");
        var candidate = Clone(original);
        bool arcEdit = false;
        if (index == candidate.Blocks.Count)
        {
            candidate.Blocks.Add(new ProjectBlock { Input = input });
        }
        else
        {
            // Правка существующей дуги на телефоне (D-053): геометрия остаётся
            // только для просмотра, редактор присылает те же поля геометрии и
            // новый переход. Такой правке нельзя терять сохранённый выбор
            // центра/конца (D-039) и выборы последующих блоков.
            arcEdit = input.Kind == (int)CcKind.Arc &&
                candidate.Blocks[index].Input.Kind == (int)CcKind.Arc &&
                SameArcGeometry(candidate.Blocks[index].Input, input);
            candidate.Blocks[index] = new ProjectBlock
            {
                Input = input,
                Allowance = candidate.Blocks[index].Allowance,
                EndChoice = arcEdit ? candidate.Blocks[index].EndChoice : null,
                CenterChoice = arcEdit ? candidate.Blocks[index].CenterChoice : null
            };
            if (!arcEdit)
            {
                for (int i = index + 1; i < candidate.Blocks.Count; i++)
                {
                    candidate.Blocks[i].EndChoice = null;
                    candidate.Blocks[i].CenterChoice = null;
                }
            }
        }

        while (true)
        {
            try
            {
                using var replay = ProjectReplay.Build(candidate, (temp, ambiguousIndex, centers) =>
                {
                    int count = centers
                        ? temp.ArcCenterAlternativeCount(ambiguousIndex)
                        : temp.AlternativeCount(ambiguousIndex);
                    var variants = new string[count];
                    for (int i = 0; i < count; i++)
                    {
                        variants[i] = centers
                            ? FormatCenter(temp.ArcCenterAlternative(ambiguousIndex, i))
                            : FormatPoint(temp.Alternative(ambiguousIndex, i));
                    }

                    int[] order = Enumerable.Range(0, count).ToArray();
                    int preferred = !centers && count == 2 && ambiguousIndex > 0 && temp.Block(ambiguousIndex - 1).Kind != (int)CcKind.Point
                        ? SafeContour.TurningPreferred(temp.Start(ambiguousIndex), temp.Angle(ambiguousIndex - 1),
                            temp.Alternative(ambiguousIndex, 0), temp.Alternative(ambiguousIndex, 1)) : -1;
                    if (preferred == 1) Array.Reverse(order);
                    var cards = order.Select((i, position) =>
                        $"Вариант {position + 1}{(preferred is 0 or 1
                            ? position == 0 ? " — вероятный" : " — менее вероятный"
                            : "")}|{variants[i]}").ToArray();
                    throw new ChoiceNeededException(ambiguousIndex, centers, cards, order);
                }, Describe);
                if (input.Kind == (int)CcKind.Line && input.Line.Length.State == 1 &&
                    replay.Status(index) == (int)CcStatus.Solved)
                {
                    var start = replay.Start(index);
                    var end = replay.Block(index);
                    double length = double.Hypot(end.X.Value - start.X, end.Z.Value - start.Z);
                    if (Math.Abs(length - input.Line.Length.Value) > 0.00001)
                        throw new InvalidDataException(
                            $"Длина отрезка не совпадает: между концами {length.ToString("0.#####", CultureInfo.InvariantCulture)} мм, задано {input.Line.Length.Value.ToString("0.#####", CultureInfo.InvariantCulture)} мм.");
                }
                return candidate;
            }
            catch (ChoiceNeededException choiceNeeded)
            {
                int? selected = await choose(
                    choiceNeeded.Centers
                        ? $"Блок №{choiceNeeded.Index + 1}: выберите центр дуги"
                        : $"Блок №{choiceNeeded.Index + 1}: выберите конечную точку",
                    choiceNeeded.Variants);
                if (selected is null) return null;

                if ((uint)selected.Value >= (uint)choiceNeeded.Variants.Length)
                    throw new InvalidDataException("Выбранного варианта нет.");
                int which = choiceNeeded.Order[selected.Value];
                var entry = candidate.Blocks[choiceNeeded.Index];
                if (choiceNeeded.Centers) entry.CenterChoice = which;
                else entry.EndChoice = which;
            }
        }
    }

    internal static ContourDocument Clone(ContourDocument original)
    {
        var blocks = new List<ProjectBlock>(original.Blocks.Count);
        foreach (var block in original.Blocks)
        {
            blocks.Add(new ProjectBlock
            {
                Input = block.Input,
                Allowance = block.Allowance,
                EndChoice = block.EndChoice,
                CenterChoice = block.CenterChoice
            });
        }

        return new ContourDocument
        {
            Version = original.Version,
            Blocks = blocks,
            Pending = original.Pending,
            End = original.End
        };
    }

    // Геометрия дуги совпадает с прежней (D-053): координаты конца, радиус,
    // центр, углы и направление не изменились — правится только переход.
    private static bool SameArcGeometry(CcBlock previous, CcBlock current) =>
        previous.Kind == current.Kind && SameField(previous.X, current.X) && SameField(previous.Z, current.Z) &&
        SameField(previous.Radius, current.Radius) && SameField(previous.Arc.I, current.Arc.I) &&
        SameField(previous.Arc.K, current.Arc.K) && SameField(previous.Arc.B1, current.Arc.B1) &&
        SameField(previous.Arc.B2, current.Arc.B2) && previous.Arc.Direction == current.Arc.Direction &&
        previous.TangentToPrevious == current.TangentToPrevious;

    private static bool SameField(CcField previous, CcField current) =>
        previous.State == current.State && previous.Value == current.Value;

    private static string FormatPoint(CcPoint point) =>
        $"X{(2 * point.X).ToString("0.#####", CultureInfo.InvariantCulture)} " +
        $"Z{point.Z.ToString("0.#####", CultureInfo.InvariantCulture)}";

    private static string FormatCenter(CcArcCenter center) =>
        $"I{(2 * center.I).ToString("0.#####", CultureInfo.InvariantCulture)} " +
        $"K{center.K.ToString("0.#####", CultureInfo.InvariantCulture)}";

    private static string Describe(CcAppendResult result) => result switch
    {
        CcAppendResult.Empty => "Контур начинается с точки.",
        CcAppendResult.Ambiguous => "Точка соединения имеет несколько решений.",
        CcAppendResult.UnresolvedPrevious => "Предыдущий блок не удаётся доопределить этим блоком.",
        CcAppendResult.Contradiction => "Введённые геометрические условия противоречат друг другу.",
        CcAppendResult.TailUnresolved => "Цепочка блоков остаётся недоопределённой.",
        CcAppendResult.InvalidTransition => "Переход не помещается на смежных отрезках или не подходит к стыку.",
        _ => "Не удалось построить геометрию блока."
    };
}
