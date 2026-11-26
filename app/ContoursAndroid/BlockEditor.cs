using System.Globalization;

namespace ContoursApp;

internal sealed class BlockEditor : ContentPage
{
    private readonly Func<CcBlock, Task<bool>> apply;
    private readonly bool adding;
    private readonly Dictionary<string, Entry> fields = [];
    private Label error = null!;
    private CcBlock input;
    private int index;
    private Entry? focused;
    private bool busy;

    public BlockEditor(CcBlock input, int index, bool adding, Func<CcBlock, Task<bool>> apply)
    {
        this.apply = apply;
        this.adding = adding;
        this.index = index;
        this.input = input;
        BuildForm();
    }

    private void BuildForm()
    {
        error = new Label { TextColor = Colors.DarkRed };
        fields.Clear();
        focused = null;
        var form = new VerticalStackLayout { Spacing = 8 };
        form.Add(new Label { Text = $"{(adding ? "Новый блок" : "Блок")} №{index + 1} · {(input.Kind == 0 ? "Точка" : "Отрезок")}", FontSize = 20 });
        var coords = new Grid { ColumnSpacing = 8, ColumnDefinitions = { new(GridLength.Star), new(GridLength.Star) } };
        coords.Add(Field("X", input.X), 0, 0);
        coords.Add(Field("Z", input.Z), 1, 0);
        form.Add(coords);
        if (input.Kind == (int)CcKind.Line)
        {
            form.Add(Field("Длина", input.Line.Length));
            var angles = new Grid { ColumnSpacing = 8, ColumnDefinitions = { new(GridLength.Star), new(GridLength.Star) } };
            angles.Add(Field("a1", input.Line.A1), 0, 0);
            angles.Add(Field("a2", input.Line.A2), 1, 0);
            form.Add(angles);
        }
        var keys = new Grid { ColumnSpacing = 2 };
        foreach (string symbol in new[] { "(", ")", "+", "-", "*", "/", ".", "=" })
        {
            int column = keys.ColumnDefinitions.Count;
            keys.ColumnDefinitions.Add(new(GridLength.Star));
            var key = new Button { Text = symbol, Padding = 0, MinimumWidthRequest = 0 };
            key.Clicked += (_, _) =>
            {
                if (focused is not Entry entry) return;
                var text = entry.Text ?? "";
                int pos = Math.Clamp(entry.CursorPosition, 0, text.Length);
                int length = Math.Clamp(entry.SelectionLength, 0, text.Length - pos);
                entry.Text = symbol == "=" ? text + "=" : text.Remove(pos, length).Insert(pos, symbol);
                entry.CursorPosition = symbol == "=" ? entry.Text.Length : pos + 1;
            };
            keys.Add(key, column, 0);
        }
        var cancel = new Button { Text = adding ? "Готово" : "Отмена" };
        cancel.Clicked += async (_, _) => { if (!busy) await Navigation.PopModalAsync(); };
        var accept = new Button { Text = "Принять блок" };
        accept.Clicked += async (_, _) => await Accept();
        var layout = new Grid { Padding = 10, RowSpacing = 4,
            RowDefinitions = { new(GridLength.Star), new(GridLength.Auto), new(GridLength.Auto), new(GridLength.Auto) } };
        layout.Add(new ScrollView { Content = form }, 0, 0);
        layout.Add(error, 0, 1);
        layout.Add(keys, 0, 2);
        layout.Add(new HorizontalStackLayout { HorizontalOptions = LayoutOptions.End, Children = { cancel, accept } }, 0, 3);
        Content = layout;
    }

    private View Field(string name, CcField field)
    {
        bool coord = name is "X" or "Z";
        double value = name == "X" ? field.Value * 2 : field.Value;
        string shown = field.State == 3 ? (value < 0 ? "--" : "++") + Math.Abs(value).ToString("R", CultureInfo.InvariantCulture)
                                       : value.ToString("R", CultureInfo.InvariantCulture);
        var entry = new Entry { Text = field.State == 0 ? "" : shown, Keyboard = Keyboard.Default };
        // Keep text input available for arithmetic and request the system number keypad.
        entry.HandlerChanged += (_, _) =>
        {
            if (entry.Handler?.PlatformView is Android.Widget.EditText native)
                native.SetRawInputType(Android.Text.InputTypes.ClassNumber | Android.Text.InputTypes.NumberFlagDecimal | Android.Text.InputTypes.NumberFlagSigned);
        };
        entry.Focused += (_, _) => focused = entry;
        entry.TextChanged += (_, e) =>
        {
            string text = e.NewTextValue ?? "";
            if (!text.EndsWith('=')) return;
            if (!MobileNumber.Calculate(text[..^1], coord, out string result))
            {
                error.Text = $"Проверьте выражение в поле {name}.";
                return;
            }
            entry.Text = result;
            entry.CursorPosition = entry.Text.Length;
            error.Text = "";
        };
        fields.Add(name, entry);
        return new VerticalStackLayout { Children = { new Label { Text = name }, entry } };
    }

    private CcField ReadField(string name)
    {
        var text = fields[name].Text ?? "";
        if (string.IsNullOrWhiteSpace(text)) return default;
        if (!MobileNumber.Read(text, name is "X" or "Z", out double number, out bool relative))
            throw new FormatException($"Проверьте поле {name}.");
        if (relative && index == 0) throw new FormatException("Для приращения нужна предыдущая точка.");
        return new CcField { State = relative ? 3 : 1, Value = name == "X" ? number / 2 : number };
    }

    private async Task Accept()
    {
        if (busy) return;
        busy = true;
        try
        {
            var draft = input;
            draft.X = ReadField("X");
            draft.Z = ReadField("Z");
            if (input.Kind == 1)
            {
                draft.Line.Length = ReadField("Длина");
                draft.Line.A1 = ReadField("a1");
                draft.Line.A2 = ReadField("a2");
            }
            error.Text = "";
            if (!await apply(draft)) return;
            if (!adding) { await Navigation.PopModalAsync(); return; }
            index++;
            input = new CcBlock { Kind = 1, Transition = draft.Transition, TransitionSize = draft.TransitionSize };
            BuildForm();
        }
        catch (Exception ex) { error.Text = ex.Message; }
        finally { busy = false; }
    }
}
