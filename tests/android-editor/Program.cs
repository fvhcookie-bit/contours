using ContoursApp;

static CcField Given(double value) => new() { State = 1, Value = value };
static Task<int?> Unexpected(string title, string[] choices) => throw new Exception(title);
static void Check(bool ok, string message)
{
    if (!ok) throw new Exception(message);
    Console.WriteLine(message);
}
static string Fixture(string name) => Path.Combine(AppContext.BaseDirectory, "fixtures", name);
static (CcProfilePart[] Profile, string[] Output) ReplayDirect(ContourDocument document)
{
    using var contour = new SafeContour();
    for (int i = 0; i < document.Blocks.Count; i++)
    {
        var block = document.Blocks[i].Input;
        if ((CcAppendResult)contour.Append(ref block) != CcAppendResult.Ok)
            throw new InvalidDataException($"Прямой replay не принял блок №{i + 1}.");
    }
    var output = Enumerable.Range(0, contour.OutputCountScaled(2))
        .Select(i => contour.OutputLineScaled(i, 2)).ToArray();
    return (contour.Profile(), output);
}
static bool SamePart(CcProfilePart a, CcProfilePart b) =>
    a.Kind == b.Kind && a.Direction == b.Direction && a.Source == b.Source &&
    a.Start.X == b.Start.X && a.Start.Z == b.Start.Z &&
    a.End.X == b.End.X && a.End.Z == b.End.Z &&
    a.Center.X == b.Center.X && a.Center.Z == b.Center.Z && a.Radius == b.Radius;
static bool SameParts(IEnumerable<CcProfilePart> first, IEnumerable<CcProfilePart> second) =>
    first.Zip(second).All(pair => SamePart(pair.First, pair.Second)) &&
    first.Count() == second.Count();

// This is a same-machine logic smoke test; it does not exercise an Android emulator or device.
var exchange = ContourDocument.Read(Fixture("exchange-profile.contour"));
using var exchangeReplay = ProjectReplay.Build(exchange);
var directReplay = ReplayDirect(exchange);
var replayProfile = exchangeReplay.Profile();
var replayOutput = Enumerable.Range(0, exchangeReplay.OutputCountScaled(2))
    .Select(i => exchangeReplay.OutputLineScaled(i, 2)).ToArray();
Check(SameParts(directReplay.Profile, replayProfile) &&
      directReplay.Output.SequenceEqual(replayOutput),
    "Обмен .contour: прямой C ABI и ProjectReplay дают одинаковый профиль и P/R");

string exchangeText = exchange.Encode();
string exchangePath = Path.Combine(Path.GetTempPath(), $"contours-exchange-{Guid.NewGuid():N}.contour");
try
{
    exchange.Write(exchangePath);
    var roundTrip = ContourDocument.Read(exchangePath);
    using var roundTripReplay = ProjectReplay.Build(roundTrip);
    Check(roundTrip.AllowanceChoices is { Length: 1 } choices && choices[0] == 0 &&
          roundTrip.Encode() == exchangeText &&
          SameParts(roundTripReplay.Profile(), exchangeReplay.Profile()),
        "Обмен .contour: цикл сохраняет профиль и AllowanceChoices");
}
finally { if (File.Exists(exchangePath)) File.Delete(exchangePath); }

var legacy = ContourDocument.Read(Fixture("exchange-legacy.contour"));
using var legacyReplay = ProjectReplay.Build(legacy);
Check(legacy.AllowanceChoices == null && legacyReplay.OutputLineScaled(1, 2) == "P2 - X40.000 Z-10.000",
    "Обмен .contour: старый файл без AllowanceChoices загружается");

var contradictory = new ContourDocument { Version = 1, Blocks = [
    new ProjectBlock { Input = new CcBlock { Kind = 0, X = Given(5), Z = Given(0) } },
    new ProjectBlock { Input = new CcBlock { Kind = 1, X = Given(5), Z = Given(-10),
        Line = new CcLineInput { Length = Given(99) } } }
] };
bool directPathRejected;
using (var direct = new SafeContour())
{
    var firstBlock = contradictory.Blocks[0].Input;
    var secondBlock = contradictory.Blocks[1].Input;
    directPathRejected = (CcAppendResult)direct.Append(ref firstBlock) == CcAppendResult.Ok &&
        (CcAppendResult)direct.Append(ref secondBlock) == CcAppendResult.Contradiction;
}
bool replayRejected;
try { using var rejectedReplay = ProjectReplay.Build(contradictory); replayRejected = false; }
catch (InvalidDataException) { replayRejected = true; }
Check(directPathRejected && replayRejected,
    "Обмен .contour: противоречивая длина отклоняется обоими путями");

