namespace ContoursApp;

internal static class MobilePreview
{
    // Reuse the saved choices before the draft, without changing the live project.
    internal static CcBlock? Calculate(ContourDocument project, int index, CcBlock draft)
    {
        if (draft.Kind is not (1 or (int)CcKind.Arc) || index < 1 || index > project.Blocks.Count) return null;
        if (draft.Kind == 1 && draft.Line.Length.State == 0 && draft.Line.A1.State == 0 && draft.Line.A2.State == 0 &&
            (draft.X.State == 0 || draft.Z.State == 0)) return null;
        if (draft.Kind == (int)CcKind.Arc && draft.X.State == 0 && draft.Z.State == 0 && draft.Radius.State == 0 &&
            draft.Arc.I.State == 0 && draft.Arc.K.State == 0 && draft.Arc.B2.State == 0) return null;

        var prefix = new ContourDocument
        {
            Version = project.Version,
            Blocks = project.Blocks.Take(index).Select(block => new ProjectBlock
            {
                Input = block.Input, EndChoice = block.EndChoice, CenterChoice = block.CenterChoice
            }).ToList()
        };
        using var probe = ProjectReplay.Build(prefix);
        if (probe.Append(ref draft) != (int)CcAppendResult.Ok || probe.Status(index) != (int)CcStatus.Solved)
            return null;
        var solved = probe.Block(index);
        if (draft.Kind != 1) return solved;
        var start = probe.Start(index);
        double length = double.Hypot(solved.X.Value - start.X, solved.Z.Value - start.Z);
        solved.Line.Length = Computed(length);
        if (length > 0)
        {
            double angle = probe.Angle(index) * 180 / Math.PI;
            if (draft.Line.A2.State == 0) solved.Line.A1 = Computed(angle);
            if (draft.Line.A1.State == 0) solved.Line.A2 = Computed(Math.IEEERemainder(angle - probe.Angle(index - 1) * 180 / Math.PI, 360));
        }
        return solved;
    }

    private static CcField Computed(double value) => new() { State = (int)CcFieldState.Computed, Value = value };
}
