using System.IO;
using System.Reflection;
using System.Text.Json;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using Microsoft.Win32;

namespace ContoursApp;

public partial class MainWindow
{
    private Preferences preferences = new();
    private string? projectPath;
    private string savedState = "";
    private CcBlock? pendingInput;
    private const string ProjectFilter = "Контур (*.contour)|*.contour|Все файлы (*.*)|*.*";

    private ContourDocument Snapshot()
    {
        var blocks = new List<ProjectBlock>();
        for (int i = 0; i < contour.Size; i++)
            blocks.Add(new ProjectBlock
            {
                Input = contour.BlockGiven(i),
                Allowance = blockAllowances.GetValueOrDefault(i),
                EndChoice = chosenVariantByIndex.TryGetValue(i, out int end) ? end : null,
                CenterChoice = chosenArcCenterByIndex.TryGetValue(i, out int center) ? center : null
            });
        return new ContourDocument { Version = 1, Blocks = blocks,
            AllowanceChoices = allowanceSelections.Values.Length == 0 ? null : allowanceSelections.Values,
            Pending = pendingInput, End = endSettings };
    }

    private void UpdateProjectTitle()
    {
        string name = projectPath == null ? "Новый контур" : Path.GetFileName(projectPath);
        Title = $"{name}{(Snapshot().Encode() == savedState ? "" : " *")} — Contours";
    }

    private bool SaveProject(bool saveAs)
    {
        string? path = projectPath;
        if (path == null || saveAs)
        {
            var dialog = new SaveFileDialog
            {
                Filter = ProjectFilter,
                DefaultExt = ".contour",
                FileName = path == null ? "Контур" : Path.GetFileName(path)
            };
            if (dialog.ShowDialog(this) != true) return false;
            path = dialog.FileName;
        }
        try
        {
            var document = Snapshot();
            document.Write(path);
            projectPath = path;
            savedState = document.Encode();
            UpdateProjectTitle();
            ResultText.Text = editingIndex.HasValue
                ? "Проект сохранён. Изменения в открытом редакторе блока ещё не приняты."
                : "Проект сохранён.";
            return true;
        }
        catch (Exception ex) when (FileError(ex)) { Report(ex.Message); return false; }
    }

    private static bool FileError(Exception ex) =>
        ex is IOException or UnauthorizedAccessException or JsonException or InvalidDataException;

    private void Report(string message) =>
        MessageBox.Show(this, message, "Contours", MessageBoxButton.OK, MessageBoxImage.Information);

    private bool MayLeaveProject()
    {
        if (editingIndex != null && MessageBox.Show(this,
            "Выйти из правки блока и отбросить непринятые значения?", "Правка блока",
            MessageBoxButton.YesNo, MessageBoxImage.Question, MessageBoxResult.No) != MessageBoxResult.Yes)
            return false;
        if (Snapshot().Encode() == savedState) return true;
        var answer = MessageBox.Show(this, "Сохранить изменения в текущем контуре?", "Contours",
            MessageBoxButton.YesNoCancel, MessageBoxImage.Question, MessageBoxResult.Cancel);
        return answer == MessageBoxResult.No || (answer == MessageBoxResult.Yes && SaveProject(false));
    }

    private static int? PickVariant(Window owner, SafeContour candidate, int index, bool centers)
    {
        int count = centers ? candidate.ArcCenterAlternativeCount(index) : candidate.AlternativeCount(index);
        var dialog = new Window
        {
            Owner = owner,
            Title = $"Выбор для блока №{index + 1}",
            WindowStartupLocation = WindowStartupLocation.CenterOwner,
            SizeToContent = SizeToContent.WidthAndHeight
        };
        var panel = new StackPanel { Margin = new Thickness(16) };
        dialog.Content = panel;
        int? selected = null;
        for (int i = 0; i < count; i++)
        {
            string label;
            if (centers) { var c = candidate.ArcCenterAlternative(index, i); label = $"I{2 * c.I:0.#####} K{c.K:0.#####}"; }
            else { var p = candidate.Alternative(index, i); label = $"X{2 * p.X:0.#####} Z{p.Z:0.#####}"; }
            int which = i;
            var button = new Button { Content = $"Вариант {i + 1}   {label}", Padding = new Thickness(8, 4, 8, 4) };
            button.Click += (_, _) => { selected = which; dialog.DialogResult = true; };
            panel.Children.Add(button);
        }
        panel.Children.Add(new Button { Content = "Отмена", IsCancel = true });
        dialog.ShowDialog();
        return selected;
    }

    private SafeContour Replay(ContourDocument document, bool allowChoice) =>
        ProjectReplay.Build(document, allowChoice ? (temp, index, centers) => PickVariant(this, temp, index, centers) : null, AppendMessage);