var empty = new ContourDocument { Version = 1, Blocks = [] };
var point = new CcBlock { Kind = 0, X = Given(5), Z = Given(0) };
var first = await BlockTransaction.Apply(empty, 0, point, Unexpected) ?? throw new Exception();
var line = new CcBlock { Kind = 1, X = Given(5), Z = Given(-10) };
var original = await BlockTransaction.Apply(first, 1, line, Unexpected) ?? throw new Exception();
Check(NumericExpression.TryRead("-(6+6)", out double z) && z == -12, "Выражение со скобками");
line.Z = Given(z);
var edited = await BlockTransaction.Apply(original, 1, line, Unexpected) ?? throw new Exception();
using var before = ProjectReplay.Build(original);
using var after = ProjectReplay.Build(edited);
Check(before.OutputLineScaled(1, 2) == "P2 - X10.000 Z-10.000", "Исходный контур сохранён");
Check(after.OutputLineScaled(1, 2) == "P2 - X10.000 Z-12.000" && after.Profile()[1].End.Z == -12, "Чертёж совпадает с выводом");
var ambiguous = new CcBlock { Kind = 1, Line = new CcLineInput { A1 = Given(0), Length = Given(5) } };
var canceled = await BlockTransaction.Apply(first, 1, ambiguous, (_, choices) =>
{
    Check(choices.Length == 2, "Два направления прямой");
    return Task.FromResult<int?>(null);
});
Check(canceled == null && first.Blocks.Count == 1, "Отмена сохраняет исходный проект");
var selected = new List<double>();
foreach (int choice in new[] { 0, 1 })
{
    var doc = await BlockTransaction.Apply(first, 1, ambiguous, (_, _) => Task.FromResult<int?>(choice));
    using var solved = ProjectReplay.Build(doc!);
    selected.Add(solved.Block(1).Z.Value);
}
Check(selected.Order().SequenceEqual(new double[] { -5, 5 }), "Оба решения восстанавливаются");
var relative = new CcBlock { Kind = 1, X = new CcField { State = 3, Value = 2 }, Z = new CcField { State = 3, Value = -2 } };
var chain = await BlockTransaction.Apply(original, 2, relative, Unexpected);
var moved = await BlockTransaction.Apply(chain!, 1, line, Unexpected);
using var chainResult = ProjectReplay.Build(moved!);
Check(chainResult.OutputLineScaled(2, 2) == "P3 - X14.000 Z-14.000", "Следующий блок сохраняет приращения после правки предыдущего");
string snapshot = original.Encode();
var impossible = line;
impossible.Line.Length = Given(99);
bool rejected = false;
try { await BlockTransaction.Apply(original, 1, impossible, Unexpected); }
catch (InvalidDataException) { rejected = true; }
Check(rejected && snapshot == original.Encode(), "Противоречивая правка сохраняет принятый контур");
Check(MobileNumber.Calculate("-(6+6)", true, out string result) && result == "-12", "Текст поля после равенства");
Check(MobileNumber.Calculate("--(1-4)", true, out result) && result == "++3", "Смена знака приращения в выражении");
Check(!MobileNumber.Calculate("++2", false, out _), "Приращение разрешено только для координат");
Check(!MobileNumber.Calculate("5/0", true, out _), "Деление на ноль отклоняется");
var preview = MobilePreview.Calculate(original, 1, line);
Check(preview?.Line.Length.Value == 12 && preview.Value.Line.Length.State == 2, "Предпросмотр длины без изменения заданных полей");
Check(MobilePreview.Calculate(first, 1, ambiguous) == null, "До выбора варианта вычисленные поля пусты");
Check(PadInput.Edit("1234", 1, 2, "8") == ("184", 2), "Клавиша заменяет выделение");
Check(PadInput.Edit("1234", 2, 0, "Backspace") == ("134", 1), "Стирание перед курсором");
Check(PadInput.Edit("1234", 1, 2, "Backspace") == ("14", 1), "Стирание выделения");
Check(PadInput.Next(0, [true, true, false]) == 1 && PadInput.Next(1, [true, true, false]) == 0, "↵ переходит дальше, пропускает вычисленные поля и возвращается в начало");
var cornerEnd = new CcBlock { Kind = 1, X = Given(0), Z = Given(-10) };
var corner = await BlockTransaction.Apply(original, 2, cornerEnd, Unexpected) ?? throw new Exception();
var transition = corner.Blocks[1].Input;
transition.TransitionSize = 2;
foreach (var kind in new[] { 1, 2 })
{
    transition.Transition = kind;
    corner = await BlockTransaction.Apply(corner, 1, transition, Unexpected) ?? throw new Exception();
    using var bytes = new MemoryStream(System.Text.Encoding.UTF8.GetBytes(corner.Encode()));
    using var rebuilt = ProjectReplay.Build(ContourDocument.ReadStream(bytes));
    Check(rebuilt.Size == 3 && rebuilt.OutputCountScaled(2) == 4 && rebuilt.Block(1).Z.Value == -10,
        $"Переход {kind}: теоретическая вершина сохранена, в выводе четыре участка");
    Check(rebuilt.OutputLineScaled(2, 2).StartsWith(kind == 2 ? "R3" : "P3"), "Тип перехода восстановлен из файла");
}

