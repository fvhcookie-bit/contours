namespace ContoursApp;

internal sealed class HelpPage : ContentPage
{
    private readonly Entry search = new()
    {
        Placeholder = "Поиск по справке",
        ClearButtonVisibility = ClearButtonVisibility.WhileEditing,
        TextColor = Colors.Black
    };

    private readonly VerticalStackLayout topics = new() { Spacing = 12 };

    public HelpPage()
    {
        Title = "Справка";
        BackgroundColor = Colors.White;

        search.TextChanged += (_, _) => ShowTopics();
        var searchFrame = new Border
        {
            Stroke = Color.FromArgb("#BDBDBD"),
            StrokeThickness = 1,
            Padding = new Thickness(12, 0),
            Content = search
        };

        var content = new VerticalStackLayout { Padding = 16, Spacing = 12 };
        content.Add(searchFrame);
        content.Add(topics);
        Content = new ScrollView { Content = content };

        ShowTopics();
    }

    private void ShowTopics()
    {
        topics.Clear();
        var matches = UserGuide.Search(search.Text ?? string.Empty, android: true).ToArray();
        if (matches.Length == 0)
        {
            topics.Add(new Label
            {
                Text = "Ничего не найдено",
                TextColor = Colors.DimGray,
                HorizontalOptions = LayoutOptions.Center
            });
            return;
        }

        foreach (var topic in matches)
        {
            topics.Add(new Label
            {
                Text = topic.Title,
                FontSize = 18,
                FontAttributes = FontAttributes.Bold,
                TextColor = Colors.Black
            });
            topics.Add(new Label
            {
                Text = topic.Body,
                FontSize = 15,
                LineBreakMode = LineBreakMode.WordWrap,
                TextColor = Colors.Black
            });
        }
    }
}
