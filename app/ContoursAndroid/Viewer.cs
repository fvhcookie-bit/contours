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
    private ContourDocument document = EmptyProject();
    private bool modified;
    private readonly Button edit = new() { Text = "Править", IsEnabled = false };
    private readonly Button add = new() { Text = "+ Точка" };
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
        var open = new Button { Text = "Открыть" };
        open.Clicked += Open;
        var toggle = new Button { Text = "Вывод" };
        output = new ScrollView { Content = listing, IsVisible = false };
        toggle.Clicked += (_, _) =>
        {
            graph.IsVisible = !graph.IsVisible;
            output.IsVisible = !graph.IsVisible;
            toggle.Text = graph.IsVisible ? "Вывод" : "Чертёж";
        };
        add.Clicked += async (_, _) => await EditBlock(document.Blocks.Count);
        edit.Clicked += async (_, _) => await EditBlock(drawing.Selected);
        var fresh = new Button { Text = "Новый" };
        fresh.Clicked += async (_, _) =>
        {
            if (!await CanReplace()) return;
            Install(EmptyProject(), "Новый контур");
            modified = false;
        };
        var layout = new Grid { Padding = 8, RowSpacing = 4 };
        foreach (var height in new[] { GridLength.Auto, GridLength.Auto, GridLength.Auto, GridLength.Auto, GridLength.Star })
            layout.RowDefinitions.Add(new RowDefinition(height));
        layout.Add(new HorizontalStackLayout { Children = { open, fresh, toggle } }, 0, 0);
        layout.Add(filename, 0, 1);
        layout.Add(new ScrollView { Orientation = ScrollOrientation.Horizontal, Content = blocks }, 0, 2);
        layout.Add(new HorizontalStackLayout { Children = { add, edit } }, 0, 3);
        layout.Add(graph, 0, 4);
        layout.Add(output, 0, 4);
        Content = layout;
    }

    private async void Open(object? sender, EventArgs args)
    {
        try
        {
            var file = await FilePicker.Default.PickAsync();
            if (file == null) return;
            using var stream = await file.OpenReadAsync();
            var incoming = ContourDocument.ReadStream(stream);
            if (!await CanReplace()) return;
            Install(incoming, file.FileName);
            modified = false;
        }
        catch (OperationCanceledException) { }
        catch (Exception error) { await DisplayAlertAsync("Не удалось открыть проект", error.Message, "Закрыть"); }
    }

    private async Task<bool> CanReplace() => !modified ||
        await DisplayAlertAsync("Сменить контур?", "Изменения этого сеанса будут потеряны.", "Продолжить", "Отмена");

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
        await Navigation.PushModalAsync(new BlockEditor(input, index, adding, Apply));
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
            var symbol = contour.Block(i).Kind switch { 0 => "•", 1 => "╱", _ => "⌒" };
            var button = new Button { Text = $"{i + 1} {symbol}", TextColor = Colors.Black,
                BackgroundColor = contour.Status(i) == (int)CcStatus.Underdetermined ? Colors.LightBlue : Colors.White,
                BorderColor = Colors.DarkOrange };
            button.Clicked += (_, _) =>
            {
                foreach (var item in buttons) item.BorderWidth = 0;
                button.BorderWidth = 2;
                drawing.Selected = index;
                edit.IsEnabled = candidate.Blocks[index].Input.Kind != (int)CcKind.Arc;
                graph.Invalidate();
            };
            buttons.Add(button);
        }
        blocks.Clear();
        foreach (var button in buttons) blocks.Add(button);
        drawing.FullCircles = parts.Where(p => p.Kind == (int)CcKind.Arc && contour.Block(p.Source).Arc.B2.Value >= 360).Select(p => p.Source).ToHashSet();
        drawing.Parts = parts;
        drawing.Selected = selected;
        if (selected >= 0) buttons[selected].BorderWidth = 2;
        edit.IsEnabled = selected >= 0 && candidate.Blocks[selected].Input.Kind != (int)CcKind.Arc;
        add.Text = candidate.Blocks.Count == 0 ? "+ Точка" : "+ Отрезок";
        drawing.Zoom = 1;
        listing.Text = text;
        document = candidate;
        filename.Text = title;
        graph.Invalidate();
    }
}
