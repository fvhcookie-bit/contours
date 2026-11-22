// Минимальный калькулятор контуров (W3.5 + W4): прямой code-behind без MVVM.
using System.Globalization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Collections.Generic;

namespace ContoursApp;

public partial class MainWindow : Window
{
    private SafeContour contour;
    private int? editingIndex;   // номер блока в правке; null — обычное добавление
    private bool previewRunning; // защита от рекурсии: автозаполнение само вызывает TextChanged
    private bool dmsSyncing;     // защита от повторного срабатывания при синхронизации галочек
    private readonly Dictionary<int, int> chosenVariantByIndex = new();
    private int? pendingAlternativeIndex;
    private int pendingAlternativeWhich0;
    private bool pendingAppendAfterChoice;

    // Все поля ввода по именам: Collapsed-панели не входят в визуальное дерево,
    // поэтому обход FindVisualChildren их не видит — работаем через FindName.
    private static readonly string[] InputBoxNames =
    {
        "XTextBox", "ZTextBox",
        "LineXTextBox", "LineZTextBox", "LengthTextBox", "A1TextBox", "A2TextBox",
        "HLineZTextBox", "HLengthTextBox",
        "VLineXTextBox", "VLengthTextBox",
        "ArcXTextBox", "ArcZTextBox", "RadiusTextBox", "ITextBox", "KTextBox", "B1TextBox", "B2TextBox",
        "A1DTextBox", "A1MTextBox", "A1STextBox",
        "A2DTextBox", "A2MTextBox", "A2STextBox",
        "B1DTextBox", "B1MTextBox", "B1STextBox",
        "B2DTextBox", "B2MTextBox", "B2STextBox",
    };
    private static readonly string[] AnglePrefixes = { "A1", "A2", "B1", "B2" };

    public MainWindow() {
        InitializeComponent(); contour = new SafeContour(); Closed += (_, _) => contour.Dispose();
        PreviewKeyDown += Window_PreviewKeyDown;  // клавиатурные ускорители (W4)
        HookPreviewSources();
        RefreshKindComboBox();
    }

    // Живой предпросмотр (D-029): пересчёт пустых полей при любом изменении ввода.
    private void HookPreviewSources()
    {
        foreach (string name in InputBoxNames)
            if (FindName(name) is TextBox box)
            {
                box.TextChanged += (_, _) => { HideAlternativePanel(); RefreshPreview(); };
                box.GotKeyboardFocus += Input_GotKeyboardFocus;
            }
        DirectionComboBox.SelectionChanged += (_, _) => RefreshPreview();
    }

    // Находка владельца: при работе хоткеями текст поля иногда оказывался
    // выделен целиком (WPF выделяет всё содержимое при получении фокуса с
    // клавиатуры). Снимаем такое выделение (курсор в конец); серые
    // (вычисленные) поля фокус не принимают — фокус уходит в первое
    // доступное поле. Клик мышью и Ctrl+A пользователя не трогаем:
    // обработчик срабатывает только при смене фокуса.
    private void Input_GotKeyboardFocus(object sender, KeyboardFocusChangedEventArgs e)
    {
        if (sender is not TextBox box) return;
        if (box.IsReadOnly) { FocusFirstField(); return; }
        if (box.Text.Length > 0 && box.SelectionLength == box.Text.Length)
            box.Select(box.Text.Length, 0);
    }

    // Если фокус остался в сером (read-only) поле после пересчёта — уводим
    // его в первое доступное поле: ввод в серое поле всё равно не работает.
    private void EnsureFocusEditable()
    {
        if (Keyboard.FocusedElement is TextBox box && box.IsReadOnly) FocusFirstField();
    }

