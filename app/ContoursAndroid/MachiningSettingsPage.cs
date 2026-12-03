using System.Globalization;

namespace ContoursApp;

// Both project-wide and block-specific settings use the construction keypad.
internal sealed class MachiningSettingsPage : ContentPage
{
    private readonly VerticalStackLayout form = new() { Padding = 12, Spacing = 6 };
    private readonly List<PadEntry> fields = [];
    private PadEntry? active;

    internal MachiningSettingsPage(EndSettings source, Action<EndSettings> apply)
    {
        Title = "End";
        Heading("End · Завершение контура");
        var transition = Choice("Переход", ["Без перехода", "Фаска", "Скругление"], source.Transition);
        var direction = Choice("Направление выхода", ["→ +Z", "↑ +X", "← −Z", "↓ −X"], source.Direction);
        var size = Number("Размер перехода, мм", source.Size);
        void TransitionChanged() => size.IsEnabled = direction.IsEnabled = transition.SelectedIndex != 0;
        transition.SelectedIndexChanged += (_, _) => TransitionChanged();
        TransitionChanged();

        Heading("Припуск на весь контур");
        bool diameter = source.Diameter;
        var units = MobileButtons.Create(diameter ? "X на диаметр" : "X на радиус");
        form.Add(units);
        var x = Number("Припуск X, мм", source.GlobalX * (diameter ? 2 : 1));
        var z = Number("Припуск Z, мм", source.GlobalZ);
        var left = Side("Сторона припуска по ходу обхода", source.Left);
        units.Clicked += async (_, _) =>
        {
            try
            {
                double value = Read(x);
                x.Text = Format(diameter ? value / 2 : value * 2);
                diameter = !diameter;
                units.Text = diameter ? "X на диаметр" : "X на радиус";
            }
            catch (FormatException ex) { await DisplayAlertAsync("Припуск X", ex.Message, "Закрыть"); }
        };

        Heading("Коррекция инструмента");
        var enabled = Choice("Расчёт траектории", ["Выключен", "Включён"], source.ToolEnabled ? 1 : 0);
        var radius = Number("Радиус вершины, мм", source.ToolRadius);
        var tool = Choice("Ориентация условной вершины", ["T1 ↗", "T2 ↖", "T3 ↙", "T4 ↘", "T5 →", "T6 ↑", "T7 ←", "T8 ↓"], source.ToolTip - 1);
        var toolLeft = Side("Сторона коррекции по ходу обхода", source.ToolLeft);
        void ToolChanged() => radius.IsEnabled = tool.IsEnabled = toolLeft.IsEnabled = enabled.SelectedIndex == 1;
        enabled.SelectedIndexChanged += (_, _) => ToolChanged();
        ToolChanged();

        Finish(() =>
        {
            double gx = Read(x), gz = Read(z);
            if (gx < 0 || gz < 0) throw new FormatException("Общий припуск должен быть неотрицательным.");
            double transitionSize = size.IsEnabled ? Read(size) : 0;
            if (size.IsEnabled && transitionSize <= 0) throw new FormatException("Введите положительный размер перехода.");
            double r = radius.IsEnabled ? Read(radius) : source.ToolRadius;
            if (r < 0) throw new FormatException("Радиус вершины должен быть неотрицательным.");
            apply(source with { Transition = transition.SelectedIndex, Direction = direction.SelectedIndex,
                Size = transitionSize, GlobalX = diameter ? gx / 2 : gx, GlobalZ = gz, Left = left.SelectedIndex == 0,
                Diameter = diameter, ToolEnabled = enabled.SelectedIndex == 1, ToolRadius = r,
                ToolTip = tool.SelectedIndex + 1, ToolLeft = toolLeft.SelectedIndex == 0 });
        });
    }

    internal MachiningSettingsPage(int index, BlockAllowance? source, bool diameter, Action<BlockAllowance?> apply)
    {
        Title = "Припуск блока";
        Heading($"Припуск блока №{index + 1}");
        var mode = Choice("Способ", ["Из End", "По X/Z", "По нормали"], source == null ? 0 : source.Normal ? 2 : 1);
        var x = Number(diameter ? "Смещение X на диаметр, мм" : "Смещение X на радиус, мм",
            source is { Normal: false } ? source.X * (diameter ? 2 : 1) : 0);
        var z = Number("Смещение Z, мм", source is { Normal: false } ? source.Z : 0);
        var n = Number("Смещение по нормали (+ влево), мм", source is { Normal: true } ? source.X : 0);
        void Changed()
        {
            x.IsEnabled = z.IsEnabled = mode.SelectedIndex == 1;
            n.IsEnabled = mode.SelectedIndex == 2;
        }
        mode.SelectedIndexChanged += (_, _) => Changed();
        Changed();
        Finish(() => apply(mode.SelectedIndex switch
        {
            1 => new BlockAllowance { X = Read(x) / (diameter ? 2 : 1), Z = Read(z) },
            2 => new BlockAllowance { Normal = true, X = Read(n) },
            _ => null
        }));
    }

