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
            var button = new Button { Text = variants[index] };
            button.Clicked += async (_, _) => await Close(index);
            panel.Add(button);
        }
        var cancel = new Button { Text = "Отмена" };
        cancel.Clicked += async (_, _) => await Close(null);
        panel.Add(cancel);
        Content = new ScrollView { Content = panel };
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
