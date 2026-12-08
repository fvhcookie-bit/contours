namespace ContoursApp;

internal sealed class App : Application
{
    protected override Window CreateWindow(IActivationState? activationState) => new(new Viewer());
}

internal sealed class Viewer : ContentPage
{
    private readonly ProfileDrawing drawing = new();
    private readonly GraphicsView graph = new();
    private readonly HorizontalStackLayout blocks = new();
    private readonly Label listing = new() { FontFamily = "monospace", TextColor = Colors.Black };
    private readonly ScrollView output;
    private readonly Label previewNote = new() { TextColor = Color.FromArgb("#1976D2"), IsVisible = false };
    private readonly Picker outputChoice;
    private readonly Button endMarker;
    private readonly AllowanceSelections allowanceSelections = new();
    private readonly VerticalStackLayout jointChoices = new();
    private readonly Label filename = new() { Text = "Откройте проект .contour", TextColor = Colors.Black };
    private readonly Label status = new() { Text = "Контур пуст", TextColor = Colors.DimGray, Padding = 10 };
    private ContourDocument document = EmptyProject();
    private bool modified;
    private AndroidProjectFile? currentFile;
    private readonly Grid drawer = new() { IsVisible = false, BackgroundColor = Color.FromArgb("#66000000") };
    private bool fileAction;
    private CcProfilePart[]? allowanceParts;
    private int selectedBlock = -1;

    private readonly Button add = MobileButtons.Create("Добавить блок", true);
    private static ContourDocument EmptyProject() => new() { Version = 1, Blocks = [] };

    public Viewer()
    {
        BackgroundColor = Colors.White;

        graph.Drawable = drawing;
        graph.HandlerChanging += (_, e) =>
        {
            if (e.OldHandler?.PlatformView is Android.Views.View oldView) oldView.Touch -= Navigate;
            drawing.Viewport.EndGesture();
        };
        graph.HandlerChanged += (_, _) =>
        {
            if (graph.Handler?.PlatformView is Android.Views.View view) view.Touch += Navigate;
        };
        var menu = MobileButtons.Create("☰");
        SemanticProperties.SetDescription(menu, "Меню проекта");
        menu.Clicked += (_, _) => drawer.IsVisible = true;
        var contourTab = MobileButtons.Create("Контур");
        var outputTab = MobileButtons.Create("Вывод");
        outputChoice = new Picker { Title = "Результат", ItemsSource = new[] { "Исходный профиль", "Профиль с припуском", "Траектория инструмента" }, SelectedIndex = 0, TextColor = Colors.Black };
        outputChoice.SelectedIndexChanged += (_, _) =>
        {
            jointChoices.Clear();
            RestoreAllowanceChoices();
            int result = outputChoice.SelectedIndex;
            if (result != 0) RefreshAllowanceOutput(result == 2);
            else { listing.Text = originalText; previewNote.IsVisible = false; }
            if (result == 0) drawing.PreviewParts = [];
            graph.Invalidate();
        };
        endMarker = MobileButtons.Create("End");
        endMarker.Clicked += async (_, _) => await OpenEndSettings();
        var outputPanel = new VerticalStackLayout { Spacing = 8, Children = { outputChoice, jointChoices, listing } };
        output = new ScrollView { Content = outputPanel, IsVisible = false };
        void ShowTab(bool showOutput)
        {
            graph.IsVisible = !showOutput;
            output.IsVisible = showOutput;
            MobileButtons.Paint(contourTab, !showOutput);
            MobileButtons.Paint(outputTab, showOutput);
        }
        contourTab.Clicked += (_, _) => ShowTab(false);
        outputTab.Clicked += (_, _) => ShowTab(true);
        add.Clicked += async (_, _) => await EditBlock(document.Blocks.Count);
        var tabs = new Grid { ColumnSpacing = 4,
            ColumnDefinitions = { new(48), new(GridLength.Star), new(GridLength.Star) } };
        tabs.Add(menu, 0, 0);
        tabs.Add(contourTab, 1, 0);
        tabs.Add(outputTab, 2, 0);
        var layout = new Grid { Padding = 8, RowSpacing = 6,
            RowDefinitions = { new(GridLength.Auto), new(GridLength.Auto), new(GridLength.Star),
                               new(GridLength.Auto), new(GridLength.Auto) } };
        layout.Add(tabs, 0, 0);
        layout.Add(new ScrollView { Orientation = ScrollOrientation.Horizontal, Content = blocks }, 0, 1);
        layout.Add(graph, 0, 2);
        layout.Add(output, 0, 2);
        layout.Add(new VerticalStackLayout { Children = { status, previewNote } }, 0, 3);
        layout.Add(add, 0, 4);
        BuildDrawer();
        var root = new Grid();
        root.Add(layout);
        root.Add(drawer);
        ShowTab(false);
        Content = root;
    }

