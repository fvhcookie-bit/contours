using System.Globalization;

namespace ContoursApp;

internal sealed class BlockEditor : KeypadPage
{
    private readonly Func<CcBlock, BlockAllowance?, Task<bool>> apply;
    private readonly bool adding;
    private readonly Func<CcBlock, CcBlock?> preview;
    private readonly Dictionary<string, Entry> fields = [];
    private Label error = null!;
    private CcBlock input;
    private int index;
    private Entry? focused;
    private Entry? clearedField;
    private bool busy;
    private int axis; // 0: general line, 1: along Z, 2: along X.
    private readonly List<Button> types = [];
    private List<Entry> orderedFields = [];
    private readonly List<Button> transitionTypes = [];
    private readonly List<Button> directionTypes = [];
    private int arcDirection; // 0: против часовой, 1: по часовой.
    private Button? approachButton;
    private int approach;

    public BlockEditor(CcBlock input, int index, bool adding, BlockAllowance? allowance, bool diameter, Func<CcBlock, BlockAllowance?, Task<bool>> apply, Func<CcBlock, CcBlock?> preview)
    {
        this.allowance = allowance; this.diameter = diameter; this.preview = preview;
        this.apply = apply;
        this.adding = adding;
        this.index = index;
        this.input = input;
        approach = input.Approach;
        pad = new NumericPad(HandleKey);
        BackgroundColor = Colors.White;
        BuildForm();
    }

    private BlockAllowance? allowance;
    private readonly bool diameter;
    private Func<BlockAllowance?> readAllowance = () => null;
    private List<Entry> visibleFields = [];
    private readonly NumericPad pad;

