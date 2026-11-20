using System.Windows;

namespace ContoursApp;

/// <summary>
/// Interaction logic for MainWindow.xaml
/// </summary>
public partial class MainWindow : Window
{
    private readonly SafeContour contour;

    public MainWindow()
    {
        InitializeComponent();
        contour = new SafeContour();
        Closed += (_, _) => contour.Dispose();
    }

    // Временная проверка связки WPF → C ABI → геометрическое ядро (W2).
    private void AddPointClick(object sender, RoutedEventArgs e)
    {
        CcBlock block = new()
        {
            Kind = (int)CcKind.Point,
            X = new CcField { Value = 40.0, State = (int)CcFieldState.Given },
            Z = new CcField { Value = 0.0, State = (int)CcFieldState.Given }
        };
        int result = contour.Append(ref block);
        StatusText.Text = $"{(CcAppendResult)result}, блоков: {contour.Size}";
    }
}