// --- Переходы на дугах (D-053): документ, реплей, файл, припуск, End. ---

foreach (int kind in new[] { 1, 2 })
{
    var arcDocument = new ContourDocument { Version = 1, Blocks = [
        new ProjectBlock { Input = new CcBlock { Kind = 0, X = Given(5), Z = Given(0) } },
        new ProjectBlock { Input = new CcBlock { Kind = 2, X = Given(-5), Z = Given(0),
            Radius = Given(5), Arc = new CcArcInput { I = Given(0), K = Given(0), Direction = 0 },
            Transition = kind, TransitionSize = 1 } },
        new ProjectBlock { Input = new CcBlock { Kind = 1, X = Given(-9), Z = Given(0) } }
    ] };
    using var arcTransitionKernel = ProjectReplay.Build(arcDocument);
    string trimmed = kind == 2 ? "R2 - X-9.860 Z-0.833 R5.000" : "R2 - X-9.801 Z-0.993 R5.000";
    Check(arcTransitionKernel.OutputCountScaled(2) == 4 &&
          arcTransitionKernel.OutputLineScaled(1, 2) == trimmed &&
          arcTransitionKernel.Block(1).X.Value == -5,
        $"Дуга с переходом {kind}: катет по дуге, четыре участка, вершина сохранена");
    Check(arcTransitionKernel.OutputLineScaled(2, 2).StartsWith(kind == 2 ? "R3 - X-11.832" : "P3 - X-11.787"),
        $"Дуга с переходом {kind}: точка Q на исходящем отрезке");
    using var arcBytes = new MemoryStream(System.Text.Encoding.UTF8.GetBytes(arcDocument.Encode()));
    using var arcRebuilt = ProjectReplay.Build(ContourDocument.ReadStream(arcBytes));
    Check(SameParts(arcRebuilt.Profile(), arcTransitionKernel.Profile()),
        $"Дуга с переходом {kind}: профиль восстановлен из файла");
}

var arcFixture = ContourDocument.Read(Fixture("arc-transition.contour"));
using var arcFixtureReplay = ProjectReplay.Build(arcFixture);
Check(arcFixtureReplay.OutputCountScaled(2) == 4 &&
      arcFixtureReplay.OutputLineScaled(2, 2) == "P3 - X-11.787 Z0.000",
    "Fixture дуги с фаской: файл читается, переход восстанавливается");

// Терминальная фаска End после дуги (D-046/D-053): катет по дуге, Q на луче выхода.
var endAfterArc = new ContourDocument { Version = 1, Blocks = [
    new ProjectBlock { Input = new CcBlock { Kind = 0, X = Given(5), Z = Given(0) } },
    new ProjectBlock { Input = new CcBlock { Kind = 2, X = Given(-5), Z = Given(0),
        Radius = Given(5), Arc = new CcArcInput { I = Given(0), K = Given(0), Direction = 0 } } }
], End = new EndSettings { Transition = 1, Direction = 1, Size = 1 } };
using var endArcKernel = ProjectReplay.Build(endAfterArc);
Check(endArcKernel.OutputCountScaled(2) == 3 &&
      endArcKernel.OutputLineScaled(2, 2) == "P3 - X-7.814 Z0.000",
    "End-фаска после дуги: P на дуге, Q на луче выхода");