    private void Heading(string text) => form.Add(new Label { Text = text, FontSize = 19,
        FontAttributes = FontAttributes.Bold, TextColor = Colors.Black });
    private Picker Side(string title, bool left) => Choice(title, ["Слева", "Справа"], left ? 0 : 1);

    private Picker Choice(string title, string[] choices, int index)
    {
        var picker = new Picker { ItemsSource = choices, SelectedIndex = index, Title = title, TextColor = Colors.Black };
        Row(title, picker);
        return picker;
    }

    private PadEntry Number(string label, double value)
    {
        var entry = new PadEntry { Text = Format(value), TextColor = Colors.Black, FontSize = 18, HeightRequest = 48 };
        entry.Focused += (_, _) => active = entry;
        fields.Add(entry);
        Row(label, entry);
        return entry;
    }

    private void Row(string label, View value)
    {
        SemanticProperties.SetDescription(value, label);
        var row = new Grid { ColumnSpacing = 8, ColumnDefinitions = { new(GridLength.Star), new(GridLength.Star) } };
        row.Add(new Label { Text = label, TextColor = Colors.Black, VerticalTextAlignment = TextAlignment.Center }, 0, 0);
        row.Add(value, 1, 0);
        form.Add(row);
    }

    private static string Format(double value) => value.ToString("R", CultureInfo.InvariantCulture);
    private static double Read(Entry field)
    {
        if (string.IsNullOrWhiteSpace(field.Text)) return 0;
        if (NumericExpression.TryRead(field.Text, out double value) && double.IsFinite(value)) return value;
        throw new FormatException($"Проверьте поле «{SemanticProperties.GetDescription(field)}».");
    }

    private async void Press(string key)
    {
        var entry = active is { IsEnabled: true } ? active : fields.FirstOrDefault(f => f.IsEnabled);
        if (entry == null) return;
        entry.Focus();
        if (key is "Enter" or "=")
        {
            try
            {
                if (!string.IsNullOrWhiteSpace(entry.Text))
                {
                    entry.Text = Format(Read(entry));
                    entry.CursorPosition = entry.Text.Length;
                }
                if (key == "Enter")
                {
                    int next = PadInput.Next(fields.IndexOf(entry), fields.Select(f => f.IsEnabled).ToArray());
                    if (next >= 0) fields[next].Focus();
                }
            }
            catch (FormatException ex) { await DisplayAlertAsync(Title ?? "Ввод", ex.Message, "Закрыть"); }
            return;
        }
        string text = entry.Text ?? "";
        var native = entry.Handler?.PlatformView as Android.Widget.EditText;
        int a = native?.SelectionStart ?? entry.CursorPosition, b = native?.SelectionEnd ?? (a + entry.SelectionLength);
        if (a < 0 || b < 0) a = b = text.Length;
        var edit = PadInput.Edit(text, Math.Min(a, b), Math.Abs(a - b), key);
        entry.Text = edit.Text;
        if (native != null) native.SetSelection(edit.Cursor);
        else entry.CursorPosition = edit.Cursor;
    }

    private void Finish(Action apply)
    {
        BackgroundColor = Colors.White;
        var cancel = MobileButtons.Create("Отмена");
        var accept = MobileButtons.Create("Принять", true);
        var actions = new Grid { ColumnSpacing = 6, ColumnDefinitions = { new(GridLength.Star), new(GridLength.Star) } };
        actions.Add(cancel, 0, 0);
        actions.Add(accept, 1, 0);
        cancel.Clicked += async (_, _) => await Navigation.PopModalAsync();
        accept.Clicked += async (_, _) =>
        {
            if (!accept.IsEnabled) return;
            try
            {
                accept.IsEnabled = false;
                apply();
                await Navigation.PopModalAsync();
            }
            catch (Exception ex) when (ex is FormatException or InvalidDataException or InvalidOperationException)
            { await DisplayAlertAsync(Title ?? "Проверьте параметры", ex.Message, "Закрыть"); }
            finally { accept.IsEnabled = true; }
        };
        var layout = new Grid { RowDefinitions = { new(GridLength.Star), new(GridLength.Auto), new(GridLength.Auto) } };
        layout.Add(new ScrollView { Content = form }, 0, 0);
        layout.Add(actions, 0, 1);
        layout.Add(new NumericPad(Press), 0, 2);
        Content = layout;
    }
}