    private void Install(ContourDocument document, SafeContour replacement)
    {
        ExitEditMode();
        contour.Dispose(); contour = replacement;
        ResetAllowancePreview();
        allowanceSelections.Clear();
        if (document.AllowanceChoices is { } choices)
            for (int i = 0; i < choices.Length; i++) allowanceSelections.Select(i, choices[i]);
        chosenVariantByIndex.Clear(); chosenArcCenterByIndex.Clear();
        blockAllowances.Clear();
        for (int i = 0; i < document.Blocks.Count; i++)
        {
            if (document.Blocks[i].EndChoice is int end) chosenVariantByIndex[i] = end;
            if (document.Blocks[i].CenterChoice is int center) chosenArcCenterByIndex[i] = center;
            if (document.Blocks[i].Allowance is { } allowance) blockAllowances[i] = allowance;
        }
        endSettings = document.End;
        HideAlternativePanel();
        TransitionSizeBox.Clear();
        TransitionKindBox.SelectedIndex = 0;
        ApproachBox.SelectedIndex = 0;
        pendingInput = document.Pending;
        RefreshKindComboBox(); ClearInputFields();
        if (pendingInput is CcBlock draft) LoadBlockToInputs(draft);
        else if (document.Blocks.Count > 0)
        {
            var last = document.Blocks[^1].Input;
            TransitionSizeBox.Text = last.Transition == 0 ? "" : last.TransitionSize.ToString("R", System.Globalization.CultureInfo.InvariantCulture);
            TransitionKindBox.SelectedIndex = last.Transition == 2 ? 1 : 0;
        }
        RefreshLists();
        if (contour.Size > 0 && contour.Status(contour.Size - 1) == (int)CcStatus.Multiple)
            ShowAlternativePanel(contour.Size - 1, pendingInput.HasValue);
    }

    private void OpenProject()
    {
        var dialog = new OpenFileDialog { Filter = ProjectFilter };
        if (dialog.ShowDialog(this) != true) return;
        try
        {
            // Завершаем диалог сохранения до чтения: открываемый путь может совпасть с текущим.
            if (!MayLeaveProject()) return;
            var document = ContourDocument.Read(dialog.FileName);
            var temp = Replay(document, false);
            projectPath = dialog.FileName;
            Install(document, temp);
            savedState = Snapshot().Encode(); UpdateProjectTitle();
            ResultText.Text = "Проект открыт.";
        }
        catch (Exception ex) when (FileError(ex)) { Report(ex.Message); }
    }

    private void DeleteBlock()
    {
        int index = BlocksList.SelectedIndex;
        if (index == contour.Size) { ResultText.Text = "Блок End нельзя удалить как геометрический блок."; return; }
        if (index < 0 || index >= contour.Size) { ResultText.Text = "Выберите блок в списке."; return; }
        if (index == 0 && contour.Size > 1) { Report("Начальная точка нужна следующим блокам. Для очистки выберите «Новый контур»."); return; }
        if (MessageBox.Show(this, $"Удалить блок №{index + 1} и пересчитать контур?", "Удаление блока",
            MessageBoxButton.YesNo, MessageBoxImage.Question, MessageBoxResult.No) != MessageBoxResult.Yes) return;
        var document = Snapshot();
        document.Blocks.RemoveAt(index);
        var preservedAllowances = document.Blocks.Select(x => x.Allowance).ToArray();
        if (index == contour.Size - 1) document.Pending = null;
        try
        {
            var temp = Replay(document, true);
            Install(document, temp);
            BlocksList.SelectedIndex = Math.Min(index, contour.Size - 1);
            ResultText.Text = $"Блок №{index + 1} удалён.";
        }
        catch (InvalidDataException ex) { Report($"Удаление отменено. {ex.Message}"); }
        catch (OperationCanceledException) { ResultText.Text = "Удаление отменено."; }
    }

    private void MenuCommand(object sender, RoutedEventArgs e)
    {
        if (sender is FrameworkElement { Tag: string command }) ExecuteCommand(command);
    }

    private void ExecuteCommand(string command)
    {
        switch (command)
        {
            case "New": Clear_Click(this, new RoutedEventArgs()); break;
            case "Open": OpenProject(); break;
            case "Save": SaveProject(false); break;
            case "SaveAs": SaveProject(true); break;
            case "Exit": Close(); break;
            case "Delete": DeleteBlock(); break;
            case "Edit": EditBlock_Click(this, new RoutedEventArgs()); break;
            case "Fit": Plot.ChangeZoom(0); break;
            case "Expand": ToggleRail(this, new RoutedEventArgs()); break;
            case "Settings":
                try
                {
                    var edited = Preferences.Edit(this, preferences);
                    if (edited != null) { edited.Save(); preferences = edited; RefreshShortcuts(); }
                }
                catch (Exception ex) when (FileError(ex)) { Report(ex.Message); }
                break;
            case "Help": new HelpWindow { Owner = this }.Show(); break;
            case "About": new AboutWindow { Owner = this }.ShowDialog(); break;
            case "Accept":
                if (AlternativePanel.Visibility == Visibility.Visible) ChooseAlternative(pendingAlternativeWhich0);
                else AddBlock_Click(this, new RoutedEventArgs());
                break;
            case "Cancel":
                if (AlternativePanel.Visibility == Visibility.Visible) { HideAlternativePanel(true); ResultText.Text = "Выбор отложен."; }
                else if (editingIndex != null) CancelEdit();
                break;
            case "Dms": DmsModeCheckBox.IsChecked = !DmsMode; break;
            case "Direction": if (ArcFields.IsVisible) DirectionComboBox.SelectedIndex = 1 - DirectionComboBox.SelectedIndex; break;
            default:
                if (command.StartsWith("Type") && int.TryParse(command.AsSpan(4), out int type) && type >= 1 && type <= KindComboBox.Items.Count)
                { KindComboBox.SelectedIndex = type - 1; FocusFirstField(); }
                break;
        }
    }

    private void RefreshShortcuts()
    {
        foreach (MenuItem group in MainMenu.Items)
            foreach (var item in group.Items)
                if (item is MenuItem { Tag: string id } menu)
                    menu.InputGestureText = preferences.Keys.GetValueOrDefault(id) ?? "";
        ShortcutHint.Text = $"{preferences.Keys["Accept"]} — принять · {preferences.Keys["Cancel"]} — отмена · X/Z: ++5 или --2.5";
    }
}