    private void Navigate(object? sender, Android.Views.View.TouchEventArgs args)
    {
        if (args.Event is not { } e || sender is not Android.Views.View view) return;
        args.Handled = true;
        var action = e.ActionMasked;
        if (action is Android.Views.MotionEventActions.Up or Android.Views.MotionEventActions.Cancel)
        {
            drawing.Viewport.EndGesture();
            return;
        }
        int skip = action == Android.Views.MotionEventActions.PointerUp ? e.ActionIndex : -1;
        int count = e.PointerCount - (skip >= 0 ? 1 : 0);
        if (count is < 1 or > 2) { drawing.Viewport.EndGesture(); return; }
        int first = skip == 0 ? 1 : 0;
        double x = e.GetX(first), y = e.GetY(first), span = 0;
        if (count == 2)
        {
            int second = skip is 0 or 1 ? 2 : 1;
            double dx = e.GetX(second) - x, dy = e.GetY(second) - y;
            span = double.Hypot(dx, dy);
            x += dx / 2;
            y += dy / 2;
        }
        double density = view.Resources!.DisplayMetrics!.Density;
        x = (x - view.Width / 2.0) / density;
        y = (y - view.Height / 2.0) / density;
        if (drawing.Viewport.Track(count, x, y, span, action == Android.Views.MotionEventActions.Move))
            graph.Invalidate();
    }

    private string originalText = "";
    private string allowanceText = "";

    private void RestoreAllowanceChoices()
    {
        allowanceSelections.Clear();
        if (document.AllowanceChoices is { } choices)
            for (int i = 0; i < choices.Length; i++) allowanceSelections.Select(i, choices[i]);
    }

    private async Task OpenEndSettings()
    {
        await Navigation.PushModalAsync(new MachiningSettingsPage(document.End, settings =>
        {
            var candidate = new ContourDocument { Version = document.Version, Blocks = document.Blocks, Pending = document.Pending, End = settings };
            var old = document.End;
            bool changed = old.GlobalX != settings.GlobalX || old.GlobalZ != settings.GlobalZ ||
                old.Left != settings.Left || old.Diameter != settings.Diameter;
            Install(candidate, filename.Text, selectedBlock);
            if (settings.ToolEnabled && (!old.ToolEnabled || old.ToolTip != settings.ToolTip ||
                old.ToolRadius != settings.ToolRadius || old.ToolLeft != settings.ToolLeft))
                outputChoice.SelectedIndex = 2;
            else if (changed || (!settings.ToolEnabled && outputChoice.SelectedIndex == 2))
                outputChoice.SelectedIndex = 1;
            modified = true;
        }));
    }

    private void RefreshAllowanceOutput(bool tool)
    {
        jointChoices.Clear();
        try
        {
            using var contour = ProjectReplay.Build(document);
            (allowanceParts, allowanceText) = document.End.Calculate(contour, document.Blocks, tool, allowanceSelections.Values);
            listing.Text = allowanceText;
        }
        catch (AllowanceChoiceException choice)
        {
            allowanceParts = null;
            listing.Text = choice.Message;
            for (int i = 0; i < choice.Points.Length; i++)
            {
                int index = i;
                var button = MobileButtons.Create(AllowanceSelections.Label(i, choice.Points[i]));
                button.Clicked += (_, _) =>
                {
                    allowanceSelections.Select(choice.Boundary, index);
                    document.AllowanceChoices = allowanceSelections.Values;
                    RefreshAllowanceOutput(tool);
                };
                jointChoices.Add(button);
            }
        }
        catch (Exception ex) when (ex is InvalidOperationException or InvalidDataException)
        {
            allowanceParts = null;
            listing.Text = ex.Message;
        }
        previewNote.IsVisible = true;
        previewNote.Text = allowanceParts == null ? "Расчёт не завершён. Откройте «Вывод»."
            : tool ? "Синим показана траектория инструмента" : "Синим показаны участки с припуском";
        drawing.PreviewParts = document.Overlay(drawing.Parts, allowanceParts ?? [], tool);
        graph.Invalidate();
    }