    private void BuildForm()
    {
        error = new Label { TextColor = Colors.DarkRed };
        fields.Clear();
        orderedFields = [];
        focused = null;
        if (pad.Parent is Grid previous)
            previous.Remove(pad);
        axis = 0;
        types.Clear();
        transitionTypes.Clear();
        directionTypes.Clear();
        arcDirection = input.Kind == (int)CcKind.Arc ? input.Arc.Direction : 0;
        approachButton = null;
        var form = new VerticalStackLayout { Spacing = 6 };
        var typeBar = new Grid { ColumnSpacing = 5 };
        string[] names = input.Kind == 0 ? ["Точка"] : ["Линия", "Гориз.", "Вертик.", "Дуга"];
        bool arcForm = input.Kind == (int)CcKind.Arc;
        for (int i = 0; i < names.Length; i++)
        {
            int mode = i;
            var type = MobileButtons.Create(names[i], arcForm ? mode == 3 : mode == 0);
            type.HeightRequest = 44;
            type.FontSize = 13;
            // Вид блока меняется только у нового блока: у существующего тип
            // зафиксирован, «Дуга» доступна при добавлении (см. DESIGN_SPEC).
            type.IsEnabled = i == 0 || adding;
            type.Clicked += (_, _) =>
            {
                if (mode == 3) { SwitchToArc(); return; }
                if (arcForm) { SwitchToLine(); return; }
                if (mode != 0 && new[] { mode == 1 ? "X" : "Z", "a1", "a2" }.Any(n => !string.IsNullOrWhiteSpace(fields[n].Text)))
                {
                    error.Text = "Сначала очистите заданные угол и поперечную координату.";
                    return;
                }
                error.Text = "";
                axis = mode;
                for (int j = 0; j < types.Count; j++) MobileButtons.Paint(types[j], j == axis);
                RefreshComputed();
                focused = fields[axis == 1 ? "Z" : "X"];
                FocusNumber(focused);
            };
            types.Add(type);
            typeBar.ColumnDefinitions.Add(new(GridLength.Star));
            typeBar.Add(type, i, 0);
        }
        // Переключение вида нового блока перестраивает форму: X/Z и переход
        // переносятся, линейные размеры и углы сбрасываются (и наоборот).
        void SwitchToArc()
        {
            try
            {
                input = new CcBlock { Kind = (int)CcKind.Arc, X = ReadField("X"), Z = ReadField("Z"),
                    Transition = input.Transition, TransitionSize = input.TransitionSize,
                    Arc = new CcArcInput { Direction = 0 } };
                BuildForm();
            }
            catch (FormatException ex) { error.Text = ex.Message; }
        }

        void SwitchToLine()
        {
            try
            {
                input = new CcBlock { Kind = 1, X = ReadField("X"), Z = ReadField("Z"),
                    Transition = input.Transition, TransitionSize = input.TransitionSize };
                BuildForm();
            }
            catch (FormatException ex) { error.Text = ex.Message; }
        }
        var heading = new Label { Text = $"{(adding ? "Новый блок" : "Блок")} №{index + 1}",
            FontSize = 17, FontAttributes = FontAttributes.Bold, TextColor = Colors.Black, VerticalTextAlignment = TextAlignment.Center };
        var banner = new Grid { HeightRequest = 48 };
        banner.Add(heading);
        banner.Add(error);
        error.BackgroundColor = Color.FromArgb("#FBE4E2");
        error.Padding = new Thickness(8, 0);
        error.FontSize = 13;
        error.IsVisible = false;
        error.PropertyChanged += (_, args) =>
        {
            if (args.PropertyName != nameof(Label.Text)) return;
            error.IsVisible = !string.IsNullOrEmpty(error.Text);
            heading.IsVisible = !error.IsVisible;
        };

        var coords = new Grid { ColumnSpacing = 8, ColumnDefinitions = { new(GridLength.Star), new(GridLength.Star) } };
        coords.Add(Field("X", input.X), 0, 0);
        coords.Add(Field("Z", input.Z), 1, 0);
        form.Add(coords);
        if (input.Kind == (int)CcKind.Line)
        {
            form.Add(Field("Длина", input.Line.Length));
            form.Add(Field("a1", input.Line.A1));

        }
        if (input.Kind == (int)CcKind.Arc)
        {
            // Дуга задаётся свободным набором полей (D-016/D-021): конец X/Z,
            // радиус, центр I/K (I — диаметральная координата, D-036), угол b2.
            form.Add(Field("Радиус", input.Radius));
            // Центр I/K — парой в одну строку, как X/Z (наблюдение владельца).
            var centers = new Grid { ColumnSpacing = 8, ColumnDefinitions = { new(GridLength.Star), new(GridLength.Star) } };
            centers.Add(Field("I", input.Arc.I), 0, 0);
            centers.Add(Field("K", input.Arc.K), 1, 0);
            form.Add(centers);
            form.Add(Field("b2", input.Arc.B2));
            // Направление обхода — выше притупления (наблюдение владельца):
            // сначала направление обхода, ниже — размер и вид перехода.
            form.Add(BuildDirectionBar());
        }
        // Переход задаётся на блоке любого типа, включая дугу (D-053):
        // геометрия дуги остаётся только для просмотра, переход к следующему
        // блоку вводится.
        form.Add(Field("Переход, мм", input.Transition == 0 ? default : new CcField { State = 1, Value = input.TransitionSize }));
        var transitionBar = new Grid { ColumnSpacing = 5, ColumnDefinitions = { new(GridLength.Star), new(GridLength.Star) } };
        string[] transitionNames = ["Фаска", "Радиус"];
        for (int i = 0; i < transitionNames.Length; i++)
        {
            int mode = i + 1;
            var button = MobileButtons.Create(transitionNames[i], (input.Transition == 0 ? 1 : input.Transition) == mode);
            button.HeightRequest = 42;
            button.FontSize = 13;
            button.Clicked += (_, _) =>
            {
                input.Transition = mode;
                for (int j = 0; j < transitionTypes.Count; j++) MobileButtons.Paint(transitionTypes[j], j + 1 == mode);
            };
            transitionTypes.Add(button);
            transitionBar.Add(button, i, 0);
        }
        form.Add(transitionBar);
        if (input.Kind == 0)
        {
            approachButton = MobileButtons.Create($"Подход {new[] { "→ +Z", "↑ +X", "← −Z", "↓ −X" }[approach]}");
            approachButton.HeightRequest = 42;
            approachButton.Clicked += (_, _) =>
            {
                approach = (approach + 1) % 4;
                approachButton.Text = $"Подход {new[] { "→ +Z", "↑ +X", "← −Z", "↓ −X" }[approach]}";
            };
            form.Add(approachButton);
        }
        var cancel = MobileButtons.Create(adding ? "Готово" : "Отмена");
        cancel.Clicked += async (_, _) => { if (!busy) await Navigation.PopModalAsync(); };
        var accept = MobileButtons.Create("Принять блок", true);
        accept.Clicked += async (_, _) => await Accept();
        var layout = new Grid { Padding = 10, RowSpacing = 4,
            RowDefinitions = { new(GridLength.Auto), new(GridLength.Star), new(GridLength.Auto), new(GridLength.Auto) } };
        error.VerticalTextAlignment = TextAlignment.Center;
        var extra = new VerticalStackLayout { Spacing = 6 };
        var primary = orderedFields.ToList();
        if (input.Kind == 1) extra.Add(Field("a2", input.Line.A2));
        var allowanceMode = new Picker { Title = "Припуск блока", TextColor = Colors.Black,
            ItemsSource = new[] { "Общий из End", "По X/Z", "По нормали", "Без припуска" },
            SelectedIndex = allowance == null ? 0 : allowance.X == 0 && allowance.Z == 0 ? 3 : allowance.Normal ? 2 : 1 };
        extra.Add(new Label { Text = "Припуск блока", TextColor = Colors.Black });
        extra.Add(allowanceMode);
        string x = diameter ? "X на диаметр, мм" : "X на радиус, мм";
        const string z = "Смещение Z, мм", n = "Расстояние по нормали, мм";
        double scale = diameter ? 2 : 1;
        View Offset(string name, double value)
        {
            var view = Field(name, value == 0 ? default : new CcField { State = 1, Value = value });
            extra.Add(view);
            return view;
        }
        var xv = Offset(x, allowance is { Normal: false } ? allowance.X * scale : 0);
        var zv = Offset(z, allowance is { Normal: false } ? allowance.Z : 0);
        var side = new Picker { Title = "Сторона по ходу обхода", TextColor = Colors.Black,
            ItemsSource = new[] { "Слева по ходу обхода", "Справа по ходу обхода" },
            SelectedIndex = allowance is { Normal: true, X: > 0 } ? 0 : 1 };
        extra.Add(side);
        var nv = Offset(n, allowance is { Normal: true } ? Math.Abs(allowance.X) : 0);
        readAllowance = () => allowanceMode.SelectedIndex switch
        {
            1 => new BlockAllowance { X = ReadField(x).Value / scale, Z = ReadField(z).Value },
            2 => BlockAllowance.AlongNormal(ReadField(n).Value, side.SelectedIndex == 0),
            3 => new BlockAllowance(),
            _ => null
        };
        var tabs = MobileButtons.Create("● ○   Дополнительно →");
        var mainScroll = new ScrollView { Content = form };
        var extraScroll = new ScrollView { Content = extra };
        void Show(bool second)
        {
            mainScroll.IsVisible = !second;
            extraScroll.IsVisible = second;
            tabs.Text = second ? "← Геометрия   ○ ●" : "● ○   Дополнительно →";
            xv.IsVisible = zv.IsVisible = allowanceMode.SelectedIndex == 1;
            side.IsVisible = nv.IsVisible = allowanceMode.SelectedIndex == 2;
            visibleFields = second ? orderedFields.Except(primary).Where(e =>
                e == fields[x] || e == fields[z] ? xv.IsVisible : e != fields[n] || nv.IsVisible).ToList() : primary;
            focused?.Unfocus();
            focused = visibleFields.FirstOrDefault(e => e.IsEnabled && !e.IsReadOnly);
            if (focused != null) FocusNumber(focused);
        }
        tabs.Clicked += (_, _) => Show(mainScroll.IsVisible);
        allowanceMode.SelectedIndexChanged += (_, _) => Show(true);
        foreach (var scroll in new[] { mainScroll, extraScroll })
        {
            var swipe = new SwipeGestureRecognizer { Direction = scroll == mainScroll ? SwipeDirection.Left : SwipeDirection.Right, Threshold = 55 };
            swipe.Swiped += (_, _) => Show(scroll == mainScroll);
            scroll.GestureRecognizers.Add(swipe);
        }
        bool arc = input.Kind == (int)CcKind.Arc;
        if (arc && !adding)
        {
            typeBar.IsVisible = false;
            coords.IsEnabled = false;
            foreach (var field in primary) field.IsReadOnly = true;
            // Поле перехода остаётся доступным на дуге (D-053): только чтение
            // касается геометрии дуги, переход к следующему блоку вводится.
            if (fields.TryGetValue("Переход, мм", out var transitionEntry))
            {
                transitionEntry.IsReadOnly = false;
                transitionEntry.IsEnabled = true;
            }
            form.Add(new Label { Text = "Геометрия дуги доступна только для просмотра.", TextColor = Colors.Black });
        }
        Show(arc && !adding);
        layout.Add(new VerticalStackLayout { Children = { typeBar, banner, tabs } }, 0, 0);

        layout.Add(mainScroll, 0, 1);
        layout.Add(extraScroll, 0, 1);
        bool leftHanded = Preferences.Default.Get("left-handed", false);
        var actions = new Grid { ColumnSpacing = 8, ColumnDefinitions = { new(new GridLength(leftHanded ? 2 : 1, GridUnitType.Star)), new(new GridLength(leftHanded ? 1 : 2, GridUnitType.Star)) } };
        actions.Add(cancel, leftHanded ? 1 : 0, 0);
        actions.Add(accept, leftHanded ? 0 : 1, 0);
        layout.Add(actions, 0, 2);
        layout.Add(pad, 0, 3);
        Content = layout;
        RefreshComputed();
        if (arc && !adding) return;
        var first = primary.First(e => !e.IsReadOnly);
        focused = first;
        first.Loaded += (_, _) => FocusNumber(first);
        Dispatcher.Dispatch(() => FocusNumber(first));
    }