// Припуск на дугу с фаской: переход переносится вместе с профилем на (dx, dz).
var arcStock = new ContourDocument { Version = 1, Blocks = [
    new ProjectBlock { Input = new CcBlock { Kind = 0, X = Given(0), Z = Given(0) } },
    new ProjectBlock { Input = new CcBlock { Kind = 1, X = Given(5), Z = Given(0) } },
    new ProjectBlock { Input = new CcBlock { Kind = 2, X = Given(-5), Z = Given(0),
        Radius = Given(5), Arc = new CcArcInput { I = Given(0), K = Given(0), Direction = 0 },
        Transition = 1, TransitionSize = 1 } },
    new ProjectBlock { Input = new CcBlock { Kind = 1, X = Given(-9), Z = Given(0) } }
] };
using var arcStockKernel = ProjectReplay.Build(arcStock);
var arcAllowance = new AllowancePreviewSettings { GlobalX = 0.2, GlobalZ = 0.1, Left = false };
var shiftedArc = arcAllowance.Calculate(arcStockKernel);
var nominalArc = arcStockKernel.Profile();
Check(shiftedArc.Parts.Select(p => (p.Kind, p.Source))
          .SequenceEqual(nominalArc.Select(p => (p.Kind, p.Source))) &&
      shiftedArc.Parts.Zip(shiftedArc.Parts.Skip(1))
          .All(pair => Math.Abs(pair.First.End.X - pair.Second.Start.X) < 1e-8 &&
                       Math.Abs(pair.First.End.Z - pair.Second.Start.Z) < 1e-8) &&
      Math.Abs(shiftedArc.Parts[2].Radius - 5.2) < 1e-9,
    "Припуск на дуге с фаской: состав профиля сохранён, переход на месте, радиус 5.2");
Check(PadInput.Edit("5", 1, 0, "Backspace") == ("", 0) && PadInput.Edit("", 0, 0, "7") == ("7", 1), "Последнюю цифру можно стереть и ввести новое значение");
var viewport = new ProfileViewport();
viewport.Move(0, 0, 20, -10, 1);
Check(viewport.X == 20 && viewport.Y == -10, "Панорамирование по двум осям");
viewport.Move(40, 10, 45, 12, 2);
Check(viewport.Zoom == 2 && viewport.X == 5 && viewport.Y == -28, "Увеличение вокруг движущейся середины жеста");
viewport.Move(0, 0, 0, 0, 100);
viewport.Move(5, 5, 8, 9, 2);
Check(viewport.Zoom == 16 && viewport.X == 43 && viewport.Y == -220, "Перемещение на пределе масштаба");
var gesture = new ProfileViewport();
gesture.Track(1, 0, 0, 0, false);
gesture.Track(1, 10, 5, 0, true);
gesture.Track(2, 40, 5, 20, false);
gesture.Track(2, 40, 5, 40, true);
gesture.Track(1, 60, 5, 0, false);
gesture.Track(1, 63, 9, 0, true);
Check(gesture.Zoom == 2 && gesture.X == -17 && gesture.Y == 9, "Переход один-два-один без скачка");
gesture.EndGesture();
gesture.Track(1, -200, -100, 0, false);
Check(gesture.X == -17 && gesture.Y == 9, "Новое касание сохраняет положение");
gesture.Move(0, 0, 0, 0, 0.001);
Check(gesture.Zoom == 0.25, "Нижняя граница масштаба");

var cone = new ContourDocument { Version = 1, Blocks = [
    new ProjectBlock { Input = new CcBlock { Kind = 0, X = Given(10), Z = Given(0) } },
    new ProjectBlock { Input = new CcBlock { Kind = 1, X = Given(20), Z = Given(-10) } }
] };
using var coneKernel = ProjectReplay.Build(cone);
string nominal = string.Join(Environment.NewLine, Enumerable.Range(0, 2).Select(i => coneKernel.OutputLineScaled(i, 2)));
Check(new AllowancePreviewSettings().Calculate(coneKernel).Text == nominal, "Нулевой припуск сохраняет лист P/R построчно");
var stock = new AllowancePreviewSettings { GlobalX = 0.2, GlobalZ = 0.1, Left = false };
var stockCone = stock.Calculate(coneKernel);
Check(stockCone.Text == "P1 - X20.600 Z0.000" + Environment.NewLine + "P2 - X40.600 Z-10.000" &&
    Math.Abs(stockCone.Parts[1].End.X - 20.3) < 1e-8, "Открытый конус: координаты наложения и листа совпадают");
