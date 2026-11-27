namespace ContoursApp;

internal static class MobileButtons
{
    public static Button Create(string text, bool primary = false)
    {
        var button = new Button { Text = text, FontSize = 16, FontAttributes = FontAttributes.Bold,
            HeightRequest = 56, MinimumWidthRequest = 0, CornerRadius = 4, BorderWidth = 1, Padding = 4 };
        Paint(button, primary);
        return button;
    }

    public static void Paint(Button button, bool primary)
    {
        button.BackgroundColor = Color.FromArgb(primary ? "#0B5CAD" : "#F6F6F6");
        button.TextColor = primary ? Colors.White : Color.FromArgb("#1A1A1A");
        button.BorderColor = Color.FromArgb(primary ? "#0A4F94" : "#9E9E9E");
    }
}
