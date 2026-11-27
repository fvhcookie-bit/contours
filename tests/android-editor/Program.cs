using ContoursApp;

static CcField Given(double value) => new() { State = 1, Value = value };
static Task<int?> Unexpected(string title, string[] choices) => throw new Exception(title);
static void Check(bool ok, string message)
{
    if (!ok) throw new Exception(message);
    Console.WriteLine(message);
}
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