stock.LocalFirst = stock.LocalLast = 2;
Check(stock.Calculate(coneKernel).Text == nominal, "Локальный ноль заменяет общий припуск");

var quarter = new ContourDocument { Version = 1, Blocks = [
    new ProjectBlock { Input = new CcBlock { Kind = 0, X = Given(5), Z = Given(0) } },
    new ProjectBlock { Input = new CcBlock { Kind = 2, X = Given(0), Z = Given(-5),
        Radius = Given(5), Arc = new CcArcInput { I = Given(0), K = Given(0), Direction = 0 } } }
] };
using var arcKernel = ProjectReplay.Build(quarter);
var arcSettings = new AllowancePreviewSettings { GlobalX = 0.2, GlobalZ = 0.1, Left = false };
var arcSelections = new AllowanceSelections();
for (int attempt = 0; ; attempt++)
{
    try
    {
        var shifted = arcSettings.Calculate(arcKernel, arcSelections.Values);
        var arc = shifted.Parts[^1];
        Check(Math.Abs(arc.Radius - 5.2) < 1e-8 && Math.Abs(arc.End.Z + 5) < 1e-8 &&
              shifted.Text.Contains("Z-5.000 R5.200"), "R5 с припуском: дуга ограничена Z−5 и выведена как R5,200");
        break;
    }
    catch (AllowanceChoiceException choice) when (attempt < 2)
    {
        // Operator selects the intersection with larger radial X for this example.
        int selectedIndex = choice.Points[0].X > choice.Points[1].X ? 0 : 1;
        arcSelections.Select(choice.Boundary, selectedIndex);
    }
}

cone.End = new EndSettings { GlobalX = 0.2, GlobalZ = 0.1, Left = false };
var projected = cone.End.Calculate(coneKernel, cone.Blocks, false, []);
Check(projected.Text == stockCone.Text && Math.Abs(projected.Parts[1].End.X - 20.3) < 1e-8,
    "End пересчитывает рисунок и вывод одинаково");
var stockDraft = BlockTransaction.Clone(cone);
stockDraft.Blocks[1].Allowance = new BlockAllowance();
Check(stockDraft.End.Calculate(coneKernel, stockDraft.Blocks, false, []).Text == nominal &&
    cone.Blocks[1].Allowance == null, "Без припуска отменяет общий припуск только в копии блока");

// D-048. Replay the five entered blocks, including unresolved coordinates and increments.
var taper = new ContourDocument { Version = 1, Blocks = [
    new() { Input = new() { X = Given(0), Z = Given(0) } },
    new() { Input = new() { Kind = 1, Z = Given(0) } },
    new() { Input = new() { Kind = 1, Z = new() { State = 3, Value = -2 }, Line = new() { A1 = Given(-45) } } },
    new() { Input = new() { Kind = 1, X = Given(12.5), Z = Given(-58), Line = new() { A1 = Given(-2.8555556) } },
        Allowance = BlockAllowance.AlongNormal(0.5, false) },
    new() { Input = new() { Kind = 1, X = Given(12.5), Z = new() { State = 3, Value = -3 } } }
] };
using var stream48 = new MemoryStream(System.Text.Encoding.UTF8.GetBytes(taper.Encode()));
taper = ContourDocument.ReadStream(stream48);
using var kernel48 = ProjectReplay.Build(taper);
var nominal48 = kernel48.Profile();
var stock48 = taper.End.Calculate(kernel48, taper.Blocks, false, []);
Check(taper.Blocks[3].Allowance?.X == -0.5 && stock48.Text.Contains("P3 - X20.467 Z-2.527") &&
    stock48.Text.Contains("P4 - X25.000 Z-47.964") && stock48.Text.Contains("P1 - X0.000 Z0.000"),
    "Нормаль вправо сохраняется и даёт полный лист");
Check(taper.Overlay(nominal48, stock48.Parts, false).Select(p => p.Source).SequenceEqual(new[] { 2, 3, 4 }),
    "Подсвечены только фаска, конус и цилиндр");
