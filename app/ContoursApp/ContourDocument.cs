using System.IO;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace ContoursApp;

internal sealed class ContourDocument
{
    public required int Version { get; init; }
    public required List<ProjectBlock> Blocks { get; init; }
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
        }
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
    public required CcBlock Input { get; init; }
    public int? EndChoice { get; set; }
    public int? CenterChoice { get; set; }
}