    private static void FocusNumber(Entry entry)
    {
        if (entry.Handler?.PlatformView is Android.Widget.EditText native)
        {
            native.ShowSoftInputOnFocus = false;
            native.RequestFocus();
            native.SetSelection(native.Text?.Length ?? 0);
        }
    }

    private View Field(string name, CcField field)
    {
        bool coord = name is "X" or "Z";
        double value = name is "X" or "I" ? field.Value * 2 : field.Value;
        string shown = field.State == 3 ? (value < 0 ? "--" : "++") + Math.Abs(value).ToString("R", CultureInfo.InvariantCulture)
                                       : value.ToString("R", CultureInfo.InvariantCulture);
        var entry = new PadEntry { Text = field.State == 0 ? "" : shown, Keyboard = Keyboard.Default, TextColor = Colors.Black, FontSize = 18, HeightRequest = 50 };
        if (name == "Переход, мм") entry.Placeholder = "Пусто — выключено";
        entry.Completed += (_, _) => AdvanceField();
        entry.Focused += (_, _) =>
        {
            focused = entry;
            if (clearedField != null && clearedField != entry)
            {
                clearedField = null;
                RefreshComputed();
            }
        };
        orderedFields.Add(entry);
        entry.TextChanged += (_, e) =>
        {
            string text = e.NewTextValue ?? "";
            if (!text.EndsWith('=')) { RefreshComputed(); return; }
            if (!MobileNumber.Calculate(text[..^1], coord, out string result))
            {
                error.Text = $"Проверьте выражение в поле {name}.";
                return;
            }
            entry.Text = result;
            entry.CursorPosition = entry.Text.Length;
            RefreshComputed();
            error.Text = "";
        };
        fields.Add(name, entry);
        var frame = new Border { Stroke = Color.FromArgb("#9E9E9E"), StrokeThickness = 1,
            Padding = new Thickness(7, 0), Content = entry, HeightRequest = 56 };
        entry.Focused += (_, _) => frame.Stroke = Color.FromArgb("#0B5CAD");
        entry.Unfocused += (_, _) => frame.Stroke = Color.FromArgb("#9E9E9E");
        return new VerticalStackLayout { Spacing = 2, Children = { new Label { Text = name switch {
            "X" => "X, мм (диаметр)", "Z" => "Z, мм", "Длина" => "Длина, мм", "Переход, мм" => "Переход к следующему блоку, мм",
            "Радиус" => "Радиус, мм", "I" => "I — центр X, мм (диаметр)", "K" => "K — центр Z, мм",
            "b2" => "b2 — угол раскрытия дуги, °",
            "a1" => "a1 — угол от оси Z, °", "a2" => "a2 — от направления предыдущего, °",
            _ => name },
            FontSize = 14, TextColor = Colors.Black }, frame } };
    }