var offsets48 = new[] { (1,1), (1,-1), (-1,-1), (-1,1), (0,1), (1,0), (0,-1), (-1,0) };
foreach (bool left48 in new[] { false, true })
foreach (var (dx48, dz48) in offsets48)
{
    int tip48 = Array.IndexOf(offsets48, (dx48, dz48)) + 1;
    var settings48 = taper.End with { ToolEnabled = true, ToolRadius = 0.4, ToolTip = tip48, ToolLeft = left48 };
    var path48 = settings48.Calculate(kernel48, taper.Blocks, true, []).Parts;
    Check(path48.Length == 5 && path48[0].Kind == 0 &&
        Math.Abs(path48[0].End.X - dx48 * 0.4) < 1e-8 &&
        Math.Abs(path48[0].End.Z - (dz48 + (left48 ? -1 : 1)) * 0.4) < 1e-8 &&
        Math.Abs(path48[^1].End.X - (12.5 + (dx48 + (left48 ? -1 : 1)) * 0.4)) < 1e-8 &&
        Math.Abs(path48[^1].End.Z - (-61 + dz48 * 0.4)) < 1e-8 &&
        path48.Zip(path48.Skip(1)).All(pair => Math.Abs(pair.First.End.X - pair.Second.Start.X) < 1e-8 &&
            Math.Abs(pair.First.End.Z - pair.Second.Start.Z) < 1e-8) &&
        path48.Select(p => (p.Kind, p.Source)).SequenceEqual(nominal48.Select(p => (p.Kind, p.Source))) &&
        taper.Overlay(nominal48, path48, true).Length == path48.Length,
        $"T{tip48}, {(left48 ? "слева" : "справа")}, непрерывная траектория с припуском");
}
taper.Blocks[3].Allowance = new BlockAllowance { X = 0.5 };
Check(taper.End.Calculate(kernel48, taper.Blocks, false, []).Text.Contains("P4 - X25.000 Z-47.976"),
    "Осевое смещение сохраняет свой результат");

// D-049. The explicit End fillet survives compensation as exactly one arc.
var rounded49 = new ContourDocument {
    Version = 1,
    Blocks = [
        new() { Input = new() { X = Given(10), Z = Given(0) } },
        new() { Input = new() { Kind = 1, X = Given(10), Z = Given(-10) } }
    ],
    End = new() { Transition = 2, Direction = 1, Size = 1, ToolEnabled = true,
        ToolRadius = 0.4, ToolLeft = false, ToolTip = 3 }
};
using var kernel49 = ProjectReplay.Build(rounded49);
var corrected49 = rounded49.End.Calculate(kernel49, rounded49.Blocks, true, []);
Check(corrected49.Parts.Select(p => p.Kind).SequenceEqual(new[] { 0, 1, 2 }) &&
    Math.Abs(corrected49.Parts[2].Radius - 0.6) < 1e-8 && corrected49.Text.Contains("R0.600"),
    "Заданное скругление End R1 сохраняется одной дугой после коррекции");

// --- Ввод дуги на Android: добавление, выбор варианта, правка перехода, предпросмотр. ---

// Точка в начале координат: пример 3 из docs/examples.md (дуга X20 Z0 R15 — два центра).
var zero = await BlockTransaction.Apply(empty, 0, new CcBlock { Kind = 0, X = Given(0), Z = Given(0) }, Unexpected) ?? throw new Exception();
var arcByRadius = new CcBlock { Kind = 2, X = Given(10), Z = Given(0), Radius = Given(15) };
var centerSides = new List<double>();
foreach (int choice in new[] { 0, 1 })
{
    var doc = await BlockTransaction.Apply(zero, 1, arcByRadius, (_, choices) =>
    {
        Check(choices.Length == 2 && choices.All(text => text.Contains("Вариант") && text.Contains("I") && text.Contains("K")),
            "Дуга конец+радиус: ядру нужен выбор центра, варианты показаны как I/K");
        return Task.FromResult<int?>(choice);
    });
    using var solved = ProjectReplay.Build(doc!);
    centerSides.Add(solved.Block(1).Arc.K.Value > 0 ? 1 : -1);
}
Check(centerSides.SequenceEqual(new double[] { 1, -1 }), "Выбор центра дуги даёт зеркальные K (пример 3)");

bool arcImpossible = false;
try { await BlockTransaction.Apply(zero, 1, new CcBlock { Kind = 2, X = Given(10), Z = Given(0), Radius = Given(4) }, Unexpected); }
catch (InvalidDataException) { arcImpossible = true; }
Check(arcImpossible, "Невозможная дуга R8 через 20 мм отклоняется (пример 4)");

