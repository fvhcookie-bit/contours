using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;

namespace ContoursApp;

internal sealed class Preferences
{
    private static readonly string[] CommandIds =
    {
        "New", "Open", "Save", "SaveAs", "Delete", "Edit", "Fit", "Expand",
        "Settings", "About", "Exit", "Accept", "Cancel", "Dms", "Direction",
        "Type1", "Type2", "Type3", "Type4"
    };

    private static readonly Dictionary<string, string> DefaultKeys = new(StringComparer.OrdinalIgnoreCase)
    {
        ["New"] = "Ctrl+N",
        ["Open"] = "Ctrl+O",
        ["Save"] = "Ctrl+S",
        ["SaveAs"] = "Ctrl+Shift+S",
        ["Delete"] = "Delete",
        ["Edit"] = "F2",
        ["Fit"] = "Ctrl+Home",
        ["Expand"] = "Ctrl+E",
        ["Settings"] = "Ctrl+,",
        ["About"] = "F1",
        ["Exit"] = "Alt+F4",
        ["Accept"] = "Enter",
        ["Cancel"] = "Escape",
        ["Dms"] = "Ctrl+D",
        ["Direction"] = "Ctrl+R",
        ["Type1"] = "Ctrl+1",
        ["Type2"] = "Ctrl+2",
        ["Type3"] = "Ctrl+3",
        ["Type4"] = "Ctrl+4"
    };

    private static readonly Dictionary<string, string> CommandNames = new(StringComparer.OrdinalIgnoreCase)
    {
        ["New"] = "Новый контур",
        ["Open"] = "Открыть",
        ["Save"] = "Сохранить",
        ["SaveAs"] = "Сохранить как…",
        ["Delete"] = "Удалить блок",
        ["Edit"] = "Изменить блок",
        ["Fit"] = "Показать весь контур",
        ["Expand"] = "Раскрыть ленту",
        ["Settings"] = "Настройки",
        ["About"] = "О программе",
        ["Exit"] = "Выход",
        ["Accept"] = "Принять",
        ["Cancel"] = "Отмена",
        ["Dms"] = "Формат углов",
        ["Direction"] = "Направление",
        ["Type1"] = "Тип блока 1",
        ["Type2"] = "Тип блока 2",
        ["Type3"] = "Тип блока 3",
        ["Type4"] = "Тип блока 4"
    };

    private static readonly JsonSerializerOptions JsonOptions = new() { WriteIndented = true, DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull };

    public bool Dms { get; set; }
    public bool Expanded { get; set; }
    public Dictionary<string, string> Keys { get; set; } = CreateDefaultKeys();

    public static Preferences Load()
    {
        try
        {
            string path = GetPath();
            if (!File.Exists(path)) return new Preferences();
            Preferences? result = JsonSerializer.Deserialize<Preferences>(File.ReadAllText(path), JsonOptions);
            result ??= new Preferences();
            result.Keys = MergeKeys(result.Keys);
            return result;
        }
        catch (UnauthorizedAccessException) { return new Preferences(); }
        catch (IOException) { return new Preferences(); }
        catch (JsonException) { return new Preferences(); }
    }

