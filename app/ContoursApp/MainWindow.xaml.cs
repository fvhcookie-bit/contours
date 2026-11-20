// Минимальный калькулятор контуров W3: простой code-behind без MVVM.
using System.Globalization;
using System.Windows;
using System.Windows.Controls;

namespace ContoursApp;

public partial class MainWindow : Window
{
    private readonly SafeContour contour;
    public MainWindow() { InitializeComponent(); contour = new SafeContour(); Closed += (_, _) => contour.Dispose(); }

    private void Kind_Changed(object sender, SelectionChangedEventArgs e)
    {
        if (LineFields == null || ArcFields == null) return;
        LineFields.Visibility = KindComboBox.SelectedIndex == 1 ? Visibility.Visible : Visibility.Collapsed;
        ArcFields.Visibility = KindComboBox.SelectedIndex == 2 ? Visibility.Visible : Visibility.Collapsed;
    }

    private void AddBlock_Click(object sender, RoutedEventArgs e)
    {
        if (!TryBuildBlock(out CcBlock block)) return;
        int result = contour.Append(ref block);
        if (result == (int)CcAppendResult.Ok) { ResultText.Text = StatusMessage((CcStatus)contour.Status(contour.Size - 1)); RefreshLists(); }
        else
        {
            ResultText.Text = AppendMessage((CcAppendResult)result);
            // При Ambiguous статус предыдущего блока менялся (Underdetermined →
            // Multiple) — список нужно обновить, иначе покажет устаревшее состояние.
            if (result == (int)CcAppendResult.Ambiguous) RefreshLists();
        }
    }

    private bool TryBuildBlock(out CcBlock block)
    {
        block = new CcBlock { Kind = KindComboBox.SelectedIndex };
        if (!TryField(XTextBox, "X", out block.X) || !TryField(ZTextBox, "Z", out block.Z)) return false;
        if (block.Kind == 1) return TryField(LengthTextBox, "Длина", out block.Line.Length) && TryField(A1TextBox, "a1", out block.Line.A1) && TryField(A2TextBox, "a2", out block.Line.A2);
        if (block.Kind == 2)
        {
            if (!TryField(RadiusTextBox, "Радиус", out block.Radius) || !TryField(ITextBox, "I", out block.Arc.I) || !TryField(KTextBox, "K", out block.Arc.K) || !TryField(B1TextBox, "b1", out block.Arc.B1) || !TryField(B2TextBox, "b2", out block.Arc.B2)) return false;
            block.Arc.Direction = DirectionComboBox.SelectedIndex;
        }
        return true;
    }

    private bool TryField(TextBox box, string name, out CcField field)
    {
        field = new CcField { State = (int)CcFieldState.Unset };
        if (string.IsNullOrWhiteSpace(box.Text)) return true;
        if (!double.TryParse(box.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out double value)) { ResultText.Text = $"Поле «{name}» должно содержать число с точкой."; return false; }
        field = new CcField { Value = value, State = (int)CcFieldState.Given }; return true;
    }

    private void RefreshLists()
    {
        BlocksList.Items.Clear();
        for (int i = 0; i < contour.Size; i++) { CcBlock block = contour.Block(i); string kind = ((CcKind)block.Kind) switch { CcKind.Point => "точка", CcKind.Line => "линия", _ => "дуга" }; BlocksList.Items.Add($"{i + 1}: {kind}, {StatusWord((CcStatus)contour.Status(i))}, X={Format(block.X)}, Z={Format(block.Z)}"); }
        List<string> lines = new(); for (int i = 0; i < contour.OutputCount; i++) lines.Add(contour.OutputLine(i)); OutputTextBox.Text = string.Join(Environment.NewLine, lines);
    }

    private void Clear_Click(object sender, RoutedEventArgs e) { contour.Clear(); BlocksList.Items.Clear(); OutputTextBox.Clear(); ResultText.Text = "Контур очищен."; }
    private static string Format(CcField field) => field.State == 0 ? "—" : field.Value.ToString("G", CultureInfo.InvariantCulture);
    private static string StatusWord(CcStatus status) => status switch { CcStatus.Solved => "решён", CcStatus.Multiple => "несколько решений", CcStatus.Underdetermined => "мало данных", _ => "противоречие" };
    private static string StatusMessage(CcStatus status) => status switch { CcStatus.Solved => "Добавлено. Блок решён.", CcStatus.Underdetermined => "Добавлено. Данных мало — блок будет доопределён следующим шагом.", CcStatus.Multiple => "Добавлено. Несколько решений — уточните ввод (например, измените радиус/длину).", _ => "Противоречивые данные: решения нет. Блок не добавлен." };
    private static string AppendMessage(CcAppendResult result) => result switch { CcAppendResult.Empty => "Контур начинается с точки.", CcAppendResult.Ambiguous => "Точка соединения неоднозначна: предыдущий блок имеет два варианта. Уточните ввод предыдущего или нового блока. Новый блок не добавлен.", CcAppendResult.UnresolvedPrevious => "Предыдущий блок не удаётся доопределить этим блоком. Новый блок не добавлен. Измените предыдущий или введите блок с явной конечной точкой.", CcAppendResult.Contradiction => "Противоречивые данные: решения нет. Блок не добавлен.", _ => "Ошибка добавления." };
}
