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
    private readonly Label filename = new() { Text = "Откройте проект .contour", TextColor = Colors.Black };
    private readonly Label status = new() { Text = "Контур пуст", TextColor = Colors.DimGray, Padding = 10 };
    private ContourDocument document = EmptyProject();
    private bool modified;
    private AndroidProjectFile? currentFile;
    private readonly Grid drawer = new() { IsVisible = false, BackgroundColor = Color.FromArgb("#66000000") };
    private bool fileAction;

    private readonly Button add = MobileButtons.Create("Добавить блок", true);
    private static ContourDocument EmptyProject() => new() { Version = 1, Blocks = [] };
    private float initialZoom = 1;

    public Viewer()
    {
        BackgroundColor = Colors.White;

        graph.Drawable = drawing;
        var pinch = new PinchGestureRecognizer();
        pinch.PinchUpdated += (_, e) =>
        {
            if (e.Status == GestureStatus.Started) initialZoom = drawing.Zoom;
            if (e.Status != GestureStatus.Running) return;
            initialZoom = Math.Clamp(initialZoom * (float)e.Scale, 0.25f, 16);
            drawing.Zoom = initialZoom;
            graph.Invalidate();
        };
        graph.GestureRecognizers.Add(pinch);
        var swipe = new SwipeGestureRecognizer { Direction = SwipeDirection.Right, Threshold = 55 };
        swipe.Swiped += (_, _) => drawer.IsVisible = true;
        graph.GestureRecognizers.Add(swipe);
        var menu = MobileButtons.Create("☰");
        SemanticProperties.SetDescription(menu, "Меню проекта");
        menu.Clicked += (_, _) => drawer.IsVisible = true;
        var contourTab = MobileButtons.Create("Контур");
        var outputTab = MobileButtons.Create("Вывод");
        output = new ScrollView { Content = listing, IsVisible = false };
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
        layout.Add(status, 0, 3);
        layout.Add(add, 0, 4);
        BuildDrawer();
        var root = new Grid();
        root.Add(layout);
        root.Add(drawer);
        ShowTab(false);
        Content = root;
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
            Install(EmptyProject(), "Новый контур");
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
            currentFile = file;
            modified = false;
        });
        Command("Настройки", async () =>
        {
            string? answer = await DisplayActionSheetAsync("Под какую руку расположить кнопку принятия?", "Отмена", null,
                "Под правую", "Под левую");
            if (answer is "Под левую" or "Под правую") Preferences.Default.Set("left-handed", answer == "Под левую");
        });
        Command("О приложении", () => DisplayAlertAsync("Контуры " + AppInfo.Current.VersionString,
            "Построение токарных контуров X/Z. Проекты .contour открываются в Windows и Android.", "Закрыть"));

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
        async Task<bool> Apply(CcBlock value)
        {
            async Task<int?> Choose(string title, string[] variants)
            {
                var choice = new VariantPage(title, variants);
                await Navigation.PushModalAsync(choice);
                return await choice.Result;
            }
            var candidate = await BlockTransaction.Apply(document, index, value, Choose);
            if (candidate == null) return false;
            Install(candidate, filename.Text == "Откройте проект .contour" ? "Новый контур" : filename.Text, index);
            if (adding) index++;
            modified = true;
            return true;
        }
        await Navigation.PushModalAsync(new BlockEditor(input, index, adding, Apply, draft => MobilePreview.Calculate(document, index, draft)));
    }

    private void Install(ContourDocument candidate, string? title, int selected = -1)
    {
        using var contour = ProjectReplay.Build(candidate);
        var parts = contour.Profile();
        var lines = Enumerable.Range(0, contour.OutputCountScaled(2)).Select(i => contour.OutputLineScaled(i, 2));
        var text = string.Join(Environment.NewLine, lines);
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
            if (block.Kind != (int)CcKind.Arc)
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
        drawing.FullCircles = parts.Where(p => p.Kind == (int)CcKind.Arc && contour.Block(p.Source).Arc.B2.Value >= 360).Select(p => p.Source).ToHashSet();
        drawing.Parts = parts;
        drawing.Selected = selected;
        if (selected >= 0 && selected < buttons.Count) Select(selected, buttons, candidate);
        else { drawing.Selected = -1; status.Text = candidate.Blocks.Count == 0 ? "Контур пуст" : "Выберите блок"; }
        drawing.Zoom = 1;
        listing.Text = text;
        document = candidate;
        filename.Text = title;
        graph.Invalidate();
    }

    private void Select(int index, List<Button> buttons, ContourDocument candidate)
    {
        if ((uint)index >= (uint)buttons.Count) return;
        for (int i = 0; i < buttons.Count; i++) buttons[i].BorderWidth = i == index ? 3 : 1;
        drawing.Selected = index;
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
