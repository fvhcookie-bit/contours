namespace ContoursApp;

internal sealed class VariantPage : ContentPage
{
    private readonly TaskCompletionSource<int?> completion = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private int? selected;
    private bool closing;
    public Task<int?> Result => completion.Task;

    public VariantPage(string title, string[] variants)
    {
        var panel = new VerticalStackLayout { Padding = 16, Spacing = 8 };
        panel.Add(new Label { Text = title, FontSize = 20 });
        for (int i = 0; i < variants.Length; i++)
        {
            int index = i;
            string[] parts = variants[index].Split('|', 2);
            var button = MobileButtons.Create(parts.Length == 2 ? parts[1] : parts[0]);
            var card = new VerticalStackLayout { Spacing = 4, Padding = new Thickness(12, 8) };
            card.Add(new Label { Text = parts[0], FontSize = 14, TextColor = Color.FromArgb("#555555") });
            card.Add(button);
            button.HeightRequest = 78;
            button.FontFamily = "monospace";
            button.Clicked += async (_, _) => await Close(index);
            panel.Add(card);
        }
        var cancel = MobileButtons.Create("Отмена");
        cancel.Clicked += async (_, _) => await Close(null);

        var layout = new Grid { RowDefinitions = { new(GridLength.Star), new(GridLength.Auto), new(GridLength.Auto) } };
        layout.Add(new ScrollView { Content = panel }, 0, 0);
        layout.Add(cancel, 0, 1);
        layout.Add(new NumericPad(_ => { }) { IsEnabled = false }, 0, 2);
        Content = layout;
    }

    private async Task Close(int? index)
    {
        if (closing) return;
        closing = true;
        selected = index;
        await Navigation.PopModalAsync();
    }

    protected override void OnNavigatedFrom(NavigatedFromEventArgs args)
    {
        base.OnNavigatedFrom(args);
        completion.TrySetResult(selected);
    }
}
