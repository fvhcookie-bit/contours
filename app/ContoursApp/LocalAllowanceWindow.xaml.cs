using System.Globalization;
using System.Windows;

namespace ContoursApp;

public partial class LocalAllowanceWindow : Window
{
    internal BlockAllowance? Value { get; private set; }

    internal LocalAllowanceWindow(BlockAllowance? initial)
    {
        InitializeComponent();
        Enabled.IsChecked = initial != null;
        Normal.IsChecked = initial?.Normal == true;
        XValue.Text = (initial?.X ?? 0).ToString("R", CultureInfo.InvariantCulture);
        ZValue.Text = (initial?.Z ?? 0).ToString("R", CultureInfo.InvariantCulture);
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
        if (!NumericExpression.TryRead(XValue.Text, out double x) || !double.IsFinite(x) ||
            !NumericExpression.TryRead(ZValue.Text, out double z) || !double.IsFinite(z) ||
            (Normal.IsChecked == true && z != 0))
        {
            Error.Text = "Введите конечные числа; при припуске по нормали Z должен быть равен нулю.";
            return;
        }
        Value = new BlockAllowance { Normal = Normal.IsChecked == true, X = x, Z = z };
        DialogResult = true;
    }
}