    private void HandleKey(string key)
    {
        if (key == "Enter") { AdvanceField(); return; }
        if (focused is not Entry entry || entry.IsReadOnly) return;
        string text = entry.Text ?? "";
        if (key == "=")
        {
            bool coordinate = fields.TryGetValue("X", out var xField) && focused == xField ||
                              fields.TryGetValue("Z", out var zField) && focused == zField;
            if (!MobileNumber.Calculate(text, coordinate, out string result))
            { error.Text = "Проверьте выражение в текущем поле."; return; }
            entry.Text = result; entry.CursorPosition = result.Length; error.Text = ""; RefreshComputed(); return;
        }
        if (entry.IsReadOnly) return;
        var native = entry.Handler?.PlatformView as Android.Widget.EditText;
        int anchor = native?.SelectionStart ?? entry.CursorPosition;
        int end = native?.SelectionEnd ?? (entry.CursorPosition + entry.SelectionLength);
        if (anchor < 0 || end < 0) anchor = end = text.Length;
        var edit = PadInput.Edit(text, Math.Min(anchor, end), Math.Abs(end - anchor), key);
        clearedField = edit.Text.Length == 0 ? entry : null;
        entry.Text = edit.Text;
        if (native != null) native.SetSelection(edit.Cursor);
        else entry.CursorPosition = edit.Cursor;
    }

