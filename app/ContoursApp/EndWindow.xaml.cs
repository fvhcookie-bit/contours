using System.Globalization;
using System.IO;
using System.Windows;
using System.Windows.Controls;

namespace ContoursApp;

public partial class EndWindow : Window
{
    private readonly Action<EndSettings> apply;
    private bool ready;
    private bool restoringUnit;

    internal EndWindow(EndSettings value, Action<EndSettings> apply)
    {
        this.apply = apply;
        InitializeComponent();
        Tip.ItemsSource = new[] { "T1 ↗", "T2 ↖", "T3 ↙", "T4 ↘", "T5 →", "T6 ↑", "T7 ←", "T8 ↓" };
        Kind.SelectedIndex = value.Transition;
        ExitDirection.SelectedIndex = value.Direction;
        Diameter.IsChecked = value.Diameter;
        StockSide.SelectedIndex = value.Left ? 0 : 1;
        ToolEnabled.IsChecked = value.ToolEnabled;
        ToolSide.SelectedIndex = value.ToolLeft ? 0 : 1;
        Tip.SelectedIndex = value.ToolTip - 1;
        TransitionSize.Text = Number(value.Size);
        XStock.Text = Number(value.GlobalX * (value.Diameter ? 2 : 1));
        ZStock.Text = Number(value.GlobalZ);
        Nose.Text = Number(value.ToolRadius);
        foreach (var box in new[] { TransitionSize, XStock, ZStock, Nose })
            EnableExpressions(box);
        ready = true;
        UpdateFields();
    }

    internal static string Number(double value) => value.ToString("R", CultureInfo.InvariantCulture);

    internal static void EnableExpressions(TextBox box)
    {
        box.PreviewTextInput += (_, e) =>
        {
            if (e.Text != "=") return;
            e.Handled = true;
            if (NumericExpression.TryRead(box.Text, out double value))
            {
                box.Text = Number(value);
                box.CaretIndex = box.Text.Length;
            }
        };
    }

    private void UpdateFields()
    {
        TransitionFields.IsEnabled = Kind.SelectedIndex > 0;
        ToolFields.IsEnabled = ToolEnabled.IsChecked == true;
        XLabel.Text = Diameter.IsChecked == true ? "X на диаметр, мм" : "X на радиус, мм";
    }

    private void ModeChanged(object sender, RoutedEventArgs e)
    {
        if (ready) UpdateFields();
    }

    private void UnitsChanged(object sender, RoutedEventArgs e)
    {
        if (!ready || restoringUnit) return;
        if (!NumericExpression.TryRead(XStock.Text, out double x))
        {
            restoringUnit = true;
            Diameter.IsChecked = Diameter.IsChecked != true;
            restoringUnit = false;
            ErrorText.Text = "Исправьте значение X перед сменой единиц.";
            return;
        }
        XStock.Text = Number(x * (Diameter.IsChecked == true ? 2 : 0.5));
        ErrorText.Text = "";
        UpdateFields();
    }

    private void Accept(object sender, RoutedEventArgs e)
    {
        try
        {
            double Read(TextBox box, string name)
            {
                if (NumericExpression.TryRead(box.Text, out double v) && double.IsFinite(v) && v >= 0) return v;
                box.Focus();
                throw new InvalidDataException($"Проверьте поле «{name}».");
            }
            bool diameter = Diameter.IsChecked == true;
            var value = new EndSettings
            {
                Transition = Kind.SelectedIndex, Direction = ExitDirection.SelectedIndex,
                Size = Kind.SelectedIndex == 0 ? 0 : Read(TransitionSize, "Размер"),
                GlobalX = Read(XStock, "X") / (diameter ? 2 : 1), GlobalZ = Read(ZStock, "Z"),
                Diameter = diameter, Left = StockSide.SelectedIndex == 0, ToolEnabled = ToolEnabled.IsChecked == true,
                ToolRadius = Read(Nose, "Радиус вершины"), ToolTip = Tip.SelectedIndex + 1, ToolLeft = ToolSide.SelectedIndex == 0
            };
            apply(value);
            DialogResult = true;
        }
        catch (Exception ex) when (ex is InvalidDataException or InvalidOperationException) { ErrorText.Text = ex.Message; }
    }
}
