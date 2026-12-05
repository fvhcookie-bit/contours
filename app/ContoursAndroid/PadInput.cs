namespace ContoursApp;

internal static class PadInput
{
    internal static (string Text, int Cursor) Edit(string text, int cursor, int selection, string key)
    {
        int start = Math.Clamp(cursor, 0, text.Length);
        int count = Math.Clamp(selection, 0, text.Length - start);
        if (key == "Backspace")
        {
            if (count == 0 && start > 0) { start--; count = 1; }
            return (text.Remove(start, count), start);
        }
        return (text.Remove(start, count).Insert(start, key), start + key.Length);
    }

    internal static int Next(int current, IReadOnlyList<bool> editable)
    {
        for (int step = 1; step <= editable.Count; step++)
        {
            int next = (current + step) % editable.Count;
            if (editable[next]) return next;
        }
        return -1;
    }
}
