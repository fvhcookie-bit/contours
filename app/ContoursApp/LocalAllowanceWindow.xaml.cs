using System.Globalization;
using System.Windows;

namespace ContoursApp;

public partial class LocalAllowanceWindow : Window
{
    internal BlockAllowance? Value { get; private set; }
    private readonly bool diameter;

    internal LocalAllowanceWindow(BlockAllowance? initial, bool diameter)
    {
        this.diameter = diameter;
        InitializeComponent();
        Enabled.IsChecked = initial != null;
        Normal.IsChecked = initial?.Normal == true;
        Side.SelectedIndex = initial is { Normal: true, X: > 0 } ? 0 : 1;
        void UpdateMode()
        {
            bool normal = Normal.IsChecked == true;
            Side.Visibility = normal ? Visibility.Visible : Visibility.Collapsed;
            ZLabel.Visibility = ZValue.Visibility = normal ? Visibility.Collapsed : Visibility.Visible;
            DistanceLabel.Text = normal ? "Расстояние по нормали, мм" : diameter ? "X, мм (на диаметр)" : "X, мм (на радиус)";
        }
        Normal.Checked += (_, _) => { Enabled.IsChecked = true; UpdateMode(); };
        Normal.Unchecked += (_, _) => UpdateMode();
        UpdateMode();
        XValue.Text = (initial is { Normal: true } ? Math.Abs(initial.X) : (initial?.X ?? 0) * (diameter ? 2 : 1)).ToString("R", CultureInfo.InvariantCulture);
        ZValue.Text = (initial?.Z ?? 0).ToString("R", CultureInfo.InvariantCulture);
        XValue.TextChanged += (_, _) => Enabled.IsChecked = true;
        ZValue.TextChanged += (_, _) => Enabled.IsChecked = true;
        EndWindow.EnableExpressions(XValue);
        EndWindow.EnableExpressions(ZValue);
    }

    private void Clear(object sender, RoutedEventArgs e)
    {
        Value = null;
        DialogResult = true;
    }

    private void Accept(object sender, RoutedEventArgs e)
    {
        if (Enabled.IsChecked != true) { Value = null; DialogResult = true; return; }
        bool normal = Normal.IsChecked == true;
        double z = 0;
        if (!NumericExpression.TryRead(XValue.Text, out double x) || !double.IsFinite(x) ||
            (!normal && (!NumericExpression.TryRead(ZValue.Text, out z) || !double.IsFinite(z))))
        {
            Error.Text = "Проверьте значения припуска.";
            return;
        }
        try
        {
            Value = normal ? BlockAllowance.AlongNormal(x, Side.SelectedIndex == 0)
                           : new BlockAllowance { X = x / (diameter ? 2 : 1), Z = z };
        }
        catch (FormatException ex) { Error.Text = ex.Message; return; }
        DialogResult = true;
    }
}
