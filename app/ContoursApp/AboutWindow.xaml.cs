using System;
using System.Diagnostics;
using System.Reflection;
using System.Windows;

namespace ContoursApp;

public partial class AboutWindow : Window
{
    public AboutWindow()
    {
        InitializeComponent();
        VersionText.Text = $"Версия {Assembly.GetExecutingAssembly().GetName().Version ?? new Version(0, 0)}";
    }

    private void Help_Click(object sender, RoutedEventArgs e)
    {
        new HelpWindow { Owner = this }.Show();
    }

    private void Releases_Click(object sender, RoutedEventArgs e)
    {
        Process.Start(new ProcessStartInfo(UserGuide.ReleasesUrl) { UseShellExecute = true });
    }

    private void Close_Click(object sender, RoutedEventArgs e)
    {
        Close();
    }
}