    // Клавиатурные ускорители (кнопки сохранены): Enter — добавить блок или
    // сохранить правку (вкладка «Построение»); Ctrl+1..4 — тип блока;
    // Ctrl+D — режим углов; Ctrl+R — направление дуги; Ctrl+N — новый контур;
    // Esc — отмена правки.
    private void Window_PreviewKeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Enter && BuildTab.IsSelected)
        {
            e.Handled = true;
            if (AlternativePanel.Visibility == Visibility.Visible) { ChooseAlternative(pendingAlternativeWhich0); return; }
            AddBlock_Click(sender, e); return;
        }
        if (e.Key == Key.Escape && AlternativePanel.Visibility == Visibility.Visible) { e.Handled = true; HideAlternativePanel(); return; }
        if (e.Key == Key.Escape && editingIndex != null) { e.Handled = true; CancelEdit(); return; }
        if (Keyboard.Modifiers == ModifierKeys.Control && e.Key == Key.D && BuildTab.IsSelected)
        { e.Handled = true; DmsModeCheckBox.IsChecked = !DmsMode; return; }
        if (Keyboard.Modifiers == ModifierKeys.Control && e.Key == Key.R && BuildTab.IsSelected)
        {
            e.Handled = true;
            // Направление дуги важно только на дуге — на прочих типах Ctrl+R безвреден.
            if (ArcFields.Visibility == Visibility.Visible)
                DirectionComboBox.SelectedIndex = DirectionComboBox.SelectedIndex == 0 ? 1 : 0;
            return;
        }
        if (Keyboard.Modifiers == ModifierKeys.Control && e.Key == Key.N) { e.Handled = true; Clear_Click(sender, e); return; }
        if (Keyboard.Modifiers == ModifierKeys.Control && e.Key >= Key.D1 && e.Key <= Key.D4) {
            int index = e.Key - Key.D1;
            if (index < KindComboBox.Items.Count) { KindComboBox.SelectedIndex = index; e.Handled = true; FocusFirstField(); }
        }
    }

    private void RefreshKindComboBox()
    {
        KindComboBox.Items.Clear();
        if (contour.Size == 0 || editingIndex == 0)
            KindComboBox.Items.Add(new ComboBoxItem { Content = "Точка", Tag = "point" });
        if (contour.Size > 0)
        {
            KindComboBox.Items.Add(new ComboBoxItem { Content = "Линия", Tag = "line" });
            KindComboBox.Items.Add(new ComboBoxItem { Content = "Линия горизонтальная", Tag = "hline" });
            KindComboBox.Items.Add(new ComboBoxItem { Content = "Линия вертикальная", Tag = "vline" });
            KindComboBox.Items.Add(new ComboBoxItem { Content = "Дуга", Tag = "arc" });
        }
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
        RefreshPreview();
    }

    // --- Режим углов: десятичные градусы или градусы-минуты-секунды (D-030).

    private void DmsMode_Changed(object sender, RoutedEventArgs e)
    {
        if (dmsSyncing || A1DecGroup == null || A1DmsGroup == null) return;
        // Две галочки (у линий и у дуг) — одно состояние; синхронизируем без рекурсии.
        dmsSyncing = true;
        previewRunning = true;
        try
        {
            bool dms = ((CheckBox)sender).IsChecked == true;
            if (DmsModeCheckBox.IsChecked != dms) DmsModeCheckBox.IsChecked = dms;
            if (DmsModeCheckBoxArc.IsChecked != dms) DmsModeCheckBoxArc.IsChecked = dms;
            SetAngleGroupsVisibility(dms);
            ResetAutoFields();
            ConvertAngleInputs(dms);
        }
        finally { dmsSyncing = false; previewRunning = false; }
        RefreshPreview();
    }

    // Режим углов (галочка видимой панели; обе всегда синхронизированы).
    private bool DmsMode => DmsModeCheckBox.IsChecked == true;

    private void SetAngleGroupsVisibility(bool dms)
    {
        foreach (string prefix in AnglePrefixes)
        {
            ((StackPanel)FindName(prefix + "DecGroup")).Visibility = dms ? Visibility.Collapsed : Visibility.Visible;
            ((StackPanel)FindName(prefix + "DmsGroup")).Visibility = dms ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    // Переносит введённые углы между форматами при переключении режима:
    // десятичное поле ↔ три поля D/M/S. Серые (вычисленные) поля не переносятся —
    // предпросмотр пересчитает их в новом формате.
    private void ConvertAngleInputs(bool toDms)
    {
        foreach (string prefix in AnglePrefixes)
        {
            TextBox dec = (TextBox)FindName(prefix + "TextBox");
            TextBox d = (TextBox)FindName(prefix + "DTextBox");
            TextBox m = (TextBox)FindName(prefix + "MTextBox");
            TextBox s = (TextBox)FindName(prefix + "STextBox");
            if (dec.IsReadOnly || d.IsReadOnly) continue;
            if (toDms)
            {
                if (!double.TryParse(dec.Text.Trim(), NumberStyles.Float, CultureInfo.InvariantCulture, out double value)) continue;
                (double dd, int mm, double ss, bool neg) = SplitDms(value);
                d.Text = DmsDegreesText(dd, neg);
                m.Text = mm.ToString(CultureInfo.InvariantCulture);
                s.Text = ss.ToString("0.####", CultureInfo.InvariantCulture);
                dec.Clear();
            }
            else
            {
                if (!TryParseDms(d.Text, m.Text, s.Text, out double value)) continue;
                dec.Text = value.ToString("G", CultureInfo.InvariantCulture);
                d.Clear(); m.Clear(); s.Clear();
            }
        }
    }

    // Разбор трёх полей D/M/S: знак — в градусах; минуты и секунды 0…60.
    private static bool TryParseDms(string dText, string mText, string sText, out double value)
    {
        value = 0;
        if (dText.Length == 0 && mText.Length == 0 && sText.Length == 0) return false;
        double d = 0, m = 0, s = 0;
        bool negative = false;
        if (dText.Length > 0)
        {
            string t = dText.Trim();
            negative = t.StartsWith("-");  // −0°30′: знак нуля виден только в тексте
            if (!double.TryParse(t, NumberStyles.Float, CultureInfo.InvariantCulture, out d)) return false;
        }
        if (mText.Length > 0 && (!double.TryParse(mText.Trim(), NumberStyles.Float, CultureInfo.InvariantCulture, out m) || m < 0 || m >= 60)) return false;
        if (sText.Length > 0 && (!double.TryParse(sText.Trim(), NumberStyles.Float, CultureInfo.InvariantCulture, out s) || s < 0 || s >= 60)) return false;
        double magnitude = Math.Abs(d) + m / 60.0 + s / 3600.0;
        value = negative ? -magnitude : magnitude;
        return true;
    }

    private static (double Degrees, int Minutes, double Seconds, bool Negative) SplitDms(double value)
    {
        bool negative = value < 0;
        double abs = Math.Abs(value);
        double degrees = Math.Floor(abs);
        double minutesTotal = (abs - degrees) * 60.0;
        double minutes = Math.Floor(minutesTotal);
        double seconds = Math.Round((minutesTotal - minutes) * 60.0, 4);
        if (seconds >= 60.0) { seconds = 0; minutes++; }
        if (minutes >= 60.0) { minutes -= 60.0; degrees++; }
        return (negative ? -degrees : degrees, (int)minutes, seconds, negative);
    }

    private static string DmsDegreesText(double degrees, bool negative)
    {
        if (degrees == 0 && negative) return "-0";  // −0°30′: знак не теряется
        return degrees.ToString("0", CultureInfo.InvariantCulture);
    }

    private static bool IsEmpty(TextBox box) => string.IsNullOrWhiteSpace(box.Text);

    // Углы полностью не введены (в активном формате).
    private bool AngleInputEmpty(string prefix, bool dms)
    {
        if (!dms) return IsEmpty((TextBox)FindName(prefix + "TextBox"));
        return IsEmpty((TextBox)FindName(prefix + "DTextBox"))
            && IsEmpty((TextBox)FindName(prefix + "MTextBox"))
            && IsEmpty((TextBox)FindName(prefix + "STextBox"));
    }

    // Читает угол в активном формате → десятичные градусы для ядра (D-030).
    private bool TryAngleField(string prefix, bool silent, out CcField field)
    {
        field = new CcField();
        bool dms = DmsMode;
        if (dms)
        {
            TextBox d = (TextBox)FindName(prefix + "DTextBox");
            TextBox m = (TextBox)FindName(prefix + "MTextBox");
            TextBox s = (TextBox)FindName(prefix + "STextBox");
            if (d.IsReadOnly) return true;  // серое автозаполненное поле в блок не входит
            if (AngleInputEmpty(prefix, dms: true)) return true;
            if (!TryParseDms(d.Text.Trim(), m.Text.Trim(), s.Text.Trim(), out double value))
            {
                if (!silent) { ResultText.Text = $"Поле «{prefix}»: минуты и секунды — числа от 0 до 60; знак угла ставится в градусах."; d.Focus(); }
                return false;
            }
            field = new CcField { Value = value, State = 1 };
            return true;
        }

        TextBox dec = (TextBox)FindName(prefix + "TextBox");
        return TryField(dec, prefix, silent, out field);
    }

    // Заполняет поля угла при правке блока (только Given-значения) в активном формате.
    private void SetAngleInputs(string prefix, CcField f)
    {
        TextBox dec = (TextBox)FindName(prefix + "TextBox");
        TextBox d = (TextBox)FindName(prefix + "DTextBox");
        TextBox m = (TextBox)FindName(prefix + "MTextBox");
        TextBox s = (TextBox)FindName(prefix + "STextBox");
        if (f.State != 1) { dec.Clear(); d.Clear(); m.Clear(); s.Clear(); return; }
        if (DmsMode)
        {
            (double dd, int mm, double ss, bool neg) = SplitDms(f.Value);
            d.Text = DmsDegreesText(dd, neg);
            m.Text = mm.ToString(CultureInfo.InvariantCulture);
            s.Text = ss.ToString("0.####", CultureInfo.InvariantCulture);
        }
        else dec.Text = FieldTextGiven(f);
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
            if (contour.Status(contour.Size - 1) == (int)CcStatus.Multiple)
            {
                ShowAlternativePanel(contour.Size - 1, pendingAppend: false);
                RefreshLists();
                return;
            }
            ResultText.Text = StatusMessage((CcStatus)contour.Status(contour.Size - 1));
            ClearInputFields();  // следующий блок вводится с чистыми полями
            RefreshLists(); RefreshKindComboBox();
        }
        else
        {
            ResultText.Text = AppendMessage((CcAppendResult)result);
            // При Ambiguous статус предыдущего блока менялся — список нужно обновить.
            if (result == (int)CcAppendResult.Ambiguous)
            {
                ShowAlternativePanel(contour.Size - 1, pendingAppend: true);
                RefreshLists();
                return;
            }
        }
        FocusFirstField();
    }

    private void ShowAlternativePanel(int index, bool pendingAppend)
    {
        int count = contour.AlternativeCount(index);
        if (count != 2) { HideAlternativePanel(); return; }
        CcPoint first = contour.Alternative(index, 0);
        CcPoint second = contour.Alternative(index, 1);
        int preferred = -1;
        if (index > 0) preferred = SafeContour.TurningPreferred(contour.Start(index), contour.Angle(index - 1), first, second);
        pendingAlternativeIndex = index;
        pendingAppendAfterChoice = pendingAppend;
        pendingAlternativeWhich0 = preferred == 1 ? 1 : 0;
        CcPoint shown0 = pendingAlternativeWhich0 == 0 ? first : second;
        CcPoint shown1 = pendingAlternativeWhich0 == 0 ? second : first;
        AlternativeButton0.Content = $"Вариант 1: X{Format(new CcField { Value = shown0.X, State = 2 }, true)} Z{Format(new CcField { Value = shown0.Z, State = 2 })}";
        AlternativeButton1.Content = $"Вариант 2: X{Format(new CcField { Value = shown1.X, State = 2 }, true)} Z{Format(new CcField { Value = shown1.Z, State = 2 })}";
        AlternativeButton0.Tag = pendingAlternativeWhich0;
        AlternativeButton1.Tag = 1 - pendingAlternativeWhich0;
        AlternativePanel.Visibility = Visibility.Visible;
        ResultText.Text = "Выберите один из двух вариантов. Enter — первый вариант, Esc — отмена.";
        AlternativeButton0.Focus();
    }

    private void HideAlternativePanel()
    {
        AlternativePanel.Visibility = Visibility.Collapsed;
        pendingAlternativeIndex = null;
    }

    private void AlternativeButton_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button button && button.Tag is int which) ChooseAlternative(which);
    }

    private void ChooseAlternative(int which)
    {
        if (pendingAlternativeIndex is not int index) return;
        CcPoint selected = contour.Alternative(index, which);
        if (!contour.ResolveAlternative(index, which))
        {
            HideAlternativePanel();
            ResultText.Text = "Не удалось применить выбранный вариант; контур не изменён.";
            return;
        }
        chosenVariantByIndex[index] = which;
        bool retryAppend = pendingAppendAfterChoice;
        HideAlternativePanel();
        int selectedLabel = which == pendingAlternativeWhich0 ? 1 : 2;
        ResultText.Text = $"Выбран вариант {selectedLabel}: X{Format(new CcField { Value = selected.X, State = 2 }, true)} Z{Format(new CcField { Value = selected.Z, State = 2 })} (продолжает движение).";
        if (retryAppend)
        {
            if (!BuildBlockFromInputs(out CcBlock block, silent: true))
            {
                ResultText.Text += " Новый блок не добавлен: проверьте введённые поля.";
                RefreshLists();
                return;
            }
            int result = contour.Append(ref block);
            if (result != (int)CcAppendResult.Ok)
            {
                ResultText.Text += " Новый блок не добавлен: " + AppendMessage((CcAppendResult)result);
                RefreshLists();
                return;
            }
            ClearInputFields();
            RefreshLists(); RefreshKindComboBox();
        }
        else
        {
            ClearInputFields();
            RefreshLists();
            RefreshKindComboBox();
            FocusFirstField();
        }
    }

    private bool BuildBlockFromInputs(out CcBlock block) => BuildBlockFromInputs(out block, silent: false);

    private bool BuildBlockFromInputs(out CcBlock block, bool silent)
    {
        block = new CcBlock();
        if (KindComboBox.SelectedItem is not ComboBoxItem item) return false;
        string tag = (string)item.Tag; block.Kind = tag == "point" ? 0 : tag == "arc" ? 2 : 1;
        bool hasBase = TryGetBase(out double baseX, out double baseZ);
        bool dms = DmsMode;
        TextBox? x = tag switch { "point" => XTextBox, "line" => LineXTextBox, "vline" => VLineXTextBox, "arc" => ArcXTextBox, _ => null };
        TextBox? z = tag switch { "point" => ZTextBox, "line" => LineZTextBox, "hline" => HLineZTextBox, "arc" => ArcZTextBox, _ => null };
        if (x != null && !TryCoordField(x, "X", baseX, hasBase, silent, out block.X)) return false;
        if (z != null && !TryCoordField(z, "Z", baseZ, hasBase, silent, out block.Z)) return false;
        if (tag == "line") return TryField(LengthTextBox, "Длина", silent, out block.Line.Length) && TryAngleField("A1", silent, out block.Line.A1) && TryAngleField("A2", silent, out block.Line.A2);
        if (tag == "hline" || tag == "vline")
        {
            TextBox length = tag == "hline" ? HLengthTextBox : VLengthTextBox;
            if (!TryField(length, "Длина", silent, out block.Line.Length)) return false;
            block.Line.A1 = new CcField { Value = tag == "hline" ? 0 : 90, State = 1 };
            // Неизменяемая координата подставляется явно из конца предыдущего
            // блока (D-029): конец считается как «отрезок до точки», точно.
            if (hasBase)
            {
                if (tag == "hline") block.X = GivenField(baseX); else block.Z = GivenField(baseZ);
            }
            return true;
        }
        if (tag == "arc")
        {
            if (!TryField(RadiusTextBox, "Радиус", silent, out block.Radius) || !TryField(ITextBox, "I", silent, out block.Arc.I) || !TryField(KTextBox, "K", silent, out block.Arc.K) ||
                !TryAngleField("B1", silent, out block.Arc.B1) || !TryAngleField("B2", silent, out block.Arc.B2)) return false;
            if (block.Arc.I.State == 1) block.Arc.I.Value /= 2.0; // I — диаметральная координата X у пользователя (D-036).
            block.Arc.Direction = DirectionComboBox.SelectedIndex;
        }
        return true;
    }

    private static CcField GivenField(double value) => new() { Value = value, State = 1 };

    // Базовая точка для приращений ++N/--N и подстановок (D-027, D-029): конец
    // последнего решённого блока при добавлении или начало правимого блока при правке.
    private bool TryGetBase(out double baseX, out double baseZ)
    {
        baseX = 0; baseZ = 0;
        int before = editingIndex ?? contour.Size;
        for (int index = before - 1; index >= 0; index--)
        {
            if (contour.Status(index) != (int)CcStatus.Solved) continue;
            CcBlock last = contour.Block(index);
            CcPoint start = contour.Start(index);
            // У Г/В линий неизменяемая координата хранится как Unset — берём её из начала блока.
            baseX = last.X.State == 0 ? start.X : last.X.Value;
            baseZ = last.Z.State == 0 ? start.Z : last.Z.Value;
            return true;
        }
        return false;
    }

    // Поле координаты X/Z: число без префикса — абсолютное значение; ++N / --N —
    // приращение от базовой точки (D-027). Серые (read-only) поля — вычисленные,
    // в построение блока не входят: ядро пересчитает их само.
    private bool TryCoordField(TextBox box, string name, double baseValue, bool hasBase, bool silent, out CcField field)
    {
        field = new CcField();
        if (box.IsReadOnly) return true;
        string text = box.Text.Trim();
        if (!text.StartsWith("++") && !text.StartsWith("--"))
        {
            if (!TryField(box, name, silent, out field)) return false;
            if (name == "X" && field.State == 1) field.Value /= 2.0;
            return true;
        }
        if (!hasBase) { if (!silent) { ResultText.Text = "Приращение ++/-- недоступно: нет базовой точки (это первый блок или предыдущий не решён)."; box.Focus(); } return false; }
        if (!double.TryParse(text.Substring(2), NumberStyles.Float, CultureInfo.InvariantCulture, out double delta))
        { if (!silent) { ResultText.Text = "После ++ или -- должно быть число, например ++5 или --2.5."; box.Focus(); } return false; }
        // База хранится ядром в радиусах; X-приращение вводится диаметром,
        // поэтому сначала переводим только приращение и прибавляем к базе.
        if (name == "X") delta /= 2.0;
        double value = text.StartsWith("++") ? baseValue + delta : baseValue - delta;
        field = new CcField { Value = value, State = 1 };
        return true;
    }

    private bool TryField(TextBox box, string name, bool silent, out CcField field)
    {
        field = new CcField();
        if (box.IsReadOnly) return true;  // серое автозаполненное поле в блок не входит
        if (string.IsNullOrWhiteSpace(box.Text)) return true;
        // «=» — запрос вычисления (D-032): поле свободно, значение будет
        // подставлено как Given после решения (ComputeRequestedFields).
        if (box.Text.Trim() == "=") return true;
        if (!double.TryParse(box.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out double value))
        { if (!silent) { ResultText.Text = $"Поле «{name}» должно содержать число с точкой."; box.Focus(); } return false; }
        field = new CcField { Value = value, State = 1 };
        return true;
    }

    // Список полей с «=» в активной панели (запрос вычисления → Given).
    private System.Collections.Generic.List<TextBox> ComputeRequestedBoxes()
    {
        var requested = new System.Collections.Generic.List<TextBox>();
        foreach (string name in InputBoxNames)
            if (FindName(name) is TextBox box && box.Visibility == Visibility.Visible &&
                !box.IsReadOnly && !IsEmpty(box) && box.Text.Trim() == "=")
                requested.Add(box);
        return requested;
    }

    // После успешного предпросмотра: поля с «=» получают вычисленное значение
    // как Given — обычный редактируемый ввод (D-032 семантика).
    private void ApplyComputeRequests(CcBlock b)
    {
        if (KindComboBox.SelectedItem is not ComboBoxItem item) return;
        string tag = (string)item.Tag;
        foreach (var box in ComputeRequestedBoxes())
        {
            foreach (var (candidate, field) in FieldBoxes(tag, b))
            {
                if (!ReferenceEquals(candidate, box) || field.State == 0) continue;
                previewRunning = true;
                try
                {
                    box.Text = FieldText(field, IsXBox(box));  // Given: белый, редактируемый
                }
                finally { previewRunning = false; }
                break;
            }
        }
    }

    // --- Живой предпросмотр (D-029): черновик блока добавляется во временный
    // --- контур; решённые значения показываются в пустых полях как серые
    // --- (read-only). До сохранения основной контур не меняется.

    private void RefreshPreview()
    {
        if (previewRunning) return;
        previewRunning = true;
        try
        {
            ResetAutoFields();
            if (!PanelHasInput()) return;
            if (!BuildBlockFromInputs(out CcBlock draft, silent: true)) return;
            bool singleCoordinateWithoutDirection = KindComboBox.SelectedItem is ComboBoxItem lineItem &&
                (string)lineItem.Tag == "line" &&
                ((draft.X.State != 0) != (draft.Z.State != 0)) &&
                IsEmpty(LengthTextBox) && AngleInputEmpty("A1", DmsMode) && AngleInputEmpty("A2", DmsMode);
            if (singleCoordinateWithoutDirection) return;
            SafeContour temp = new SafeContour();
            try
            {
                int replayCount = editingIndex ?? contour.Size;
                for (int k = 0; k < replayCount; k++)
                {
                    CcBlock existing = editingIndex != null ? contour.BlockGiven(k) : contour.Block(k);
                    int existingResult;
                    int retries = 0;
                    do
                    {
                        existingResult = temp.Append(ref existing);
                        if (existingResult != (int)CcAppendResult.Ambiguous || editingIndex == null || k == 0 || retries++ >= 3 || !ResolveForRebuild(temp, k - 1)) break;
                    } while (true);
                    if (existingResult != (int)CcAppendResult.Ok) return;
                    if (editingIndex != null && temp.Status(k) == (int)CcStatus.Multiple && !ResolveForRebuild(temp, k)) return;
                }
                int result = temp.Append(ref draft);
                if (result == (int)CcAppendResult.Ok)
                {
                    CcBlock solved = temp.Block(temp.Size - 1);
                    FillComputedFields(solved);
                    ApplyComputeRequests(solved);  // «=» → Given-текст (D-032)
                }
                else
                    ResultText.Text = AppendMessage((CcAppendResult)result);
            }
            finally { temp.Dispose(); }
        }
        finally { previewRunning = false; EnsureFocusEditable(); }
    }

    private void ResetAutoFields()
    {
        foreach (string name in InputBoxNames)
        {
            if (FindName(name) is not TextBox box || !box.IsReadOnly) continue;
            box.IsReadOnly = false;
            box.ClearValue(TextBox.BackgroundProperty);
            box.Clear();
        }
    }

    private void MarkComputed(TextBox box, string text)
    {
        box.Text = text;
        box.IsReadOnly = true;
        box.Background = System.Windows.Media.Brushes.Gainsboro;
    }

    private bool PanelHasInput()
    {
        foreach (string name in InputBoxNames)
        {
            if (FindName(name) is not TextBox box) continue;
            if (box.Visibility == Visibility.Visible && !box.IsReadOnly && !IsEmpty(box)) return true;
        }
        return false;
    }

    // Заполняет пустые доступные поля решёнными значениями черновика.
    private void FillComputedFields(CcBlock b)
    {
        if (KindComboBox.SelectedItem is not ComboBoxItem item) return;
        string tag = (string)item.Tag;
        // Группы °/′/″, которые пользователь вводит прямо сейчас (любое поле
        // непусто): их остальные поля не заполняются серым — иначе ввод
        // градусов блокировал бы минуты и секунды (находка владельца).
        var activeGroups = new System.Collections.Generic.HashSet<string>();
        if (DmsMode)
            foreach (string prefix in AnglePrefixes)
                if (!AngleInputEmpty(prefix, dms: true)) activeGroups.Add(prefix);
        // Баг приёмки 2026-11-22: координатные поля не блокируются серым,
        // пока пользователь вводит их сам. Серая вторая координата линии —
        // только если задан угол (тогда она реально вычислена из проекции).
        bool angleGiven = tag == "line" && (!AngleInputEmpty("A1", DmsMode) || !AngleInputEmpty("A2", DmsMode));
        var userCoordFields = new System.Collections.Generic.HashSet<TextBox>();
        if (!angleGiven)
        {
            foreach (string name in new[] { "LineXTextBox", "LineZTextBox", "XTextBox", "ZTextBox",
                                            "ArcXTextBox", "ArcZTextBox" })
                if (FindName(name) is TextBox tb && !IsEmpty(tb)) userCoordFields.Add(tb);
        }
        foreach (var (box, field) in FieldBoxes(tag, b))
        {
            if (box.IsReadOnly || !IsEmpty(box) || field.State == 0) continue;
            string? group = AngleGroupOf(box);
            if (group != null && activeGroups.Contains(group)) continue;
            // Координата-сосед вводимого координатного поля не серая (баг 1).
            if (!angleGiven && userCoordFields.Count > 0 && IsCoordinateBox(box) &&
                HasCoordinateInput()) continue;
            string? text = AutoTextFor(box, field);
            if (text != null) MarkComputed(box, text);
        }
    }

    // Это координатное поле (X/Z любого типа блока)?
    private static bool IsCoordinateBox(TextBox box)
    {
        return box.Name == "XTextBox" || box.Name == "ZTextBox" ||
               box.Name == "LineXTextBox" || box.Name == "LineZTextBox" ||
               box.Name == "ArcXTextBox" || box.Name == "ArcZTextBox" ||
               box.Name == "HLineZTextBox" || box.Name == "VLineXTextBox";
    }

    // Есть ли ввод хотя бы в одном координатном поле активной панели.
    private bool HasCoordinateInput()
    {
        if (KindComboBox.SelectedItem is not ComboBoxItem item) return false;
        string tag = (string)item.Tag;
        foreach (string name in tag switch
        {
            "point" => new[] { "XTextBox", "ZTextBox" },
            "line" => new[] { "LineXTextBox", "LineZTextBox" },
            "hline" => new[] { "HLineZTextBox" },
            "vline" => new[] { "VLineXTextBox" },
            "arc" => new[] { "ArcXTextBox", "ArcZTextBox" },
            _ => System.Array.Empty<string>()
        })
            if (FindName(name) is TextBox tb && !IsEmpty(tb)) return true;
        return false;
    }

    // Префикс DMS-группы, если поле принадлежит углу (A1/A2/B1/B2); иначе null.
    private static string? AngleGroupOf(TextBox box)
    {
        foreach (string prefix in AnglePrefixes)
            if (box.Name == prefix + "DTextBox" || box.Name == prefix + "MTextBox" ||
                box.Name == prefix + "STextBox")
                return prefix;
        return null;
    }

    // Текст для серого поля: десятичное значение или часть DMS (D-030).
    private string? AutoTextFor(TextBox box, CcField field)
    {
        if (DmsMode)
            foreach (string prefix in AnglePrefixes)
            {
                if (!box.Name.StartsWith(prefix, StringComparison.Ordinal) || box.Name == prefix + "TextBox") continue;
                (double dd, int mm, double ss, bool neg) = SplitDms(field.Value);
                if (box.Name == prefix + "DTextBox") return DmsDegreesText(dd, neg);
                if (box.Name == prefix + "MTextBox") return mm.ToString(CultureInfo.InvariantCulture);
                if (box.Name == prefix + "STextBox") return ss.ToString("0.####", CultureInfo.InvariantCulture);
            }
        return FieldText(field, IsXBox(box));
    }

    private System.Collections.Generic.List<(TextBox Box, CcField Field)> FieldBoxes(string tag, CcBlock b)
    {
        var pairs = new System.Collections.Generic.List<(TextBox, CcField)>();
        bool dms = DmsMode;
        switch (tag)
        {
            case "point":
                pairs.Add((XTextBox, b.X)); pairs.Add((ZTextBox, b.Z)); break;
            case "line":
                pairs.Add((LineXTextBox, b.X)); pairs.Add((LineZTextBox, b.Z));
                pairs.Add((LengthTextBox, b.Line.Length));
                if (dms)
                {
                    pairs.Add(((TextBox)FindName("A1DTextBox"), b.Line.A1)); pairs.Add(((TextBox)FindName("A1MTextBox"), b.Line.A1)); pairs.Add(((TextBox)FindName("A1STextBox"), b.Line.A1));
                    pairs.Add(((TextBox)FindName("A2DTextBox"), b.Line.A2)); pairs.Add(((TextBox)FindName("A2MTextBox"), b.Line.A2)); pairs.Add(((TextBox)FindName("A2STextBox"), b.Line.A2));
                }
                else
                {
                    pairs.Add((A1TextBox, b.Line.A1)); pairs.Add((A2TextBox, b.Line.A2));
                }
                break;
            case "hline":
                pairs.Add((HLineZTextBox, b.Z)); pairs.Add((HLengthTextBox, b.Line.Length)); break;
            case "vline":
                pairs.Add((VLineXTextBox, b.X)); pairs.Add((VLengthTextBox, b.Line.Length)); break;
            case "arc":
                pairs.Add((ArcXTextBox, b.X)); pairs.Add((ArcZTextBox, b.Z));
                pairs.Add((RadiusTextBox, b.Radius)); pairs.Add((ITextBox, b.Arc.I)); pairs.Add((KTextBox, b.Arc.K));
                if (dms)
                {
                    pairs.Add(((TextBox)FindName("B1DTextBox"), b.Arc.B1)); pairs.Add(((TextBox)FindName("B1MTextBox"), b.Arc.B1)); pairs.Add(((TextBox)FindName("B1STextBox"), b.Arc.B1));
                    pairs.Add(((TextBox)FindName("B2DTextBox"), b.Arc.B2)); pairs.Add(((TextBox)FindName("B2MTextBox"), b.Arc.B2)); pairs.Add(((TextBox)FindName("B2STextBox"), b.Arc.B2));
                }
                else
                {
                    pairs.Add((B1TextBox, b.Arc.B1)); pairs.Add((B2TextBox, b.Arc.B2));
                }
                break;
        }
        return pairs;
    }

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
        RefreshKindComboBox();
        ResetAutoFields();
        LoadBlockToInputs(contour.Block(index));
        RefreshPreview();
        ResultText.Text = "Правка блока №" + (index + 1) + ": измените поля → «Сохранить правку» или Enter; Esc — отмена.";
        FocusFirstField();
    }

    private void ApplyEdit()
    {
        if (editingIndex == null) return;
        int index = editingIndex.Value;
        if (!BuildBlockFromInputs(out CcBlock edited)) return;
        SafeContour temp = new SafeContour();
        int k = 0;
        int retries = 0;
        while (k < contour.Size)
        {
            CcBlock block = k == index ? edited : contour.BlockGiven(k);
            int result = temp.Append(ref block);
            if (result == (int)CcAppendResult.Ok)
            {
                if (temp.Status(k) == (int)CcStatus.Multiple && !ResolveForRebuild(temp, k))
                {
                    temp.Dispose();
                    ResultText.Text = "Правка не применена: неоднозначный блок №" + (k + 1) + " требует выбора.";
                    return;
                }
                k++;
                retries = 0;
                continue;
            }
            if (result == (int)CcAppendResult.Ambiguous && k > 0 && retries++ < 3 && ResolveForRebuild(temp, k - 1)) continue;
            temp.Dispose();
            ResultText.Text = "Правка не применена (цепочка без изменений): при пересчёте блок №" + (k + 1) + " не добавился. " + AppendMessage((CcAppendResult)result);
            return;
        }
        contour.Dispose();
        contour = temp;
        ExitEditMode();
        ClearInputFields();
        RefreshLists(); RefreshKindComboBox();
        ResultText.Text = "Правка применена: блок №" + (index + 1) + " изменён, цепочка пересчитана.";
        FocusFirstField();
    }

    private bool ResolveForRebuild(SafeContour candidate, int index)
    {
        int which;
        if (chosenVariantByIndex.TryGetValue(index, out int remembered))
            which = remembered;
        else
        {
            if (candidate.AlternativeCount(index) != 2) return false;
            CcPoint first = candidate.Alternative(index, 0);
            CcPoint second = candidate.Alternative(index, 1);
            int preferred = index > 0 ? SafeContour.TurningPreferred(candidate.Start(index), candidate.Angle(index - 1), first, second) : -1;
            if (preferred < 0) return false;
            which = preferred;
        }
        return candidate.ResolveAlternative(index, which);
    }

    private void CancelEdit()
    {
        ExitEditMode();
        ClearInputFields();
        RefreshKindComboBox();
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
        previewRunning = true;
        try
        {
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
                    XTextBox.Text = FieldTextGiven(b.X, scaleX: true); ZTextBox.Text = FieldTextGiven(b.Z); break;
                case "line":
                    LineXTextBox.Text = FieldTextGiven(b.X, scaleX: true); LineZTextBox.Text = FieldTextGiven(b.Z);
                    LengthTextBox.Text = FieldTextGiven(b.Line.Length);
                    SetAngleInputs("A1", b.Line.A1); SetAngleInputs("A2", b.Line.A2); break;
                case "hline":
                    HLineZTextBox.Text = FieldTextGiven(b.Z); HLengthTextBox.Text = FieldTextGiven(b.Line.Length); break;
                case "vline":
                    VLineXTextBox.Text = FieldTextGiven(b.X, scaleX: true); VLengthTextBox.Text = FieldTextGiven(b.Line.Length); break;
                case "arc":
                    ArcXTextBox.Text = FieldTextGiven(b.X, scaleX: true); ArcZTextBox.Text = FieldTextGiven(b.Z);
                    RadiusTextBox.Text = FieldTextGiven(b.Radius); ITextBox.Text = FieldTextGiven(b.Arc.I, scaleX: true); KTextBox.Text = FieldTextGiven(b.Arc.K);
                    SetAngleInputs("B1", b.Arc.B1); SetAngleInputs("B2", b.Arc.B2);
                    DirectionComboBox.SelectedIndex = b.Arc.Direction; break;
            }
        }
        finally { previewRunning = false; }
    }

    private void SelectKindByTag(string tag)
    {
        for (int i = 0; i < KindComboBox.Items.Count; i++)
            if (KindComboBox.Items[i] is ComboBoxItem item && (string)item.Tag == tag) { KindComboBox.SelectedIndex = i; return; }
    }

    private static string FieldText(CcField f, bool scaleX = false) => f.State == 0 ? string.Empty : (scaleX ? f.Value * 2.0 : f.Value).ToString("G", CultureInfo.InvariantCulture);

    // Текст для поля правки: только явно заданное значение (Given);
    // вычисленное или незаданное — пустая строка (пересчитается при сохранении).
    private static string FieldTextGiven(CcField f, bool scaleX = false) => f.State == 1 ? (scaleX ? f.Value * 2.0 : f.Value).ToString("G", CultureInfo.InvariantCulture) : string.Empty;

    private static bool IsXBox(TextBox box) => box.Name is "XTextBox" or "LineXTextBox" or "VLineXTextBox" or "ArcXTextBox" or "ITextBox";

    private void RefreshLists() { BlocksList.Items.Clear(); for (int i = 0; i < contour.Size; i++) { CcBlock b = contour.Block(i); BlocksList.Items.Add(new { Number = i + 1, Kind = ((CcKind)b.Kind).ToString(), Status = StatusWord((CcStatus)contour.Status(i)), X = Format(b.X, scaleX: true), Z = Format(b.Z) }); } List<string> lines = new(); for (int i = 0; i < contour.OutputCountScaled(2); i++) lines.Add(contour.OutputLineScaled(i, 2)); OutputTextBox.Text = string.Join(Environment.NewLine, lines); }

    private void Clear_Click(object sender, RoutedEventArgs e) {
        ExitEditMode();
        chosenVariantByIndex.Clear();
        HideAlternativePanel();
        contour.Clear(); RefreshLists(); RefreshKindComboBox();
        ClearInputFields();
        ResultText.Text = "Контур очищен.";  // поля ввода тоже очищаются (находка приёмки 2026-11-20)
        FocusFirstField();
    }

    private void ClearInputFields()
    {
        previewRunning = true;
        try
        {
            foreach (string name in InputBoxNames)
                if (FindName(name) is TextBox box)
                {
                    box.IsReadOnly = false;
                    box.ClearValue(TextBox.BackgroundProperty);
                    box.Clear();
                }
        }
        finally { previewRunning = false; }
        RefreshPreview();
    }

    // Фокус в первое доступное поле ввода текущего типа блока (после
    // добавления или очистки пользователь сразу вводит следующий блок).
    private void FocusFirstField()
    {
        if (KindComboBox.SelectedItem is not ComboBoxItem item) return;
        var tag = (string)item.Tag;
        foreach (var (box, _) in FieldBoxes(tag, new CcBlock()))
            if (!box.IsReadOnly && box.IsVisible) { box.Focus(); return; }
    }

    private static string Format(CcField f, bool scaleX = false) => f.State == 0 ? "—" : (scaleX ? f.Value * 2.0 : f.Value).ToString("G", CultureInfo.InvariantCulture);
    private static string StatusWord(CcStatus s) => s switch { CcStatus.Solved => "решён", CcStatus.Multiple => "несколько решений", CcStatus.Underdetermined => "мало данных", _ => "противоречие" };
    private static string StatusMessage(CcStatus s) => s switch { CcStatus.Solved => "Добавлено. Блок решён.", CcStatus.Underdetermined => "Добавлено. Данных мало — блок будет доопределён следующим шагом.", CcStatus.Multiple => "Добавлено. Несколько решений — уточните ввод (например, измените радиус/длину).", _ => "Противоречивые данные: решения нет. Блок не добавлен." };
    private static string AppendMessage(CcAppendResult r) => r switch { CcAppendResult.Empty => "Контур начинается с точки.", CcAppendResult.Ambiguous => "Точка соединения неоднозначна: предыдущий блок имеет два варианта. Уточните ввод предыдущего или нового блока. Новый блок не добавлен.", CcAppendResult.UnresolvedPrevious => "Предыдущий блок не удаётся доопределить этим блоком. Новый блок не добавлен. Измените предыдущий или введите блок с явной конечной точкой.", CcAppendResult.Contradiction => "Противоречивые данные: решения нет. Блок не добавлен.", CcAppendResult.TailUnresolved => "Цепочка «мало данных» не закрывается этим блоком: нужен явный конец с направлением или осевое направление с перпендикулярной координатой (например, вдоль Z и X=50). Новый блок не добавлен.", _ => "Ошибка добавления." };
}
