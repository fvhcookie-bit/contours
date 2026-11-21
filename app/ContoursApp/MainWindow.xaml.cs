// Минимальный калькулятор контуров (W3.5 + W4): прямой code-behind без MVVM.
using System.Globalization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;

namespace ContoursApp;

public partial class MainWindow : Window
{
    private SafeContour contour;
    private int? editingIndex;  // номер блока в правке; null — обычное добавление

    public MainWindow() {
        InitializeComponent(); contour = new SafeContour(); Closed += (_, _) => contour.Dispose();
        PreviewKeyDown += Window_PreviewKeyDown;  // клавиатурные ускорители (W4)
        RefreshKindComboBox();
    }

    // Клавиатурные ускорители (кнопки сохранены): Enter — добавить блок или
    // сохранить правку (вкладка «Построение»); Ctrl+1..4 — тип блока;
    // Ctrl+N — новый контур; Esc — отмена правки.
    private void Window_PreviewKeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Enter && BuildTab.IsSelected) { e.Handled = true; AddBlock_Click(sender, e); return; }
        if (e.Key == Key.Escape && editingIndex != null) { e.Handled = true; CancelEdit(); return; }
        if (Keyboard.Modifiers == ModifierKeys.Control && e.Key == Key.N) { e.Handled = true; Clear_Click(sender, e); return; }
        if (Keyboard.Modifiers == ModifierKeys.Control && e.Key >= Key.D1 && e.Key <= Key.D4) {
            int index = e.Key - Key.D1;
            if (index < KindComboBox.Items.Count) { KindComboBox.SelectedIndex = index; e.Handled = true; }
        }
    }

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
        if (editingIndex != null) { ApplyEdit(); return; }
        AppendNew();
    }

    private void AppendNew()
    {
        if (!BuildBlockFromInputs(out CcBlock block)) return;
        int result = contour.Append(ref block);
        if (result == (int)CcAppendResult.Ok)
        {
            ResultText.Text = StatusMessage((CcStatus)contour.Status(contour.Size - 1));
            ClearInputFields();  // следующий блок вводится с чистыми полями
            RefreshLists(); RefreshKindComboBox();
        }
        else
        {
            ResultText.Text = AppendMessage((CcAppendResult)result);
            // При Ambiguous статус предыдущего блока менялся — список нужно обновить.
            if (result == (int)CcAppendResult.Ambiguous) RefreshLists();
        }
        FocusFirstField();
    }

    private bool BuildBlockFromInputs(out CcBlock block)
    {
        block = new CcBlock();
        if (KindComboBox.SelectedItem is not ComboBoxItem item) return false;
        string tag = (string)item.Tag; block.Kind = tag == "point" ? 0 : tag == "arc" ? 2 : 1;
        bool hasBase = TryGetBase(out double baseX, out double baseZ);
        TextBox? x = tag switch { "point" => XTextBox, "line" => LineXTextBox, "vline" => VLineXTextBox, "arc" => ArcXTextBox, _ => null };
        TextBox? z = tag switch { "point" => ZTextBox, "line" => LineZTextBox, "hline" => HLineZTextBox, "arc" => ArcZTextBox, _ => null };
        if (x != null && !TryCoordField(x, "X", baseX, hasBase, out block.X)) return false;
        if (z != null && !TryCoordField(z, "Z", baseZ, hasBase, out block.Z)) return false;

        // Предложение владельца (D-029): свободная линия с одной координатой и
        // без длины/углов — осевая линия: направление вдоль заданной координаты,
        // неизменяемая координата остаётся Unset (как у Г/В инструментов).
        if (tag == "line" && (block.X.State == 1) != (block.Z.State == 1) &&
            block.Line.Length.State == 0 && block.Line.A1.State == 0 && block.Line.A2.State == 0)
        {
            bool alongX = block.X.State == 1;  // задан только X → движение вдоль X
            block.Line.A1 = new CcField { Value = alongX ? 90 : 0, State = 1 };
            if (alongX) block.Z = new CcField { State = (int)CcFieldState.Unset };
            else block.X = new CcField { State = (int)CcFieldState.Unset };
            return true;
        }

        if (tag == "line") return TryField(LengthTextBox, "Длина", out block.Line.Length) && TryField(A1TextBox, "a1", out block.Line.A1) && TryField(A2TextBox, "a2", out block.Line.A2);
        if (tag == "hline" || tag == "vline") { TextBox length = tag == "hline" ? HLengthTextBox : VLengthTextBox; if (!TryField(length, "Длина", out block.Line.Length)) return false; block.Line.A1 = new CcField { Value = tag == "hline" ? 0 : 90, State = 1 }; if (tag == "hline") block.X = new CcField { State = (int)CcFieldState.Unset }; else block.Z = new CcField { State = (int)CcFieldState.Unset }; return true; }
        if (tag == "arc") { if (!TryField(RadiusTextBox, "Радиус", out block.Radius) || !TryField(ITextBox, "I", out block.Arc.I) || !TryField(KTextBox, "K", out block.Arc.K) || !TryField(B1TextBox, "b1", out block.Arc.B1) || !TryField(B2TextBox, "b2", out block.Arc.B2)) return false; block.Arc.Direction = DirectionComboBox.SelectedIndex; }
        return true;
    }

    // Базовая точка для приращений ++N/--N (D-027): конец последнего решённого
    // блока при добавлении или начало правимого блока при правке.
    private bool TryGetBase(out double baseX, out double baseZ)
    {
        baseX = 0; baseZ = 0;
        if (editingIndex != null)
        {
            if (editingIndex.Value == 0) return false;
            CcPoint start = contour.Start(editingIndex.Value);
            baseX = start.X; baseZ = start.Z; return true;
        }
        if (contour.Size > 0 && contour.Status(contour.Size - 1) == (int)CcStatus.Solved)
        {
            CcBlock last = contour.Block(contour.Size - 1);
            CcPoint start = contour.Start(contour.Size - 1);
            // У Г/В линий неизменяемая координата хранится как Unset — берём её из начала блока.
            baseX = last.X.State == 0 ? start.X : last.X.Value;
            baseZ = last.Z.State == 0 ? start.Z : last.Z.Value;
            return true;
        }
        return false;
    }

    // Поле координаты X/Z: число без префикса — абсолютное значение; ++N / --N —
    // приращение от базовой точки (D-027). Ядро получает только абсолютное значение.
    private bool TryCoordField(TextBox box, string name, double baseValue, bool hasBase, out CcField field)
    {
        field = new CcField();
        string text = box.Text.Trim();
        if (!text.StartsWith("++") && !text.StartsWith("--")) return TryField(box, name, out field);
        if (!hasBase) { ResultText.Text = "Приращение ++/-- недоступно: нет базовой точки (это первый блок или предыдущий не решён)."; box.Focus(); return false; }
        if (!double.TryParse(text.Substring(2), NumberStyles.Float, CultureInfo.InvariantCulture, out double delta))
        { ResultText.Text = "После ++ или -- должно быть число, например ++5 или --2.5."; box.Focus(); return false; }
        double value = text.StartsWith("++") ? baseValue + delta : baseValue - delta;
        field = new CcField { Value = value, State = 1 };
        return true;
    }

    private bool TryField(TextBox box, string name, out CcField field) { field = new CcField(); if (string.IsNullOrWhiteSpace(box.Text)) return true; if (!double.TryParse(box.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out double value)) { ResultText.Text = $"Поле «{name}» должно содержать число с точкой."; box.Focus(); return false; } field = new CcField { Value = value, State = 1 }; return true; }

    // --- Правка блока: цепочка пересобирается во временном контуре; при отказе
    // --- хотя бы одного блока правка не применяется, старая цепочка остаётся.

    private void EditBlock_Click(object sender, RoutedEventArgs e)
    {
        if (BlocksList.SelectedItem == null) { ResultText.Text = "Выберите блок в списке слева (или двойной клик по строке)."; return; }
        StartEdit(BlocksList.SelectedIndex);
    }

    private void BlocksList_DoubleClick(object sender, MouseButtonEventArgs e)
    {
        if (BlocksList.SelectedIndex >= 0) StartEdit(BlocksList.SelectedIndex);
    }

    private void StartEdit(int index)
    {
        editingIndex = index;
        EditButton.IsEnabled = false;
        AddButton.Content = "Сохранить правку (блок №" + (index + 1) + ")";
        LoadBlockToInputs(contour.Block(index));
        ResultText.Text = "Правка блока №" + (index + 1) + ": измените поля → «Сохранить правку» или Enter; Esc — отмена.";
        FocusFirstField();
    }

    private void ApplyEdit()
    {
        if (editingIndex == null) return;
        int index = editingIndex.Value;
        if (!BuildBlockFromInputs(out CcBlock edited)) return;
        SafeContour temp = new SafeContour();
        for (int k = 0; k < contour.Size; k++)
        {
            CcBlock block = contour.Block(k);
            if (k == index) block = edited;
            int result = temp.Append(ref block);
            if (result != (int)CcAppendResult.Ok)
            {
                temp.Dispose();
                ResultText.Text = "Правка не применена (цепочка без изменений): при пересчёте блок №" + (k + 1) + " не добавился. " + AppendMessage((CcAppendResult)result);
                return;
            }
        }
        contour.Dispose();
        contour = temp;
        ExitEditMode();
        ClearInputFields();
        RefreshLists(); RefreshKindComboBox();
        ResultText.Text = "Правка применена: блок №" + (index + 1) + " изменён, цепочка пересчитана.";
        FocusFirstField();
    }

    private void CancelEdit()
    {
        ExitEditMode();
        ClearInputFields();
        ResultText.Text = "Правка отменена.";
        FocusFirstField();
    }

    private void ExitEditMode()
    {
        editingIndex = null;
        AddButton.Content = "Добавить блок";
        EditButton.IsEnabled = true;
    }

    private void LoadBlockToInputs(CcBlock b)
    {
        // Наблюдение владельца 11: в поля правки загружаются только явно
        // заданные (Given) значения. Вычисленные (Computed) и незаданные
        // (Unset) остаются пустыми — при сохранении решатель пересчитает их
        // заново, и правка других полей (длины/углов) влияет на результат.
        string tag = "line";
        if (b.Kind == (int)CcKind.Point) tag = "point";
        else if (b.Kind == (int)CcKind.Arc) tag = "arc";
        // Г/В линия опознаётся по неизменяемой координате (Unset) и фиксированному a1.
        else if (b.X.State == 0 && b.Line.A1.State == 1 && Math.Abs(b.Line.A1.Value) < 1e-9) tag = "hline";
        else if (b.Z.State == 0 && b.Line.A1.State == 1 && Math.Abs(b.Line.A1.Value - 90.0) < 1e-9) tag = "vline";
        SelectKindByTag(tag);
        switch (tag)
        {
            case "point":
                XTextBox.Text = FieldTextGiven(b.X); ZTextBox.Text = FieldTextGiven(b.Z); break;
            case "line":
                LineXTextBox.Text = FieldTextGiven(b.X); LineZTextBox.Text = FieldTextGiven(b.Z);
                LengthTextBox.Text = FieldTextGiven(b.Line.Length); A1TextBox.Text = FieldTextGiven(b.Line.A1); A2TextBox.Text = FieldTextGiven(b.Line.A2); break;
            case "hline":
                HLineZTextBox.Text = FieldTextGiven(b.Z); HLengthTextBox.Text = FieldTextGiven(b.Line.Length); break;
            case "vline":
                VLineXTextBox.Text = FieldTextGiven(b.X); VLengthTextBox.Text = FieldTextGiven(b.Line.Length); break;
            case "arc":
                ArcXTextBox.Text = FieldTextGiven(b.X); ArcZTextBox.Text = FieldTextGiven(b.Z);
                RadiusTextBox.Text = FieldTextGiven(b.Radius); ITextBox.Text = FieldTextGiven(b.Arc.I); KTextBox.Text = FieldTextGiven(b.Arc.K);
                B1TextBox.Text = FieldTextGiven(b.Arc.B1); B2TextBox.Text = FieldTextGiven(b.Arc.B2);
                DirectionComboBox.SelectedIndex = b.Arc.Direction; break;
        }
    }

    private void SelectKindByTag(string tag)
    {
        for (int i = 0; i < KindComboBox.Items.Count; i++)
            if (KindComboBox.Items[i] is ComboBoxItem item && (string)item.Tag == tag) { KindComboBox.SelectedIndex = i; return; }
    }

    private static string FieldText(CcField f) => f.State == 0 ? string.Empty : f.Value.ToString("G", CultureInfo.InvariantCulture);

    // Текст для поля правки: только явно заданное значение (Given);
    // вычисленное или незаданное — пустая строка (пересчитается при сохранении).
    private static string FieldTextGiven(CcField f) => f.State == 1 ? f.Value.ToString("G", CultureInfo.InvariantCulture) : string.Empty;

    private void RefreshLists() { BlocksList.Items.Clear(); for (int i = 0; i < contour.Size; i++) { CcBlock b = contour.Block(i); BlocksList.Items.Add(new { Number = i + 1, Kind = ((CcKind)b.Kind).ToString(), Status = StatusWord((CcStatus)contour.Status(i)), X = Format(b.X), Z = Format(b.Z) }); } List<string> lines = new(); for (int i = 0; i < contour.OutputCount; i++) lines.Add(contour.OutputLine(i)); OutputTextBox.Text = string.Join(Environment.NewLine, lines); }

    private void Clear_Click(object sender, RoutedEventArgs e) {
        ExitEditMode();
        contour.Clear(); RefreshLists(); RefreshKindComboBox(); FocusFirstField();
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

    private void ClearInputFields()
    {
        foreach (string name in new[] { "PointFields", "LineFreeFields", "LineHFields", "LineVFields", "ArcFields" })
            if (FindName(name) is StackPanel panel)
                foreach (var tb in FindVisualChildren<TextBox>(panel)) tb.Clear();
    }

    // Фокус в первое поле ввода текущего типа блока (keyboard-only: после
    // добавления или очистки пользователь сразу вводит следующий блок).
    private void FocusFirstField()
    {
        if (KindComboBox.SelectedItem is not ComboBoxItem item) return;
        var tag = (string)item.Tag;
        TextBox? target = tag switch
        {
            "point" => XTextBox,
            "line" => LineXTextBox,
            "hline" => HLineZTextBox,
            "vline" => VLineXTextBox,
            "arc" => ArcXTextBox,
            _ => null
        };
        target?.Focus();
    }

    private static string Format(CcField f) => f.State == 0 ? "—" : f.Value.ToString("G", CultureInfo.InvariantCulture);
    private static string StatusWord(CcStatus s) => s switch { CcStatus.Solved => "решён", CcStatus.Multiple => "несколько решений", CcStatus.Underdetermined => "мало данных", _ => "противоречие" };
    private static string StatusMessage(CcStatus s) => s switch { CcStatus.Solved => "Добавлено. Блок решён.", CcStatus.Underdetermined => "Добавлено. Данных мало — блок будет доопределён следующим шагом.", CcStatus.Multiple => "Добавлено. Несколько решений — уточните ввод (например, измените радиус/длину).", _ => "Противоречивые данные: решения нет. Блок не добавлен." };
    private static string AppendMessage(CcAppendResult r) => r switch { CcAppendResult.Empty => "Контур начинается с точки.", CcAppendResult.Ambiguous => "Точка соединения неоднозначна: предыдущий блок имеет два варианта. Уточните ввод предыдущего или нового блока. Новый блок не добавлен.", CcAppendResult.UnresolvedPrevious => "Предыдущий блок не удаётся доопределить этим блоком. Новый блок не добавлен. Измените предыдущий или введите блок с явной конечной точкой.", CcAppendResult.Contradiction => "Противоречивые данные: решения нет. Блок не добавлен.", _ => "Ошибка добавления." };
}