// Дуга с известным центром и одной координатой конца: два допустимых конца (D-039).
var arcByCenter = new CcBlock { Kind = 2, X = Given(5), Radius = Given(5), Arc = new CcArcInput { I = Given(5), K = Given(0), Direction = 0 } };
var arcEndsSeen = new List<double>();
foreach (int choice in new[] { 0, 1 })
{
    var doc = await BlockTransaction.Apply(zero, 1, arcByCenter, (_, choices) =>
    {
        Check(choices.Length == 2 && choices.All(text => text.Contains("X10")),
            "Дуга центр+одна координата: два варианта конечной точки");
        return Task.FromResult<int?>(choice);
    });
    using var solved = ProjectReplay.Build(doc!);
    arcEndsSeen.Add(solved.Block(1).Z.Value);
}
Check(arcEndsSeen.Order().SequenceEqual(new double[] { -5, 5 }), "Выбор конца дуги даёт Z±5");

// Полуокружность (пример 2): единственное решение принимается без выбора.
var halfCircle = await BlockTransaction.Apply(zero, 1, new CcBlock { Kind = 2, X = Given(0), Z = Given(-10), Radius = Given(5) }, Unexpected) ?? throw new Exception();
using (var halfKernel = ProjectReplay.Build(halfCircle))
    Check(Math.Abs(halfKernel.Block(1).Arc.I.Value) < 1e-9 && Math.Abs(halfKernel.Block(1).Arc.K.Value + 5) < 1e-9,
        "Полуокружность X0 Z-10 R5: единственный центр I0 K-5, выбор не запрашивается");

// Правка перехода существующей дуги (D-053): геометрия и сохранённый выбор
// центра остаются на месте, новый переход применяется, выбор не переспрашивается.
var arcWithChoice = await BlockTransaction.Apply(zero, 1, arcByRadius, (_, _) => Task.FromResult<int?>(0)) ?? throw new Exception();
double chosenK;
using (var chosenKernel = ProjectReplay.Build(arcWithChoice)) chosenK = chosenKernel.Block(1).Arc.K.Value;
var transitionDraft = arcWithChoice.Blocks[1].Input;
transitionDraft.Transition = 1;
transitionDraft.TransitionSize = 2;
var arcTransitionEdited = await BlockTransaction.Apply(arcWithChoice, 1, transitionDraft, Unexpected) ?? throw new Exception();
using (var editedKernel = ProjectReplay.Build(arcTransitionEdited))
    Check(editedKernel.Block(1).Transition == 1 && Math.Abs(editedKernel.Block(1).TransitionSize - 2) < 1e-9 &&
          Math.Abs(editedKernel.Block(1).Arc.K.Value - chosenK) < 1e-9,
        "Правка перехода дуги: переход применён, геометрия и выбор центра сохранены");

// Припуск блока на существующей дуге правится тем же путём.
var allowanceDraft = arcTransitionEdited.Blocks[1].Input;
var arcWithAllowance = await BlockTransaction.Apply(arcWithChoice, 1, allowanceDraft, Unexpected) ?? throw new Exception();
arcWithAllowance.Blocks[1].Allowance = BlockAllowance.AlongNormal(0.5, false);
using (var allowanceKernel = ProjectReplay.Build(arcWithAllowance))
    Check(Math.Abs(allowanceKernel.Block(1).Arc.K.Value - chosenK) < 1e-9,
        "Правка припуска дуги: выбор центра сохранён, запрос не появляется");

// Предпросмотр дуги (пример 2): центр вычислен как Computed, заданные поля не тронуты.
var arcPreviewDraft = new CcBlock { Kind = 2, X = Given(0), Z = Given(-10), Radius = Given(5) };
var arcPreview = MobilePreview.Calculate(zero, 1, arcPreviewDraft);
Check(arcPreview != null && arcPreview.Value.Arc.I.State == 2 && arcPreview.Value.Arc.K.State == 2 &&
      Math.Abs(arcPreview.Value.Arc.K.Value + 5) < 1e-9 && arcPreview.Value.Radius.State == 1,
    "Предпросмотр дуги: центр I/K вычислен, радиус остался заданным");
Check(MobilePreview.Calculate(zero, 1, new CcBlock { Kind = 2, Radius = Given(15) }) == null,
    "Предпросмотр дуги без данных конца не выдаёт решение");