    private void AdvanceField()
    {
        if (focused is not Entry current) return;
        string name = fields.First(pair => pair.Value == current).Key;
        try
        {
            _ = ReadField(name);
            if (!string.IsNullOrWhiteSpace(current.Text) &&
                MobileNumber.Calculate(current.Text, name is "X" or "Z" or "Переход, мм", out string result))
                current.Text = result;
        }
        catch (FormatException ex) { error.Text = ex.Message; return; }
        error.Text = "";
        RefreshComputed();
        int next = PadInput.Next(visibleFields.IndexOf(current), visibleFields.Select(e => e.IsEnabled && !e.IsReadOnly).ToArray());
        if (next >= 0) { focused = visibleFields[next]; FocusNumber(focused); }
    }

    // Лента направления обхода дуги: «Против часовой» / «По часовой» (D-016).
    private View BuildDirectionBar()
    {
        var directionBar = new Grid { ColumnSpacing = 5, ColumnDefinitions = { new(GridLength.Star), new(GridLength.Star) } };
        string[] directionNames = ["Против часовой", "По часовой"];
        for (int i = 0; i < directionNames.Length; i++)
        {
            int mode = i;
            var button = MobileButtons.Create(directionNames[i], arcDirection == mode);
            button.HeightRequest = 42;
            button.FontSize = 13;
            button.Clicked += (_, _) =>
            {
                arcDirection = mode;
                for (int j = 0; j < directionTypes.Count; j++) MobileButtons.Paint(directionTypes[j], j == mode);
            };
            directionTypes.Add(button);
            directionBar.Add(button, i, 0);
        }
        return directionBar;
    }

    private CcBlock Draft()
    {
        var draft = input;
        draft.X = ReadField("X");
        draft.Z = ReadField("Z");
        if (input.Kind == 1)
        {
            draft.Line.Length = ReadField("Длина");
            draft.Line.A1 = ReadField("a1");
            draft.Line.A2 = ReadField("a2");
        }
        if (input.Kind == (int)CcKind.Arc)
        {
            draft.Radius = ReadField("Радиус");
            draft.Arc.I = ReadField("I");
            draft.Arc.K = ReadField("K");
            draft.Arc.B2 = ReadField("b2");
            draft.Arc.Direction = arcDirection;
        }
        // Чтение перехода из поля формы в черновик блока (D-044.3, D-053):
        // доступно и для дуги — геометрия дуги только для просмотра,
        // переход к следующему блоку вводится.
        ApplyTransition(draft);
        if (input.Kind == 0) draft.Approach = approach;
        if (axis != 0)
        {
            var fixedCoordinate = new CcField { State = 3, Value = 0 };
            if (axis == 1) draft.X = fixedCoordinate; else draft.Z = fixedCoordinate;
            draft.Line.A1 = new CcField { State = 1, Value = axis == 1 ? 0 : 90 };
            draft.Line.A2 = default;
        }
        return draft;
    }

    private void RefreshComputed()
    {
        if (input.Kind == (int)CcKind.Arc) { RefreshComputedArc(); return; }
        if (input.Kind != 1 || !fields.ContainsKey("a2") || !fields.ContainsKey("Переход, мм")) return;
        CcBlock? solved = null;
        try { solved = preview(Draft()); }
        catch (FormatException) { /* Still typing an expression. */ }
        catch (InvalidDataException) { /* Waiting for an earlier choice. */ }
        foreach (var (name, entry) in fields)
        {
            if (name is not ("X" or "Z" or "Длина" or "a1" or "a2")) continue;
            CcField value = name switch { "X" => solved?.X ?? default, "Z" => solved?.Z ?? default,
                "Длина" => solved?.Line.Length ?? default, "a1" => solved?.Line.A1 ?? default,
                _ => solved?.Line.A2 ?? default };
            bool calculated = entry != clearedField && string.IsNullOrWhiteSpace(entry.Text) && value.State != 0;
            entry.Placeholder = calculated ? (name == "X" ? 2 * value.Value : value.Value).ToString("0.#####", CultureInfo.InvariantCulture) : "";
            entry.PlaceholderColor = Color.FromArgb("#595959");
            bool otherAngleGiven = name is "a1" or "a2" && string.IsNullOrEmpty(entry.Text) &&
                !string.IsNullOrWhiteSpace(fields[name == "a1" ? "a2" : "a1"].Text);
            bool fixedAxis = IsFixed(name) || otherAngleGiven;
            entry.IsEnabled = !fixedAxis;
            entry.IsReadOnly = calculated || fixedAxis;
            if (axis != 0 && name == "a1") entry.Placeholder = axis == 1 ? "0" : "90";
            entry.BackgroundColor = calculated || fixedAxis ? Color.FromArgb("#E6E6E6") : Colors.White;
        }
    }

