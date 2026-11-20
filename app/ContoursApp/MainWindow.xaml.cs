// Минимальный калькулятор контуров W3.5: прямой code-behind без MVVM.
using System.Globalization;
using System.Windows;
using System.Windows.Controls;

namespace ContoursApp;

public partial class MainWindow : Window
{
    private readonly SafeContour contour;
    public MainWindow() { InitializeComponent(); contour = new SafeContour(); Closed += (_, _) => contour.Dispose(); RefreshKindComboBox(); }

    private void RefreshKindComboBox()
    {
        KindComboBox.Items.Clear();
        if (contour.Size == 0) KindComboBox.Items.Add(new ComboBoxItem { Content = "Точка", Tag = "point" });
        else { KindComboBox.Items.Add(new ComboBoxItem { Content = "Линия", Tag = "line" }); KindComboBox.Items.Add(new ComboBoxItem { Content = "Линия горизонтальная", Tag = "hline" }); KindComboBox.Items.Add(new ComboBoxItem { Content = "Линия вертикальная", Tag = "vline" }); KindComboBox.Items.Add(new ComboBoxItem { Content = "Дуга", Tag = "arc" }); }
        KindComboBox.SelectedIndex = 0;
    }

    private void Kind_Changed(object sender, SelectionChangedEventArgs e)
    {
        if (PointFields == null || KindComboBox.SelectedItem is not ComboBoxItem item) return;
        string tag = (string)item.Tag;
        PointFields.Visibility = tag == "point" ? Visibility.Visible : Visibility.Collapsed;
        LineFreeFields.Visibility = tag == "line" ? Visibility.Visible : Visibility.Collapsed;
        LineHFields.Visibility = tag == "hline" ? Visibility.Visible : Visibility.Collapsed;
        LineVFields.Visibility = tag == "vline" ? Visibility.Visible : Visibility.Collapsed;
        ArcFields.Visibility = tag == "arc" ? Visibility.Visible : Visibility.Collapsed;
    }

    private void AddBlock_Click(object sender, RoutedEventArgs e)
    {
        if (!BuildBlockFromInputs(out CcBlock block)) return;
        int result = contour.Append(ref block);
        if (result == (int)CcAppendResult.Ok) { ResultText.Text = StatusMessage((CcStatus)contour.Status(contour.Size - 1)); RefreshLists(); RefreshKindComboBox(); }
        else { ResultText.Text = AppendMessage((CcAppendResult)result); if (result == (int)CcAppendResult.Ambiguous) RefreshLists(); }
    }

    private bool BuildBlockFromInputs(out CcBlock block)
    {
        block = new CcBlock();
        if (KindComboBox.SelectedItem is not ComboBoxItem item) return false;
        string tag = (string)item.Tag; block.Kind = tag == "point" ? 0 : tag == "arc" ? 2 : 1;
        TextBox? x = tag switch { "point" => XTextBox, "line" => LineXTextBox, "hline" => HLineXTextBox, "arc" => ArcXTextBox, _ => null };
        TextBox? z = tag switch { "point" => ZTextBox, "line" => LineZTextBox, "vline" => VLineZTextBox, "arc" => ArcZTextBox, _ => null };
        if (x != null && !TryField(x, "X", out block.X)) return false;
        if (z != null && !TryField(z, "Z", out block.Z)) return false;
        if (tag == "line") return TryField(LengthTextBox, "Длина", out block.Line.Length) && TryField(A1TextBox, "a1", out block.Line.A1) && TryField(A2TextBox, "a2", out block.Line.A2);
        if (tag == "hline" || tag == "vline") { TextBox length = tag == "hline" ? HLengthTextBox : VLengthTextBox; if (!TryField(length, "Длина", out block.Line.Length)) return false; block.Line.A1 = new CcField { Value = tag == "hline" ? 90 : 0, State = 1 }; if (tag == "hline") block.Z = new CcField { State = (int)CcFieldState.Unset }; else block.X = new CcField { State = (int)CcFieldState.Unset }; return true; }
        if (tag == "arc") { if (!TryField(RadiusTextBox, "Радиус", out block.Radius) || !TryField(ITextBox, "I", out block.Arc.I) || !TryField(KTextBox, "K", out block.Arc.K) || !TryField(B1TextBox, "b1", out block.Arc.B1) || !TryField(B2TextBox, "b2", out block.Arc.B2)) return false; block.Arc.Direction = DirectionComboBox.SelectedIndex; }
        return true;
    }

    private bool TryField(TextBox box, string name, out CcField field) { field = new CcField(); if (string.IsNullOrWhiteSpace(box.Text)) return true; if (!double.TryParse(box.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out double value)) { ResultText.Text = $"Поле «{name}» должно содержать число с точкой."; return false; } field = new CcField { Value = value, State = 1 }; return true; }
    private void RefreshLists() { BlocksList.Items.Clear(); for (int i = 0; i < contour.Size; i++) { CcBlock b = contour.Block(i); BlocksList.Items.Add(new { Number = i + 1, Kind = ((CcKind)b.Kind).ToString(), Status = StatusWord((CcStatus)contour.Status(i)), X = Format(b.X), Z = Format(b.Z) }); } List<string> lines = new(); for (int i = 0; i < contour.OutputCount; i++) lines.Add(contour.OutputLine(i)); OutputTextBox.Text = string.Join(Environment.NewLine, lines); }
    private void Clear_Click(object sender, RoutedEventArgs e) {
        contour.Clear(); RefreshLists(); RefreshKindComboBox();
        foreach (var tb in FindVisualChildren<TextBox>(this)) tb.Clear();
        ResultText.Text = "Контур очищен.";  // находка З5: поля ввода тоже очищаются
    }

    private static System.Collections.Generic.IEnumerable<T> FindVisualChildren<T>(DependencyObject root) where T : DependencyObject {
        for (int i = 0; i < System.Windows.Media.VisualTreeHelper.GetChildrenCount(root); i++) {
            var child = System.Windows.Media.VisualTreeHelper.GetChild(root, i);
            if (child is T typed) yield return typed;
            foreach (var sub in FindVisualChildren<T>(child)) yield return sub;
        }
    }
    private static string Format(CcField f) => f.State == 0 ? "—" : f.Value.ToString("G", CultureInfo.InvariantCulture);
    private static string StatusWord(CcStatus s) => s switch { CcStatus.Solved => "решён", CcStatus.Multiple => "несколько решений", CcStatus.Underdetermined => "мало данных", _ => "противоречие" };
    private static string StatusMessage(CcStatus s) => s switch { CcStatus.Solved => "Добавлено. Блок решён.", CcStatus.Underdetermined => "Добавлено. Данных мало — блок будет доопределён следующим шагом.", CcStatus.Multiple => "Добавлено. Несколько решений — уточните ввод (например, измените радиус/длину).", _ => "Противоречивые данные: решения нет. Блок не добавлен." };
    private static string AppendMessage(CcAppendResult r) => r switch { CcAppendResult.Empty => "Контур начинается с точки.", CcAppendResult.Ambiguous => "Точка соединения неоднозначна: предыдущий блок имеет два варианта. Уточните ввод предыдущего или нового блока. Новый блок не добавлен.", CcAppendResult.UnresolvedPrevious => "Предыдущий блок не удаётся доопределить этим блоком. Новый блок не добавлен. Измените предыдущий или введите блок с явной конечной точкой.", CcAppendResult.Contradiction => "Противоречивые данные: решения нет. Блок не добавлен.", _ => "Ошибка добавления." };
}
