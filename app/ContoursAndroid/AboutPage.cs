namespace ContoursApp;

internal sealed class AboutPage : ContentPage
{
    public AboutPage()
    {
        Title = "О приложении";
        BackgroundColor = Colors.White;

        var help = MobileButtons.Create("Открыть справку", true);
        help.Clicked += async (_, _) => await Navigation.PushModalAsync(new HelpPage());

        var releases = MobileButtons.Create("Открыть страницу релизов");
        releases.Clicked += async (_, _) => await Launcher.Default.OpenAsync(UserGuide.ReleasesUrl);

        var content = new VerticalStackLayout
        {
            Padding = 24,
            Spacing = 14,
            Children =
            {
                new Label
                {
                    Text = "Контуры",
                    FontSize = 28,
                    FontAttributes = FontAttributes.Bold,
                    TextColor = Colors.Black
                },
                new Label
                {
                    Text = "Построение токарных контуров X/Z",
                    FontSize = 16,
                    TextColor = Colors.Black
                },
                new Label
                {
                    Text = $"Версия {AppInfo.Current.VersionString}",
                    TextColor = Colors.DimGray
                },
                releases,
                help
            }
        };

        Content = new ScrollView { Content = content };
    }
}
