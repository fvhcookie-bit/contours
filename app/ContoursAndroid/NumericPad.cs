namespace ContoursApp;

internal sealed class NumericPad : Grid
{
    public NumericPad(Action<string> press)
    {
        RowSpacing = ColumnSpacing = 4;
        BackgroundColor = Color.FromArgb("#E9EDF1");
        Padding = 4;
        string[,] keys =
        {
            { "1", "2", "3", "+", "Backspace" },
            { "4", "5", "6", "-", "(" },
            { "7", "8", "9", "*", ")" },
            { ".", "0", "=", "/", "Enter" }
        };
        for (int col = 0; col < keys.GetLength(1); col++)
            ColumnDefinitions.Add(new(GridLength.Star));
        for (int row = 0; row < keys.GetLength(0); row++)
        {
            RowDefinitions.Add(new(48));
            for (int col = 0; col < keys.GetLength(1); col++)
            {
                string key = keys[row, col];
                bool digit = char.IsDigit(key[0]);
                var button = new Button
                {
                    Text = key switch { "Enter" => "↵", "Backspace" => "⌫", "*" => "×", "/" => "÷", "-" => "−", _ => key },
                    FontSize = 22, Padding = 0, CornerRadius = 6, MinimumWidthRequest = 0,
                    TextColor = key == "Enter" ? Colors.White : Color.FromArgb("#152332"),
                    BackgroundColor = key == "Enter" ? Color.FromArgb("#205781") :
                        digit ? Colors.White : Color.FromArgb("#D5E2EF")
                };
                if (key is "Enter" or "Backspace")
                    SemanticProperties.SetDescription(button, key == "Enter" ? "Следующее поле" : "Стереть");
                button.Clicked += (_, _) => press(key);
                this.Add(button, col, row);
            }
        }
    }
}