    private void BuildDrawer()
    {
        drawer.ColumnDefinitions.Add(new(new GridLength(4, GridUnitType.Star)));
        drawer.ColumnDefinitions.Add(new(GridLength.Star));
        var outside = new BoxView { Color = Colors.Transparent };
        var close = new TapGestureRecognizer();
        close.Tapped += (_, _) => drawer.IsVisible = false;
        outside.GestureRecognizers.Add(close);
        drawer.Add(outside, 1, 0);
        var panel = new VerticalStackLayout { Padding = 12, Spacing = 6 };
        var scroll = new ScrollView { BackgroundColor = Colors.White, Content = panel };
        drawer.Add(scroll);
        panel.Add(new Label { Text = "Меню проекта", TextColor = Colors.Black, FontAttributes = FontAttributes.Bold, FontSize = 20 });
        panel.Add(filename);
        Command("Новый контур", async () =>
        {
            if (!await CanReplace()) return;
            Install(new ContourDocument { Version = 1, Blocks = [], End = document.End }, "Новый контур");
            currentFile = null;
            modified = false;
        });
        Command("Сохранить", async () => { await Save(false); });
        Command("Сохранить как…", async () => { await Save(true); });
        Command("Загрузить", async () =>
        {
            var file = await AndroidProjectFile.PickAsync(false, "");
            if (file == null || !await CanReplace()) return;
            Install(file.Read(), file.Name);
            outputChoice.SelectedIndex = document.End.GlobalX != 0 || document.End.GlobalZ != 0 ||
                document.Blocks.Any(b => b.Allowance != null) ? 1 : 0;
            currentFile = file;
            modified = false;
        });
        Command("Настройки", async () =>
        {
            string? answer = await DisplayActionSheetAsync("Под какую руку расположить кнопку принятия?", "Отмена", null,
                "Под правую", "Под левую");
            if (answer is "Под левую" or "Под правую") Preferences.Default.Set("left-handed", answer == "Под левую");
        });
        Command("Справка", () => Navigation.PushModalAsync(new HelpPage()));
        Command("О приложении", () => Navigation.PushModalAsync(new AboutPage()));

        void Command(string title, Func<Task> action)
        {
            var button = MobileButtons.Create(title);
            button.Clicked += async (_, _) =>
            {
                if (fileAction) return;
                fileAction = true;
                drawer.IsVisible = false;
                try { await action(); }
                catch (OperationCanceledException) { }
                catch (Exception ex) { await DisplayAlertAsync(title, ex.Message, "Закрыть"); }
                finally { fileAction = false; }
            };
            panel.Add(button);
        }
    }

    private async Task<bool> Save(bool saveAs)
    {
        var file = saveAs || currentFile == null
            ? await AndroidProjectFile.PickAsync(true, currentFile?.Name ?? "Контур.contour") : currentFile;
        if (file == null) return false;
        file.Write(document);
        currentFile = file;
        filename.Text = file.Name;
        modified = false;
        status.Text = "Сохранено: " + file.Name;
        return true;
    }

    private async Task<bool> CanReplace()
    {
        if (!modified) return true;
        var choice = await DisplayActionSheetAsync("Сохранить изменения текущего контура?", "Отмена", null,
            "Сохранить", "Продолжить без сохранения");
        return choice == "Продолжить без сохранения" || choice == "Сохранить" && await Save(false);
    }

    protected override bool OnBackButtonPressed()
    {
        if (!drawer.IsVisible) return base.OnBackButtonPressed();
        drawer.IsVisible = false;
        return true;
    }

    private async Task EditBlock(int index)
    {
        if (index < 0 || index > document.Blocks.Count) return;
        var input = index == document.Blocks.Count
            ? new CcBlock { Kind = index == 0 ? (int)CcKind.Point : (int)CcKind.Line }
            : document.Blocks[index].Input;
        if (index == document.Blocks.Count && index > 0)
        {
            var previous = document.Blocks[index - 1].Input;
            input.Transition = previous.Transition;
            input.TransitionSize = previous.TransitionSize;
        }
        bool adding = index == document.Blocks.Count;
        async Task<bool> Apply(CcBlock value, BlockAllowance? allowance)
        {
            async Task<int?> Choose(string title, string[] variants)
            {
                var choice = new VariantPage(title, variants);
                await Navigation.PushModalAsync(choice);
                return await choice.Result;
            }
            var candidate = value.Kind == (int)CcKind.Arc
                ? BlockTransaction.Clone(document)
                : await BlockTransaction.Apply(document, index, value, Choose);
            if (candidate == null) return false;
            bool changed = candidate.Blocks[index].Allowance != allowance;
            candidate.Blocks[index].Allowance = allowance;
            candidate.AllowanceChoices = document.AllowanceChoices;
            Install(candidate, filename.Text == "Откройте проект .contour" ? "Новый контур" : filename.Text, index);
            if (changed) outputChoice.SelectedIndex = 1;
            if (adding) index++;
            modified = true;
            return true;
        }
        await Navigation.PushModalAsync(new BlockEditor(input, index, adding, adding ? null : document.Blocks[index].Allowance, document.End.Diameter, Apply, draft => MobilePreview.Calculate(document, index, draft)));
    }

