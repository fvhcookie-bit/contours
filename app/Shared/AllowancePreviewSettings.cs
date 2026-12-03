namespace ContoursApp;

internal sealed class AllowancePreviewSettings
{
    public double GlobalX { get; set; }
    public double GlobalZ { get; set; }
    public bool Left { get; set; } = true;
    public int LocalFirst { get; set; }
    public int LocalLast { get; set; }
    public bool LocalNormal { get; set; }
    public double LocalX { get; set; }
    public double LocalZ { get; set; }

    public (CcProfilePart[] Parts, string Text) Calculate(SafeContour contour, int[]? choices = null)
    {
        if (!double.IsFinite(GlobalX) || !double.IsFinite(GlobalZ) || GlobalX < 0 || GlobalZ < 0)
            throw new InvalidOperationException("Общий припуск должен быть конечным неотрицательным числом.");
        int count = contour.Size;
        if (LocalFirst != 0 && (LocalFirst < 1 || LocalLast < LocalFirst || LocalLast > count))
            throw new InvalidOperationException("Проверьте номера первого и последнего блока.");
        if (LocalFirst != 0 && (!double.IsFinite(LocalX) || !double.IsFinite(LocalZ)))
            throw new InvalidOperationException("Проверьте локальный припуск.");
        var settings = new CcAllowance[count];
        for (int i = 0; i < count; ++i)
        {
            bool local = LocalFirst > 0 && i + 1 >= LocalFirst && i + 1 <= LocalLast;
            settings[i] = local
                ? new CcAllowance { Mode = LocalNormal ? 1 : 0, X = LocalX, Z = LocalNormal ? 0 : LocalZ }
                : new CcAllowance { Mode = Left ? 2 : 3, X = GlobalX, Z = GlobalZ };
        }
        return contour.AllowanceResult(settings, choices ?? []);
    }
}

internal sealed class AllowanceSelections
{
    public int[] Values { get; private set; } = [];

    public void Clear() => Values = [];

    public void Select(int boundary, int choice)
    {
        var next = Enumerable.Repeat(-1, boundary + 1).ToArray();
        Array.Copy(Values, next, Math.Min(boundary, Values.Length));
        next[boundary] = choice;
        Values = next;
    }

    public static string Label(int index, CcPoint p) =>
        $"Вариант {index + 1}: X{2 * p.X:0.#####}  Z{p.Z:0.#####}";
}
