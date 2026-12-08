// Минимальный калькулятор контуров (W3.5 + W4): прямой code-behind без MVVM.
using System.Globalization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Collections.Generic;
using System.Linq;

namespace ContoursApp;

public partial class MainWindow : Window
{
    private SafeContour contour;
    private int? editingIndex;   // номер блока в правке; null — обычное добавление
    private bool previewRunning; // защита от рекурсии: автозаполнение само вызывает TextChanged
    private bool dmsSyncing;     // защита от повторного срабатывания при синхронизации галочек
    private readonly Dictionary<int, int> chosenVariantByIndex = new();
    private readonly Dictionary<int, int> chosenArcCenterByIndex = new();
    private int? pendingAlternativeIndex;
    private int pendingAlternativeWhich0;
    private bool pendingAppendAfterChoice;
    private readonly AllowanceSelections allowanceSelections = new();
    private CcProfilePart[]? allowancePreview;
    private EndSettings endSettings = EndSettings.Default;
    private readonly Dictionary<int, BlockAllowance> blockAllowances = new();

    private void ResetAllowancePreview()
    {
        allowancePreview = null;
        if (OutputModeBox == null) return;
        OutputModeBox.SelectedIndex = 0;
    }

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
        TangentCheck.Checked += (_, _) => RefreshPreview();
        TangentCheck.Unchecked += (_, _) => RefreshPreview();
        TransitionSizeBox.TextChanged += (_, _) => RefreshPreview();
        TransitionSizeBox.PreviewTextInput += (_, e) =>
        {
            if (e.Text != "=") return;
            e.Handled = true;
            if (NumericExpression.TryRead(TransitionSizeBox.Text, out double value))
            {
                TransitionSizeBox.Text = value.ToString("R", CultureInfo.InvariantCulture);
                TransitionSizeBox.CaretIndex = TransitionSizeBox.Text.Length;
            }
            else ResultText.Text = "Введите размер перехода или числовое выражение.";
        };
        TransitionKindBox.SelectionChanged += (_, _) => RefreshPreview();
        ApproachBox.SelectionChanged += (_, _) => RefreshPreview();
        HookPreviewSources();
        RefreshKindComboBox();
        preferences = Preferences.Load();
        DmsModeCheckBox.IsChecked = preferences.Dms;
        if (preferences.Expanded) ToggleRail(this,new RoutedEventArgs());
        RefreshShortcuts();
        savedState = Snapshot().Encode();
        UpdateProjectTitle();
        Closing += (_,e) => { if (!MayLeaveProject()) e.Cancel = true; };
    }

    private void AllowanceInput_Changed(object sender, RoutedEventArgs e)
    {
        allowanceSelections.Clear();
        RefreshAllowancePreview();
    }

    private void EditEnd_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new EndWindow(endSettings, updated =>
        {
            SafeContour? candidate = null;
            try
            {
                var document = Snapshot();
                candidate = ProjectReplay.Build(document, null, AppendMessage);
                candidate.SetEnd(updated);
                var old = contour;
                contour = candidate;
                candidate = null;
                old.Dispose();
                var previous = endSettings;
                endSettings = updated;
                if (updated.ToolEnabled && (!previous.ToolEnabled || previous.ToolTip != updated.ToolTip ||
                    previous.ToolRadius != updated.ToolRadius || previous.ToolLeft != updated.ToolLeft))
                    OutputModeBox.SelectedIndex = 2;
                else if (previous.GlobalX != updated.GlobalX || previous.GlobalZ != updated.GlobalZ ||
                    previous.Left != updated.Left || (!updated.ToolEnabled && OutputModeBox.SelectedIndex == 2))
                    OutputModeBox.SelectedIndex = 1;
                allowanceSelections.Clear();
                RefreshLists();
            }
            finally { candidate?.Dispose(); }
        }) { Owner = this };
        dialog.ShowDialog();
    }

    private void EditLocalAllowance_Click(object sender, RoutedEventArgs e)
    {
        int index = BlocksList.SelectedIndex;
        if (index < 0 || index >= contour.Size) { ResultText.Text = "Выберите блок контура."; return; }
        var initial = blockAllowances.GetValueOrDefault(index);
        var dialog = new LocalAllowanceWindow(initial, endSettings.Diameter) { Owner = this };
        if (dialog.ShowDialog() != true) return;
        var updated = dialog.Value;
        if (updated != null)
        {
            try { updated.Validate(); }
            catch (System.IO.InvalidDataException ex) { Report(ex.Message); return; }
        }
        if (updated == null) blockAllowances.Remove(index);
        else blockAllowances[index] = updated;
        OutputModeBox.SelectedIndex = 1;
        allowanceSelections.Clear();
        RefreshLists();
    }

    private void AllowanceUnitsChanged(object sender, RoutedEventArgs e)
    {
        if (contour == null) return;
        RefreshAllowancePreview();
    }

    private static bool TryNumber(TextBox box, out double value)
    {
        value = 0;
        return string.IsNullOrWhiteSpace(box.Text) || NumericExpression.TryRead(box.Text, out value);
    }

    private void RefreshAllowancePreview()
    {
        if (contour == null) return;
        AllowanceChoices.Children.Clear();
        if (OutputModeBox == null || OutputModeBox.SelectedIndex == 0)
        {
            allowancePreview = null;
            OutputTextBox.Text = string.Join(Environment.NewLine,
                Enumerable.Range(0, contour.OutputCountScaled(2)).Select(i => contour.OutputLineScaled(i, 2)));
            Plot?.UpdateContour(contour);
            return;
        }
        try
        {
            var document = Snapshot();
            var result = endSettings.Calculate(contour, document.Blocks, OutputModeBox.SelectedIndex == 2, allowanceSelections.Values);
            var nominal = contour.Profile();
            allowancePreview = document.Overlay(nominal, result.Parts, OutputModeBox.SelectedIndex == 2);
            OutputTextBox.Text = result.Text;
            Plot.UpdateContour(nominal, contour, allowancePreview);
        }
        catch (AllowanceChoiceException choice)
        {
            allowancePreview = null;
            Plot.UpdateContour(contour);
            OutputTextBox.Text = choice.Message;
            for (int i = 0; i < choice.Points.Length; i++)
            {
                int index = i;
                var button = new Button { Content = AllowanceSelections.Label(i, choice.Points[i]), Padding = new Thickness(8, 4, 8, 4) };
                button.Click += (_, _) => { allowanceSelections.Select(choice.Boundary, index); RefreshAllowancePreview(); };
                AllowanceChoices.Children.Add(button);
            }
        }
        catch (Exception ex) when (ex is InvalidOperationException or System.IO.InvalidDataException)
        {
            allowancePreview = null;
            OutputTextBox.Text = ex.Message;
            ResultText.Text = ex.Message;
            Plot?.UpdateContour(contour);
        }
    }

    // Живой предпросмотр (D-029): пересчёт пустых полей при любом изменении ввода.
    private void HookPreviewSources()
    {
        foreach (string name in InputBoxNames)
            if (FindName(name) is TextBox box)
            {
                box.TextChanged += (_, _) => { HideAlternativePanel(keepPending: true); RefreshPreview(); };
                box.GotKeyboardFocus += Input_GotKeyboardFocus;
                box.PreviewTextInput += (_, e) =>
                {
                    if (e.Text != "=" && (!box.IsReadOnly || e.Text.Length != 1 || !"0123456789(+-.,".Contains(e.Text))) return;
                    e.Handled = true;
                    string replacement = e.Text;
                    string input = box.Text.Trim();
                    if (e.Text == "=" && !box.IsReadOnly && input.Length > 0 && input != "=")
                    {
                        string prefix = "";
                        if (IsCoordinateBox(box) && (input.StartsWith("++") || input.StartsWith("--")))
                        {
                            prefix = input.Substring(0, 2);
                            input = input.Substring(2);
                        }
                        if (!NumericExpression.TryRead(input, out double result))
                        {
                            ResultText.Text = "Проверьте выражение: вычислить значение не удалось.";
                            return;
                        }
                        if (prefix.Length > 0 && result < 0)
                        {
                            prefix = prefix == "++" ? "--" : "++";
                            result = -result;
                        }
                        replacement = prefix + result.ToString("R", CultureInfo.InvariantCulture);
                    }
                    box.IsReadOnly = false;
                    box.ClearValue(TextBox.BackgroundProperty);
                    box.Text = replacement;
                    box.CaretIndex = box.Text.Length;
                };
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
        if (box.IsReadOnly) return;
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
        if (MainMenu.IsKeyboardFocusWithin) return;
        foreach (var pair in preferences.Keys)
        {
            if (!Preferences.Matches(pair.Value,e)) continue;
            if (pair.Key == "Delete" && (!BlocksList.IsKeyboardFocusWithin || Keyboard.FocusedElement is TextBox)) return;
            if (!BuildTab.IsSelected && (pair.Key is "Edit" or "Accept" or "Cancel" or "Dms" or "Direction" || pair.Key.StartsWith("Type"))) return;
            e.Handled = true;
            ExecuteCommand(pair.Key);
            return;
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
        int previous = (editingIndex ?? contour.Size) - 1;
        bool followsArc = previous >= 0 && contour.Block(previous).Kind == (int)CcKind.Arc;
        TangentCheck.IsEnabled = tag == "arc" || (tag != "point" && followsArc);
        TangentCheck.Visibility = TangentCheck.IsEnabled ? Visibility.Visible : Visibility.Collapsed;
        // Панель перехода доступна для всех типов блоков, включая дуги
        // (D-053); направление подхода — только у начальной точки.
        TransitionPanel.Visibility = Visibility.Visible;
        ApproachBox.Visibility = tag == "point" ? Visibility.Visible : Visibility.Collapsed;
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
                if (!NumericExpression.TryRead(dec.Text.Trim(), out double value)) continue;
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
            if (!NumericExpression.TryRead(t, out d)) return false;
            negative = double.IsNegative(d);
        }
        if (mText.Length > 0 && (!NumericExpression.TryRead(mText.Trim(), out m) || m < 0 || m >= 60)) return false;
        if (sText.Length > 0 && (!NumericExpression.TryRead(sText.Trim(), out s) || s < 0 || s >= 60)) return false;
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
            if (d.Text.Trim() == "=" || m.Text.Trim() == "=" || s.Text.Trim() == "=") return true;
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
        if (pendingAlternativeIndex is int unresolvedIndex &&
            contour.ArcCenterAlternativeCount(unresolvedIndex) == 2)
        {
            ShowAlternativePanel(unresolvedIndex, pendingAppend: false);
            ResultText.Text = "Сначала выберите центр дуги или исправьте её поля. Повторное добавление этой дуги заблокировано.";
            return;
        }
        if (!BuildBlockFromInputs(out CcBlock block)) return;
        var beforeAppend = Snapshot();
        int result = contour.Append(ref block);
        if (result == (int)CcAppendResult.Ok)
        {
            try { contour.SetEnd(endSettings); }
            catch (Exception ex) when (ex is InvalidOperationException or System.IO.InvalidDataException)
            {
                var restored = ProjectReplay.Build(beforeAppend, null, AppendMessage);
                contour.Dispose(); contour = restored;
                ResultText.Text = "Блок не принят: " + ex.Message; return;
            }
        }
        else if (result == (int)CcAppendResult.Ambiguous)
        {
            var restored = ProjectReplay.Build(beforeAppend, null, AppendMessage);
            contour.Dispose(); contour = restored;
        }
        if (result == (int)CcAppendResult.Ambiguous) pendingInput = block;
        else if (result == (int)CcAppendResult.Ok) pendingInput = null;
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
            ResultText.Text = block.TangentToPrevious != 0 && result == (int)CcAppendResult.Contradiction
                ? "Введённые размеры или направление обхода противоречат касательности стыка." : AppendMessage((CcAppendResult)result);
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
        int centerCount = contour.ArcCenterAlternativeCount(index);
        if (centerCount > 0)
        {
            pendingAlternativeIndex = index;
            pendingAppendAfterChoice = pendingAppend;
            pendingAlternativeWhich0 = 0;
            AlternativeButtonsPanel.Children.Clear();
            for (int i = 0; i < centerCount; i++)
            {
                CcArcCenter center = contour.ArcCenterAlternative(index, i);
                AddAlternativeButton(i, $"Вариант {i + 1}: I{Format(new CcField { Value = center.I, State = 2 }, true)} K{Format(new CcField { Value = center.K, State = 2 })}");
            }
            ShowAlternativePanelUi();
            ResultText.Text = "Выберите центр дуги.";
            ((Button)AlternativeButtonsPanel.Children[0]).Focus();
            return;
        }
        int count = contour.AlternativeCount(index);
        if (count <= 0) { HideAlternativePanel(); return; }
        int preferred = -1;
        if (count == 2 && index > 0)
        {
            CcPoint first = contour.Alternative(index, 0);
            CcPoint second = contour.Alternative(index, 1);
            preferred = SafeContour.TurningPreferred(contour.Start(index), contour.Angle(index - 1), first, second);
        }
        pendingAlternativeIndex = index;
        pendingAppendAfterChoice = pendingAppend;
        pendingAlternativeWhich0 = preferred == 1 ? 1 : 0;
        AlternativeButtonsPanel.Children.Clear();
        for (int position = 0; position < count; position++)
        {
            int which = count == 2 && position == 0 ? pendingAlternativeWhich0 :
                        count == 2 && position == 1 ? 1 - pendingAlternativeWhich0 : position;
            CcPoint point = contour.Alternative(index, which);
            AddAlternativeButton(which, $"Вариант {position + 1}: X{Format(new CcField { Value = point.X, State = 2 }, true)} Z{Format(new CcField { Value = point.Z, State = 2 })}");
        }
        ShowAlternativePanelUi();
        ResultText.Text = "Выберите точку соединения.";
        ((Button)AlternativeButtonsPanel.Children[0]).Focus();
    }

    private void AddAlternativeButton(int which, string content)
    {
        var button = new Button { Content = content, Tag = which, Padding = new Thickness(8, 4, 8, 4), Margin = new Thickness(0, 2, 6, 2) };
        button.Click += AlternativeButton_Click;
        AlternativeButtonsPanel.Children.Add(button);
    }

    private void ShowAlternativePanelUi()
    {
        AlternativePanel.Visibility = Visibility.Visible;
        ReopenAlternativeButton.Visibility = Visibility.Collapsed;
    }

    private void HideAlternativePanel(bool keepPending = false)
    {
        AlternativePanel.Visibility = Visibility.Collapsed;
        ReopenAlternativeButton.Visibility = keepPending && pendingAlternativeIndex.HasValue && editingIndex == null
            ? Visibility.Visible : Visibility.Collapsed;
        if (!keepPending) pendingAlternativeIndex = null;
    }

    private void ReopenAlternative_Click(object sender, RoutedEventArgs e)
    {
        if (pendingAlternativeIndex is int index)
            ShowAlternativePanel(index, pendingAppendAfterChoice);
    }

    private void AlternativeButton_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button button && button.Tag is int which) ChooseAlternative(which);
    }

    private void ChooseAlternative(int which)
    {
        if (pendingAlternativeIndex is not int index) return;
        if (contour.ArcCenterAlternativeCount(index) > 0)
        {
            CcArcCenter center = contour.ArcCenterAlternative(index, which);
            if (!contour.ResolveArcCenterAlternative(index, which))
            {
                HideAlternativePanel();
                ResultText.Text = "Не удалось применить выбранный центр; контур не изменён.";
                return;
            }
            chosenArcCenterByIndex[index] = which;
            HideAlternativePanel();
            ResultText.Text = $"Выбран центр дуги: I{Format(new CcField { Value = center.I, State = 2 }, true)} K{Format(new CcField { Value = center.K, State = 2 })}.";
            RefreshLists();
            ClearInputFields();
            RefreshKindComboBox();
            FocusFirstField();
            return;
        }
        CcPoint selected = contour.Alternative(index, which);
        if (!contour.ResolveAlternative(index, which))
        {
            HideAlternativePanel();
            ResultText.Text = "Не удалось применить выбранный вариант; контур не изменён.";
            return;
        }
        chosenVariantByIndex[index] = which;
        pendingInput = null;
        bool retryAppend = pendingAppendAfterChoice;
        HideAlternativePanel();
        int selectedLabel = which + 1;
        if (pendingAlternativeWhich0 == 1) selectedLabel = which == 1 ? 1 : 2;
        ResultText.Text = $"Выбрана точка соединения {selectedLabel}: X{Format(new CcField { Value = selected.X, State = 2 }, true)} Z{Format(new CcField { Value = selected.Z, State = 2 })}.";
        if (retryAppend)
        {
            if (!BuildBlockFromInputs(out CcBlock block, silent: true))
            {
                ResultText.Text += " Новый блок не добавлен: проверьте введённые поля.";
                RefreshLists();
                return;
            }
            AppendRetriedBlock(ref block);
        }
        else
        {
            ClearInputFields();
            RefreshLists();
            RefreshKindComboBox();
            FocusFirstField();
        }
    }

    private void AppendRetriedBlock(ref CcBlock block)
    {
        var beforeAppend = Snapshot();
        int result = contour.Append(ref block);
        if (result == (int)CcAppendResult.Ok)
        {
            try { contour.SetEnd(endSettings); }
            catch (Exception ex) when (ex is InvalidOperationException or System.IO.InvalidDataException)
            {
                var restored = ProjectReplay.Build(beforeAppend, null, AppendMessage);
                contour.Dispose(); contour = restored;
                ResultText.Text += " Новый блок не добавлен: " + ex.Message; return;
            }
        }
        else if (result == (int)CcAppendResult.Ambiguous)
        {
            var restored = ProjectReplay.Build(beforeAppend, null, AppendMessage);
            contour.Dispose(); contour = restored;
        }
        if (result == (int)CcAppendResult.Ambiguous) pendingInput = block;
        else if (result == (int)CcAppendResult.Ok) pendingInput = null;
        if (result == (int)CcAppendResult.Ambiguous)
        {
            ResultText.Text += " Новый блок ждёт выбора следующей точки соединения.";
            ShowAlternativePanel(contour.Size - 1, pendingAppend: true);
            RefreshLists();
            return;
        }
        if (result != (int)CcAppendResult.Ok)
        {
            ResultText.Text += " Новый блок не добавлен: " + AppendMessage((CcAppendResult)result);
            RefreshLists();
            return;
        }
        int appendedIndex = contour.Size - 1;
        RefreshLists();
        if (contour.Status(appendedIndex) == (int)CcStatus.Multiple)
        {
            ResultText.Text += " Новый блок тоже имеет несколько решений.";
            ShowAlternativePanel(appendedIndex, pendingAppend: false);
            return;
        }
        ClearInputFields();
        RefreshLists(); RefreshKindComboBox();
    }

    private bool BuildBlockFromInputs(out CcBlock block)
    {
        if (ComputeRequestedBoxes().Count > 0)
        {
            block = new CcBlock();
            ResultText.Text = "Для вычисления поля с «=» нужны дополнительные данные или однозначное решение.";
            return false;
        }
        return BuildBlockFromInputs(out block, silent: false);
    }

    private bool BuildBlockFromInputs(out CcBlock block, bool silent)
    {
        block = new CcBlock();
        if (KindComboBox.SelectedItem is not ComboBoxItem item) return false;
        string tag = (string)item.Tag; block.Kind = tag == "point" ? 0 : tag == "arc" ? 2 : 1;
        // Переход собирается для всех типов блоков, включая дуги (D-053).
        if (!string.IsNullOrWhiteSpace(TransitionSizeBox.Text))
        {
            if (!NumericExpression.TryRead(TransitionSizeBox.Text, out double size) || size <= 0)
            {
                if (!silent) ResultText.Text = "Размер перехода должен быть положительным числом.";
                return false;
            }
            block.Transition = TransitionKindBox.SelectedIndex + 1;
            block.TransitionSize = size;
            block.Approach = tag == "point" ? ApproachBox.SelectedIndex : 0;
        }
        block.TangentToPrevious = TangentCheck.IsEnabled && TangentCheck.IsChecked == true ? 1 : 0;
        if (block.TangentToPrevious != 0 && (editingIndex ?? contour.Size) > 0 &&
            contour.Block((editingIndex ?? contour.Size) - 1).Kind == (int)CcKind.Point)
        {
            if (!silent) ResultText.Text = "Предыдущая точка не задаёт направление касательной. Снимите флажок или сначала постройте отрезок либо дугу.";
            return false;
        }
        double? baseX = PreviousCoordinate(true);
        double? baseZ = PreviousCoordinate(false);
        bool dms = DmsMode;
        TextBox? x = tag switch { "point" => XTextBox, "line" => LineXTextBox, "vline" => VLineXTextBox, "arc" => ArcXTextBox, _ => null };
        TextBox? z = tag switch { "point" => ZTextBox, "line" => LineZTextBox, "hline" => HLineZTextBox, "arc" => ArcZTextBox, _ => null };
        if (x != null && !TryCoordField(x, "X", silent, out block.X)) return false;
        if (z != null && !TryCoordField(z, "Z", silent, out block.Z)) return false;
        if (tag == "line") return TryField(LengthTextBox, "Длина", silent, out block.Line.Length) && TryAngleField("A1", silent, out block.Line.A1) && TryAngleField("A2", silent, out block.Line.A2);
        if (tag == "hline" || tag == "vline")
        {
            TextBox length = tag == "hline" ? HLengthTextBox : VLengthTextBox;
            if (!TryField(length, "Длина", silent, out block.Line.Length)) return false;
            block.Line.A1 = new CcField { Value = tag == "hline" ? 0 : 90, State = 1 };
            // Неизменяемая координата подставляется явно из конца предыдущего
            // блока (D-029): конец считается как «отрезок до точки», точно.
            if (tag == "hline" && baseX.HasValue) block.X = GivenField(baseX.Value);
            if (tag == "vline" && baseZ.HasValue) block.Z = GivenField(baseZ.Value);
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
    private double? PreviousCoordinate(bool x)
    {
        int index = (editingIndex ?? contour.Size) - 1;
        if (index < 0) return null;
        CcBlock previous = contour.Block(index);
        CcField coordinate = x ? previous.X : previous.Z;
        if (coordinate.State == 1 || coordinate.State == 2) return coordinate.Value;
        if (contour.Status(index) != (int)CcStatus.Solved) return null;
        CcPoint start = contour.Start(index);
        return x ? start.X : start.Z;
    }

    // Поле координаты X/Z: число без префикса — абсолютное значение; ++N / --N —
    // приращение от базовой точки (D-027). Серые (read-only) поля — вычисленные,
    // в построение блока не входят: ядро пересчитает их само.
    private bool TryCoordField(TextBox box, string name, bool silent, out CcField field)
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
        if ((editingIndex ?? contour.Size) == 0) { if (!silent) { ResultText.Text = "Приращение ++/-- недоступно: нет базовой точки (это первый блок или предыдущий не решён)."; box.Focus(); } return false; }
        if (!NumericExpression.TryRead(text.Substring(2), out double delta))
        { if (!silent) { ResultText.Text = "После ++ или -- должно быть число, например ++5 или --2.5."; box.Focus(); } return false; }
        // База хранится ядром в радиусах; X-приращение вводится диаметром,
        // поэтому сначала переводим только приращение и прибавляем к базе.
        if (name == "X") delta /= 2.0;
        field = new CcField { Value = text.StartsWith("++") ? delta : -delta, State = 3 };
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
        if (!NumericExpression.TryRead(box.Text, out double value))
        { if (!silent) { ResultText.Text = $"Поле «{name}» должно содержать число или выражение, например (12+3)/2."; box.Focus(); } return false; }
        field = new CcField { Value = value, State = 1 };
        return true;
    }

    // Список полей с «=» в активной панели (запрос вычисления → Given).
    private System.Collections.Generic.List<TextBox> ComputeRequestedBoxes()
    {
        var requested = new System.Collections.Generic.List<TextBox>();
        if (KindComboBox.SelectedItem is ComboBoxItem item)
            foreach (var (box, _) in FieldBoxes((string)item.Tag, new CcBlock()))
                if (!box.IsReadOnly && box.Text.Trim() == "=") requested.Add(box);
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
                string? prefix = AngleGroupOf(box);
                if (prefix != null && DmsMode)
                {
                    SetAngleInputs(prefix, GivenField(field.Value));
                }
                else box.Text = FieldText(field, IsXBox(box));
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
            if (!PanelHasInput() && TangentCheck.IsChecked != true) return;
            if (!BuildBlockFromInputs(out CcBlock draft, silent: true)) return;
            bool singleCoordinateWithoutDirection = KindComboBox.SelectedItem is ComboBoxItem lineItem &&
                (string)lineItem.Tag == "line" &&
                ((draft.X.State != 0) != (draft.Z.State != 0)) &&
                IsEmpty(LengthTextBox) && AngleInputEmpty("A1", DmsMode) && AngleInputEmpty("A2", DmsMode);
            if (singleCoordinateWithoutDirection && ComputeRequestedBoxes().Count == 0) return;
            SafeContour temp = new SafeContour();
            try
            {
                int replayCount = editingIndex ?? contour.Size;
                for (int k = 0; k < replayCount; k++)
                {
                    CcBlock existing = contour.BlockGiven(k);
                    int existingResult;
                    int retries = 0;
                    do
                    {
                        existingResult = temp.Append(ref existing);
                        if (existingResult != (int)CcAppendResult.Ambiguous || k == 0 || retries++ >= 3 || !ResolveForRebuild(temp, k - 1)) break;
                    } while (true);
                    if (existingResult != (int)CcAppendResult.Ok) return;
                    if (temp.Status(k) == (int)CcStatus.Multiple && !ResolveForRebuild(temp, k)) return;
                }
                int result = temp.Append(ref draft);
                if (result == (int)CcAppendResult.Ok && editingIndex is int editedIndex &&
                    temp.Status(temp.Size - 1) == (int)CcStatus.Multiple &&
                    temp.ArcCenterAlternativeCount(temp.Size - 1) == 2)
                    ResolveForRebuild(temp, editedIndex);
                if (result == (int)CcAppendResult.Ok)
                {
                    // Не показываем серым ни одну сторону, пока у нового блока
                    // остаётся выбор: иначе предпросмотр выглядел бы как молчаливый выбор.
                    if (temp.Status(temp.Size - 1) == (int)CcStatus.Multiple) return;
                    CcBlock solved = temp.Block(temp.Size - 1);
                    FillComputedFields(solved);
                    if (ComputeRequestedBoxes().Count > 0 && temp.Status(temp.Size - 1) == (int)CcStatus.Solved)
                    {
                        int index = temp.Size - 1;
                        double degrees = temp.Angle(index) * 180.0 / Math.PI;
                        if (solved.Kind == 1 && index > 0)
                        {
                            CcPoint start = temp.Start(index);
                            if (solved.X.Value != start.X || solved.Z.Value != start.Z)
                            {
                                if (draft.Line.A2.State == 0) solved.Line.A1 = GivenField(degrees);
                                if (draft.Line.A1.State == 0)
                                    solved.Line.A2 = GivenField(Math.IEEERemainder(degrees - temp.Angle(index - 1) * 180.0 / Math.PI, 360));
                            }
                        }
                        if (solved.Kind == 2)
                        {
                            solved.Arc.B1 = GivenField(degrees);
                            CcPoint start = temp.Start(index);
                            double first = Math.Atan2(start.Z - solved.Arc.K.Value, start.X - solved.Arc.I.Value);
                            double last = Math.Atan2(solved.Z.Value - solved.Arc.K.Value, solved.X.Value - solved.Arc.I.Value);
                            double sweep = (last - first) * (solved.Arc.Direction == 1 ? 1 : -1) * 180.0 / Math.PI;
                            if (sweep != 0) solved.Arc.B2 = GivenField((sweep + 360) % 360);
                        }
                    }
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
        if (IsXBox(box) || box == ZTextBox || box == LineZTextBox || box == ArcZTextBox || box == HLineZTextBox || box == KTextBox)
            return Format(field, IsXBox(box));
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
        if (BlocksList.SelectedIndex == contour.Size) { EditEnd_Click(this, e); return; }
        if (BlocksList.SelectedIndex < 0 || BlocksList.SelectedIndex >= contour.Size) { ResultText.Text = "Выберите блок в списке слева (или двойной клик по строке)."; return; }
        StartEdit(BlocksList.SelectedIndex);
    }

    private void BrowseBlock(object sender, MouseButtonEventArgs e)
    {
        if (e.OriginalSource is not DependencyObject source ||
            ItemsControl.ContainerFromElement(BlocksList, source) is not ListBoxItem row) return;
        e.Handled = true;
        BlocksList.SelectedItem = row.Content;
        if (Keyboard.FocusedElement is not TextBox) BlocksList.Focus();
        if (e.ClickCount == 2 && BlocksList.SelectedIndex == contour.Size) EditEnd_Click(this, new RoutedEventArgs());
        else if (e.ClickCount == 2 && BlocksList.SelectedIndex >= 0 && BlocksList.SelectedIndex < contour.Size) StartEdit(BlocksList.SelectedIndex);
    }

    private (int Kind, string Size, int Approach) transitionDraft;

    private void StartEdit(int index)
    {
        if (index < 0 || index >= contour.Size) return;
        if (editingIndex == null)
            transitionDraft = (TransitionKindBox.SelectedIndex, TransitionSizeBox.Text, ApproachBox.SelectedIndex);
        editingIndex = index;
        HideAlternativePanel(keepPending: true);
        EditButton.IsEnabled = false;
        AddButton.Content = "Сохранить правку (блок №" + (index + 1) + ")";
        RefreshKindComboBox();
        ResetAutoFields();
        LoadBlockToInputs(contour.BlockGiven(index));
        RefreshPreview();
        ResultText.Text = "Правка блока №" + (index + 1) + ": измените поля → «Сохранить правку».";
        FocusFirstField();
    }

    private void ApplyEdit()
    {
        if (editingIndex == null) return;
        int index = editingIndex.Value;
        var savedAllowances = blockAllowances.ToArray();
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
        try { temp.SetEnd(endSettings); }
        catch (Exception ex) when (ex is InvalidOperationException or System.IO.InvalidDataException)
        { temp.Dispose(); ResultText.Text = "Правка не применена: " + ex.Message; return; }
        contour.Dispose();
        contour = temp;
        blockAllowances.Clear();
        foreach (var pair in savedAllowances) blockAllowances[pair.Key] = pair.Value;
        pendingInput = null;
        ExitEditMode();
        HideAlternativePanel();
        ClearInputFields();
        RefreshLists(); RefreshKindComboBox();
        ResultText.Text = "Правка применена: блок №" + (index + 1) + " изменён, цепочка пересчитана.";
        FocusFirstField();
    }

    private bool ResolveForRebuild(SafeContour candidate, int index)
    {
        if (candidate.ArcCenterAlternativeCount(index) == 2)
        {
            if (!chosenArcCenterByIndex.TryGetValue(index, out int rememberedCenter)) return false;
            return candidate.ResolveArcCenterAlternative(index, rememberedCenter);
        }
        return chosenVariantByIndex.TryGetValue(index, out int remembered) &&
               candidate.ResolveAlternative(index, remembered);
    }

    private void CancelEdit()
    {
        ExitEditMode();
        HideAlternativePanel(keepPending: true);
        ClearInputFields();
        RefreshKindComboBox();
        ResultText.Text = "Правка отменена.";
        FocusFirstField();
    }

    private void ExitEditMode()
    {
        if (editingIndex != null)
        {
            TransitionKindBox.SelectedIndex = transitionDraft.Kind;
            TransitionSizeBox.Text = transitionDraft.Size;
            ApproachBox.SelectedIndex = transitionDraft.Approach;
        }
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
            TransitionSizeBox.Text = b.Transition == 0 ? "" : b.TransitionSize.ToString("R", CultureInfo.InvariantCulture);
            TransitionKindBox.SelectedIndex = b.Transition == 2 ? 1 : 0;
            ApproachBox.SelectedIndex = b.Approach;
            TangentCheck.IsChecked = b.TangentToPrevious != 0;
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
    private static string FieldTextGiven(CcField f, bool scaleX = false) => f.State == 3 ? (f.Value < 0 ? "--" : "++") + (Math.Abs(f.Value) * (scaleX ? 2 : 1)).ToString("G", CultureInfo.InvariantCulture) : f.State == 1 ? (scaleX ? f.Value * 2.0 : f.Value).ToString("G", CultureInfo.InvariantCulture) : string.Empty;

    private static bool IsXBox(TextBox box) => box.Name is "XTextBox" or "LineXTextBox" or "VLineXTextBox" or "ArcXTextBox" or "ITextBox";

    private bool railExpanded;

    private void ToggleRail(object sender, RoutedEventArgs e)
    {
        railExpanded = !railExpanded;
        RailWidth.Width = new GridLength(railExpanded ? 230 : 72);
        RailToggle.Content = railExpanded ? "Свернуть" : "Развернуть";
        RefreshRail();
    }

    private void SelectPlotBlock(object sender, SelectionChangedEventArgs e) =>
        Plot?.SelectBlock(BlocksList.SelectedIndex < contour.Size ? BlocksList.SelectedIndex : -1);

    private void ZoomPlot(object sender, RoutedEventArgs e) =>
        Plot.ChangeZoom(double.Parse((string)((Button)sender).Tag, CultureInfo.InvariantCulture));

    private void RefreshRail()
    {
        int selected = BlocksList.SelectedIndex;
        BlocksList.Items.Clear();
        for (int i = 0; i < contour.Size; i++)
        {
            var b = contour.Block(i);
            var status = (CcStatus)contour.Status(i);
            string kind = (CcKind)b.Kind switch { CcKind.Point => "Точка", CcKind.Arc => "Дуга", _ => "Отрезок" };
            string icon = b.Kind == 0 ? "●" : b.Kind == 2 ? (b.Arc.Direction == 0 ? "↶" : "↷") : "╱";
            if (b.Kind == 1 && status == CcStatus.Solved)
            {
                string[] directions = { "→", "↗", "↑", "↖", "←", "↙", "↓", "↘" };
                int sector = (int)Math.Round(contour.Angle(i) / (Math.PI / 4));
                icon = directions[(sector % 8 + 8) % 8];
            }
            string details = $"{i+1}. {kind} · {StatusWord(status)}\nX {Format(b.X,true)}   Z {Format(b.Z)}";
            if (b.Kind == 1) details += $"\nL {Format(b.Line.Length)}   " +
                (b.Line.A2.State != 0 ? $"a2 {Format(b.Line.A2)}°" : $"a1 {Format(b.Line.A1)}°");
            if (b.Kind == 2) details += $"\nR {Format(b.Radius)} · " + (b.Arc.Direction == 0 ? "против часовой" : "по часовой");
            if (b.Transition != 0) details += $"\n{(b.Transition == 1 ? "Фаска" : "Радиус")} {b.TransitionSize:G}";
            if (blockAllowances.TryGetValue(i, out var allowance))
                details += allowance.Normal
                    ? $"\nПо нормали {Math.Abs(allowance.X):G} мм {(allowance.X < 0 ? "справа" : "слева")}"
                    : $"\nЛокальный припуск X {allowance.X:G} Z {allowance.Z:G}";
            BlocksList.Items.Add(new { Icon = icon, Details = details,
                Stripe = status == CcStatus.Underdetermined ? "SteelBlue" : "Transparent",
                DetailVisibility = railExpanded ? Visibility.Visible : Visibility.Collapsed });
        }
        BlocksList.Items.Add(new { Icon = "End", Details = "Окончание контура", Stripe = "Transparent", DetailVisibility = railExpanded ? Visibility.Visible : Visibility.Collapsed });
        if (selected >= 0 && selected <= contour.Size) BlocksList.SelectedIndex = selected;
    }

    private void RefreshLists()
    {
        allowanceSelections.Clear();
        RefreshRail();
        if (OutputModeBox?.SelectedIndex > 0) RefreshAllowancePreview();
        else Plot.UpdateContour(contour);
        List<string> lines = new();
        for (int i = 0; i < contour.OutputCountScaled(2); i++) lines.Add(contour.OutputLineScaled(i, 2));
        if (OutputModeBox?.SelectedIndex == 0) OutputTextBox.Text = string.Join(Environment.NewLine, lines);
        UpdateProjectTitle();
    }


    private void Clear_Click(object sender, RoutedEventArgs e) {
        if (!MayLeaveProject()) return;
        projectPath = null;
        pendingInput = null;
        ExitEditMode();
        chosenVariantByIndex.Clear();
        chosenArcCenterByIndex.Clear();
        ResetAllowancePreview();
        HideAlternativePanel();
        TransitionSizeBox.Clear();
        TransitionKindBox.SelectedIndex = 0;
        ApproachBox.SelectedIndex = 0;
        contour.Clear(); endSettings = EndSettings.Default; contour.SetEnd(endSettings); blockAllowances.Clear(); RefreshLists(); RefreshKindComboBox();
        ClearInputFields();
        savedState = Snapshot().Encode(); UpdateProjectTitle();
        ResultText.Text = "Контур очищен.";  // поля ввода тоже очищаются (находка приёмки 2026-11-20)
        FocusFirstField();
    }

    private void ClearInputFields()
    {
        previewRunning = true;
        TangentCheck.IsChecked = false;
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

    private static string Format(CcField f, bool scaleX = false)
    {
        if (f.State == 0) return "—";
        if (f.State == 3) return FieldTextGiven(f, scaleX);
        double value = scaleX ? f.Value * 2.0 : f.Value;
        if (f.State == 1) return value.ToString("G", CultureInfo.InvariantCulture);
        double rounded = Math.Round(value, 5);
        return (rounded == 0 ? 0.0 : rounded).ToString("F5", CultureInfo.InvariantCulture);
    }
    private static string StatusWord(CcStatus s) => s switch { CcStatus.Solved => "решён", CcStatus.Multiple => "несколько решений", CcStatus.Underdetermined => "мало данных", _ => "противоречие" };
    private static string StatusMessage(CcStatus s) => s switch { CcStatus.Solved => "Добавлено. Блок решён.", CcStatus.Underdetermined => "Добавлено. Данных мало — блок будет доопределён следующим шагом.", CcStatus.Multiple => "Добавлено. Несколько решений — уточните ввод (например, измените радиус/длину).", _ => "Противоречивые данные: решения нет. Блок не добавлен." };
    private static string AppendMessage(CcAppendResult r) => r switch { CcAppendResult.InvalidTransition => "Переход не помещается на смежных отрезках или не подходит к этому стыку. Проверьте предыдущий блок и размер перехода.", CcAppendResult.Empty => "Контур начинается с точки.", CcAppendResult.Ambiguous => "Точка соединения неоднозначна: предыдущий блок имеет два варианта. Уточните ввод предыдущего или нового блока. Новый блок не добавлен.", CcAppendResult.UnresolvedPrevious => "Предыдущий блок не удаётся доопределить этим блоком. Новый блок не добавлен. Измените предыдущий или введите блок с явной конечной точкой.", CcAppendResult.Contradiction => "Противоречивые данные: решения нет. Блок не добавлен.", CcAppendResult.TailUnresolved => "Цепочка «мало данных» не закрывается этим блоком: нужен явный конец с направлением или осевое направление с перпендикулярной координатой (например, вдоль Z и X=50). Новый блок не добавлен.", _ => "Ошибка добавления." };
}