    private void Install(ContourDocument candidate, string? title, int selected = -1)
    {
        var previousResult = outputChoice.SelectedIndex;
        document = candidate;
        using var contour = ProjectReplay.Build(candidate);
        var parts = contour.Profile();
        RestoreAllowanceChoices();
        jointChoices.Clear();
        var lines = Enumerable.Range(0, contour.OutputCountScaled(2)).Select(i => contour.OutputLineScaled(i, 2));
        var text = string.Join(Environment.NewLine, lines);
        allowanceParts = null; allowanceText = ""; drawing.PreviewParts = [];
        var buttons = new List<Button>();
        for (int i = 0; i < contour.Size; i++)
        {
            int index = i;
            var block = contour.Block(i);
            var blockStatus = (CcStatus)contour.Status(i);
            string symbol = block.Kind switch
            {
                0 => "●",
                2 => block.Arc.Direction == 0 ? "↶" : "↷",
                1 when blockStatus == CcStatus.Solved => new[] { "→", "↗", "↑", "↖", "←", "↙", "↓", "↘" }[
                    (((int)Math.Round(contour.Angle(i) / (Math.PI / 4)) % 8) + 8) % 8],
                _ => "╱"
            };
            var button = new Button { Text = $"{i + 1} {symbol}", TextColor = Colors.Black,
                BackgroundColor = blockStatus == CcStatus.Underdetermined ? Color.FromArgb("#E4EDFB") : Colors.White,
                BorderColor = Colors.Gray, BorderWidth = 1, Padding = 0, WidthRequest = 52, HeightRequest = 52 };
            button.HandlerChanged += (_, _) =>
                {
                    if (button.Handler?.PlatformView is Android.Views.View view)
                        view.LongClick += async (_, args) =>
                        {
                            args.Handled = true;
                            Select(index, buttons, candidate);
                            await EditBlock(index);
                        };
                };
            button.Clicked += (_, _) =>
            {
                Select(index, buttons, candidate);
            };
            buttons.Add(button);
        }
        blocks.Clear();
        foreach (var button in buttons) blocks.Add(button);
        blocks.Add(endMarker);
        endMarker.IsVisible = true;
        drawing.FullCircles = parts.Where(p => p.Kind == (int)CcKind.Arc && contour.Block(p.Source).Arc.B2.Value >= 360).Select(p => p.Source).ToHashSet();
        drawing.Parts = parts;
        drawing.Selected = selected;
        if (selected >= 0 && selected < buttons.Count) Select(selected, buttons, candidate);
        else { drawing.Selected = -1; status.Text = candidate.Blocks.Count == 0 ? "Контур пуст" : "Выберите блок"; }
        drawing.Viewport = new();
        listing.Text = text;
        originalText = text;
        selectedBlock = selected;
        outputChoice.SelectedIndex = previousResult;
        if (previousResult != 0) RefreshAllowanceOutput(previousResult == 2);
        endMarker.Text = document.End == EndSettings.Default ? "End" : "End *";
        filename.Text = title;
        graph.Invalidate();
    }

    private void Select(int index, List<Button> buttons, ContourDocument candidate)
    {
        if ((uint)index >= (uint)buttons.Count) return;
        for (int i = 0; i < buttons.Count; i++) buttons[i].BorderWidth = i == index ? 3 : 1;
        drawing.Selected = index;
        selectedBlock = index;
        using var contour = ProjectReplay.Build(candidate);
        status.Text = $"Блок {index + 1}: {StatusWord((CcStatus)contour.Status(index))}";
        graph.Invalidate();
    }

    private static string StatusWord(CcStatus value) => value switch
    {
        CcStatus.Solved => "решён",
        CcStatus.Multiple => "несколько решений",
        CcStatus.Underdetermined => "мало данных",
        _ => "противоречие"
    };
}