    // Серые вычисленные поля дуги: центр, радиус, конец и угол b2 — по предпросмотру.
    private void RefreshComputedArc()
    {
        CcBlock? arcSolved = null;
        try { arcSolved = preview(Draft()); }
        catch (FormatException) { /* Still typing an expression. */ }
        catch (InvalidDataException) { /* Waiting for an earlier choice. */ }
        foreach (var (name, entry) in fields)
        {
            if (name is not ("X" or "Z" or "Радиус" or "I" or "K" or "b2")) continue;
            CcField value = name switch { "X" => arcSolved?.X ?? default, "Z" => arcSolved?.Z ?? default,
                "Радиус" => arcSolved?.Radius ?? default, "I" => arcSolved?.Arc.I ?? default,
                "K" => arcSolved?.Arc.K ?? default, _ => arcSolved?.Arc.B2 ?? default };
            bool calculated = entry != clearedField && string.IsNullOrWhiteSpace(entry.Text) && value.State != 0;
            entry.Placeholder = calculated ? (name is "X" or "I" ? 2 * value.Value : value.Value).ToString("0.#####", CultureInfo.InvariantCulture) : "";
            entry.PlaceholderColor = Color.FromArgb("#595959");
            entry.IsReadOnly = calculated;
            entry.BackgroundColor = calculated ? Color.FromArgb("#E6E6E6") : Colors.White;
        }
    }

    private bool IsFixed(string name) => axis != 0 &&
        (name is "a1" or "a2" || name == (axis == 1 ? "X" : "Z"));

    private CcField ReadField(string name)
    {
        if (IsFixed(name)) return default;
        var text = fields[name].Text ?? "";
        if (string.IsNullOrWhiteSpace(text)) return default;
        if (!MobileNumber.Read(text, name is "X" or "Z", out double number, out bool relative))
            throw new FormatException($"Проверьте поле {name}.");
        if (relative && index == 0) throw new FormatException("Для приращения нужна предыдущая точка.");
        if (name == "Переход, мм" && number <= 0) throw new FormatException("Размер перехода должен быть положительным числом.");
        return new CcField { State = relative ? 3 : 1, Value = name is "X" or "I" ? number / 2 : number };
    }

    // Переход из поля формы в черновик: для дуги вызывается отдельно, чтобы
    // не трогать геометрию (Computed остаётся Computed, D-042/D-053).
    private void ApplyTransition(CcBlock draft)
    {
        draft.Transition = input.Transition == 0 ? 1 : input.Transition;
        var transitionSize = ReadField("Переход, мм");
        if (transitionSize.State == 0)
        {
            draft.Transition = 0;
            draft.TransitionSize = 0;
        }
        else
        {
            if (transitionSize.Value <= 0) throw new FormatException("Размер перехода должен быть положительным числом.");
            draft.TransitionSize = transitionSize.Value;
        }
    }

    private async Task Accept()
    {
        if (busy) return;
        busy = true;
        try
        {
            CcBlock draft;
            if (input.Kind == (int)CcKind.Arc && !adding)
            {
                // Правка существующей дуги: геометрия не перечитывается из
                // полей — применяются только вид и размер перехода (D-053).
                // У новой дуги поля читает Draft().
                draft = input;
                ApplyTransition(draft);
            }
            else
            {
                draft = Draft();
            }
            error.Text = "";
            if (!await apply(draft, readAllowance())) return;
            if (!adding) { await Navigation.PopModalAsync(); return; }
            allowance = null;
            index++;
            input = new CcBlock { Kind = 1, Transition = draft.Transition, TransitionSize = draft.TransitionSize };
            BuildForm();
        }
        catch (Exception ex) { error.Text = ex.Message; }
        finally { busy = false; }
    }
}