    public void Save()
    {
        string directory = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "ContoursApp");
        Directory.CreateDirectory(directory);
        string path = Path.Combine(directory, "Preferences.json");
        string temporary = path + ".tmp-" + Guid.NewGuid().ToString("N");
        try
        {
            File.WriteAllText(temporary, JsonSerializer.Serialize(this, JsonOptions));
            File.Move(temporary, path, true);
        }
        finally
        {
            if (File.Exists(temporary)) File.Delete(temporary);
        }
    }

    public static Preferences? Edit(Window owner, Preferences current)
    {
        var draft = new Preferences { Dms = current.Dms, Expanded = current.Expanded, Keys = MergeKeys(current.Keys) };
        var window = new Window
        {
            Owner = owner,
            Title = "Настройки",
            Width = 620,
            Height = 650,
            WindowStartupLocation = WindowStartupLocation.CenterOwner,
            ResizeMode = ResizeMode.CanResize,
            ShowInTaskbar = false
        };
        var root = new DockPanel { Margin = new Thickness(14) };
        var help = new TextBlock { Text = "Нажмите кнопку и в течение 5 секунд введите сочетание. Правый щелчок снимает назначение.", TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 0, 0, 10) };
        DockPanel.SetDock(help, Dock.Top); root.Children.Add(help);
        var checks = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 0, 0, 10) };
        var dms = new CheckBox { Content = "Углы в ° ′ ″ при запуске", IsChecked = draft.Dms, Margin = new Thickness(0, 0, 24, 0) };
        var expanded = new CheckBox { Content = "Раскрывать ленту при запуске", IsChecked = draft.Expanded };
        checks.Children.Add(dms); checks.Children.Add(expanded); DockPanel.SetDock(checks, Dock.Top); root.Children.Add(checks);
        var grid = new Grid(); grid.ColumnDefinitions.Add(new ColumnDefinition()); grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(220) });
        var bindings = new Dictionary<string, Button>();
        string? recording = null;
        var elapsed = new System.Diagnostics.Stopwatch();
        var timer = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromMilliseconds(100) };
        string Caption(string id) => string.IsNullOrEmpty(draft.Keys[id]) ? "Не назначено" : draft.Keys[id];
        void StopRecording()
        {
            timer.Stop();
            if (recording != null) bindings[recording].Content = Caption(recording);
            recording = null;
        }
        void Tick()
        {
            if (recording == null) return;
            int left = (int)Math.Ceiling(5 - elapsed.Elapsed.TotalSeconds);
            if (left <= 0) StopRecording();
            else bindings[recording].Content = $"Введите сочетание… {left} с";
        }
        timer.Tick += (_, _) => Tick();
        window.Closed += (_, _) => StopRecording();
        window.Deactivated += (_, _) => StopRecording();
        window.PreviewKeyDown += (sender, e) =>
        {
            if (recording == null) return;
            e.Handled = true;
            if (elapsed.Elapsed.TotalSeconds >= 5) { StopRecording(); return; }
            if (e.IsRepeat) return;
            var key = e.Key == Key.System ? e.SystemKey : e.Key;
            var mods = Keyboard.Modifiers;
            string name = key switch {
                >= Key.D0 and <= Key.D9 => ((int)key - (int)Key.D0).ToString(),
                Key.Return => "Enter", Key.OemComma => ",", _ => key.ToString()
            };
            string value = (mods.HasFlag(ModifierKeys.Control) ? "Ctrl+" : "") +
                (mods.HasFlag(ModifierKeys.Alt) ? "Alt+" : "") +
                (mods.HasFlag(ModifierKeys.Shift) ? "Shift+" : "") +
                (mods.HasFlag(ModifierKeys.Windows) ? "Win+" : "") + name;
            if (!TryParse(value,out _)) return;
            draft.Keys[recording] = value;
            StopRecording();
        };
        for (int i = 0; i < CommandIds.Length; i++)
        {
            grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            var label = new TextBlock { Text = CommandNames[CommandIds[i]], Margin = new Thickness(0, 3, 10, 3), VerticalAlignment = VerticalAlignment.Center };
            string id = CommandIds[i];
            var edit = new Button { Content = Caption(id), Margin = new Thickness(0, 2, 0, 2) };
            bindings[id] = edit;
            edit.Click += (_, _) =>
            {
                StopRecording();
                recording = id;
                elapsed.Restart();
                Tick();
                timer.Start();
            };
            edit.PreviewMouseRightButtonDown += (_, e) =>
            {
                e.Handled = true;
                StopRecording();
                draft.Keys[id] = "";
                edit.Content = Caption(id);
            };
            Grid.SetRow(label, i); Grid.SetColumn(label, 0); Grid.SetRow(edit, i); Grid.SetColumn(edit, 1);
            grid.Children.Add(label); grid.Children.Add(edit);
        }
        var scroll = new ScrollViewer { Content = grid, VerticalScrollBarVisibility = ScrollBarVisibility.Auto };
        var buttons = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 12, 0, 0) };
        var ok = new Button { Content = "Сохранить", IsDefault = true, MinWidth = 100, Margin = new Thickness(0, 0, 8, 0) };
        var cancel = new Button { Content = "Отмена", IsCancel = true, MinWidth = 100 }; var defaults = new Button { Content = "По умолчанию", ToolTip = "Восстановить все сочетания клавиш", Padding = new Thickness(8,2,8,2), Margin = new Thickness(0,0,12,0) };
        defaults.Click += (_, _) =>
        {
            StopRecording();
            draft.Keys = CreateDefaultKeys();
            foreach (var pair in bindings) pair.Value.Content = Caption(pair.Key);
        };
        buttons.Children.Add(defaults); buttons.Children.Add(ok); buttons.Children.Add(cancel); DockPanel.SetDock(buttons, Dock.Bottom); root.Children.Add(buttons); root.Children.Add(scroll);
        ok.Click += (_, _) =>
        {
            StopRecording();
            var duplicates = draft.Keys.Where(x => x.Value.Length > 0).GroupBy(x => Normalize(x.Value), StringComparer.OrdinalIgnoreCase).FirstOrDefault(g => g.Count() > 1);
            if (duplicates is not null) { MessageBox.Show(window, "Одно сочетание назначено нескольким командам.", "Настройки", MessageBoxButton.OK, MessageBoxImage.Warning); return; }
            draft.Dms = dms.IsChecked == true; draft.Expanded = expanded.IsChecked == true; window.DialogResult = true;
        };
        window.Content = root;
        return window.ShowDialog() == true ? draft : null;
    }

    public static bool Matches(string binding, KeyEventArgs e)
    {
        if (string.IsNullOrWhiteSpace(binding) || !TryParse(binding, out Shortcut shortcut)) return false;
        Key key = e.Key == Key.System ? e.SystemKey : e.Key;
        ModifierKeys actual = Keyboard.Modifiers & (ModifierKeys.Alt | ModifierKeys.Control | ModifierKeys.Shift | ModifierKeys.Windows);
        return shortcut.Key == key && shortcut.Modifiers == actual;
    }

    private readonly record struct Shortcut(ModifierKeys Modifiers, Key Key);

    private static bool TryParse(string text, out Shortcut shortcut)
    {
        shortcut = default; if (string.IsNullOrWhiteSpace(text)) return true;
        ModifierKeys modifiers = ModifierKeys.None; Key? key = null;
        foreach (string raw in text.Split('+', StringSplitOptions.TrimEntries))
        {
            string part = raw.Trim();
            if (part.Equals("Ctrl", StringComparison.OrdinalIgnoreCase) || part.Equals("Control", StringComparison.OrdinalIgnoreCase)) { if ((modifiers & ModifierKeys.Control) != 0) return false; modifiers |= ModifierKeys.Control; }
            else if (part.Equals("Alt", StringComparison.OrdinalIgnoreCase)) { if ((modifiers & ModifierKeys.Alt) != 0) return false; modifiers |= ModifierKeys.Alt; }
            else if (part.Equals("Shift", StringComparison.OrdinalIgnoreCase)) { if ((modifiers & ModifierKeys.Shift) != 0) return false; modifiers |= ModifierKeys.Shift; }
            else if (part.Equals("Win", StringComparison.OrdinalIgnoreCase) || part.Equals("Windows", StringComparison.OrdinalIgnoreCase)) { if ((modifiers & ModifierKeys.Windows) != 0) return false; modifiers |= ModifierKeys.Windows; }
            else if (key is not null || !TryKey(part, out Key parsed)) return false;
            else key = parsed;
        }
        if (key is null || (modifiers == ModifierKeys.None && IsBarePrintable(key.Value))) return false;
        shortcut = new Shortcut(modifiers, key.Value); return true;
    }

    private static bool TryKey(string value, out Key key)
    {
        if (value == ",") { key = Key.OemComma; return true; }
        if (value.Length == 1 && char.IsDigit(value[0])) { key = (Key)Enum.Parse(typeof(Key), "D" + value); return true; }
        if (value.Equals("Esc", StringComparison.OrdinalIgnoreCase)) { key = Key.Escape; return true; }
        if (value.Equals("Return", StringComparison.OrdinalIgnoreCase)) { key = Key.Enter; return true; }
        if (value.Length != 0 && char.IsLetter(value[0]) && Enum.TryParse(value, true, out key) && Enum.IsDefined(key) &&
            key is not (Key.None or Key.System or Key.LeftCtrl or Key.RightCtrl or Key.LeftShift or Key.RightShift or Key.LeftAlt or Key.RightAlt or Key.LWin or Key.RWin)) return true;
        key = Key.None; return false;
    }

    private static bool IsBarePrintable(Key key) => (key >= Key.A && key <= Key.Z) || (key >= Key.D0 && key <= Key.D9) || (key >= Key.NumPad0 && key <= Key.NumPad9) || key == Key.Space || (key >= Key.Oem1 && key <= Key.OemBackslash) || (key >= Key.Multiply && key <= Key.Divide);
    private static string Normalize(string value)
    {
        TryParse(value, out var shortcut);
        return shortcut.ToString();
    }
    private static string GetPath() => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "ContoursApp", "Preferences.json");
    private static Dictionary<string, string> CreateDefaultKeys() => new(DefaultKeys, StringComparer.OrdinalIgnoreCase);
    private static Dictionary<string, string> MergeKeys(Dictionary<string, string>? source) { var result = CreateDefaultKeys(); if (source is not null) foreach (var item in source) if (DefaultKeys.ContainsKey(item.Key) && TryParse(item.Value ?? "", out _)) result[item.Key] = item.Value ?? ""; return result; }
}
