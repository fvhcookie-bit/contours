using System.IO;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace ContoursApp;

internal sealed class ContourDocument
{
    public required int Version { get; init; }
    public required List<ProjectBlock> Blocks { get; init; }
    [JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
    public int[]? AllowanceChoices { get; set; }
    [JsonIgnore]
    public EndSettings End { get; set; } = new();

    [JsonPropertyName("End")]
    [JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
    public EndSettings? StoredEnd
    {
        get => End == EndSettings.Default ? null : End;
        set => End = value ?? throw new InvalidDataException("Пустые настройки End.");
    }

    // Filtering is for drawing only. Keep the complete P/R list and tool path.
    internal CcProfilePart[] Overlay(CcProfilePart[] original, CcProfilePart[] result, bool tool)
    {
        if (tool || !Blocks.Any(b => b.Allowance != null) || original.Length != result.Length)
            return result;
        static bool Same(CcPoint a, CcPoint b) =>
            Math.Abs(a.X - b.X) <= 0.00001 && Math.Abs(a.Z - b.Z) <= 0.00001;
        return result.Where((part, i) =>
        {
            var old = original[i];
            return part.Source != old.Source || part.Kind != old.Kind || !Same(part.End, old.End)
                || (part.Kind != (int)CcKind.Point && !Same(part.Start, old.Start))
                || (part.Kind == (int)CcKind.Arc && (!Same(part.Center, old.Center)
                    || Math.Abs(part.Radius - old.Radius) > 0.00001 || part.Direction != old.Direction));
        }).ToArray();
    }

    public CcBlock? Pending { get; set; }

    private static readonly JsonSerializerOptions Format = new()
    {
        IncludeFields = true,
        WriteIndented = true,
        UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow
    };

    public string Encode() => JsonSerializer.Serialize(this, Format);

    public static ContourDocument Read(string path)
    {
        using var stream = File.OpenRead(path);
        return ReadStream(stream);
    }

    public static ContourDocument ReadStream(Stream stream)
    {
        var document = JsonSerializer.Deserialize<ContourDocument>(stream, Format)
            ?? throw new InvalidDataException("Пустой файл проекта.");
        if (document.Version != 1 || document.Blocks == null)
            throw new InvalidDataException("Неизвестный формат проекта.");
        foreach (var entry in document.Blocks)
        {
            if (entry == null || entry.EndChoice < 0 || entry.CenterChoice < 0)
                throw new InvalidDataException("Повреждена запись о выборе решения.");
            Validate(entry.Input);
            entry.Allowance?.Validate();
        }
        if (document.AllowanceChoices?.Any(choice => choice < -1) == true)
            throw new InvalidDataException("Повреждена запись о выборе припуска.");
        document.End.Validate();
        if (document.Pending is CcBlock draft) Validate(draft);
        return document;
    }

    private static void Validate(CcBlock b)
    {
        bool Field(CcField f, bool coordinate = false) => double.IsFinite(f.Value) &&
            (f.State is 0 or 1 || (coordinate && f.State == 3));
        if (b.Kind is < 0 or > 2 || b.Arc.Direction is < 0 or > 1 ||
            b.Transition is < 0 or > 2 || b.Approach is < 0 or > 3 || b.TangentToPrevious is < 0 or > 1 ||
            !double.IsFinite(b.TransitionSize) || (b.Transition != 0 && b.TransitionSize <= 0) ||
            !Field(b.X, true) || !Field(b.Z, true) || !Field(b.Line.A1) || !Field(b.Line.A2) ||
            !Field(b.Line.Length) || !Field(b.Radius) || !Field(b.Arc.I) || !Field(b.Arc.K) ||
            !Field(b.Arc.B1) || !Field(b.Arc.B2))
            throw new InvalidDataException("Некорректные поля блока.");
    }

    public void Write(string path)
    {
        string temp = Path.Combine(Path.GetDirectoryName(Path.GetFullPath(path))!,
            $".{Path.GetFileName(path)}.{Guid.NewGuid():N}.tmp");
        try
        {
            using (var stream = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None))
            {
                JsonSerializer.Serialize(stream, this, Format);
                stream.Flush(true);
            }
            File.Move(temp, path, true);
        }
        finally { if (File.Exists(temp)) File.Delete(temp); }
    }
}

internal sealed class ProjectBlock
{
    [JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
    public BlockAllowance? Allowance { get; set; }
    public required CcBlock Input { get; init; }
    public int? EndChoice { get; set; }
    public int? CenterChoice { get; set; }
}

internal sealed record BlockAllowance
{
    internal static BlockAllowance AlongNormal(double distance, bool left)
    {
        if (!double.IsFinite(distance) || distance < 0)
            throw new FormatException("Введите неотрицательный припуск и выберите сторону обхода.");
        return new BlockAllowance { Normal = true, X = left ? distance : -distance };
    }

    public bool Normal { get; init; }
    public double X { get; init; }
    public double Z { get; init; }

    internal void Validate()
    {
        if (!double.IsFinite(X) || !double.IsFinite(Z) || (Normal && Z != 0))
            throw new InvalidDataException("Проверьте локальный припуск блока.");
    }
}

internal sealed record EndSettings
{
    public static EndSettings Default { get; } = new();
    public int Transition { get; init; }
    public double Size { get; init; }
    public int Direction { get; init; }
    public double GlobalX { get; init; }
    public double GlobalZ { get; init; }
    public bool Diameter { get; init; }
    public bool Left { get; init; } = true;
    public bool ToolEnabled { get; init; }
    public double ToolRadius { get; init; }
    public int ToolTip { get; init; } = 3;
    public bool ToolLeft { get; init; } = true;

    internal void Validate()
    {
        if (Transition is < 0 or > 2 || Direction is < 0 or > 3 || !double.IsFinite(Size) ||
            (Transition == 0 ? Size != 0 : Size <= 0))
            throw new InvalidDataException("Проверьте размер перехода и направление выхода End.");
        if (!double.IsFinite(GlobalX) || !double.IsFinite(GlobalZ) || GlobalX < 0 || GlobalZ < 0)
            throw new InvalidDataException("Припуск End должен быть конечным и неотрицательным.");
        if (ToolTip is < 1 or > 8 || !double.IsFinite(ToolRadius) || ToolRadius < 0)
            throw new InvalidDataException("Проверьте радиус вершины и номер Tool Tip.");
    }

    internal (CcProfilePart[] Parts, string Text) Calculate(SafeContour contour, IReadOnlyList<ProjectBlock> blocks, bool tool, int[] choices)
    {
        Validate();
        if (tool && !ToolEnabled) throw new InvalidOperationException("Включите коррекцию инструмента в End.");
        var settings = blocks.Select(block => block.Allowance is { } local
            ? new CcAllowance { Mode = local.Normal ? 1 : 0, X = local.X, Z = local.Z }
            : new CcAllowance { Mode = Left ? 2 : 3, X = GlobalX, Z = GlobalZ }).ToArray();
        return contour.AllowanceResult(settings, choices, tool ? ToolRadius : 0, ToolLeft, ToolTip);
    }
}
