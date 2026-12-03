using Microsoft.Maui.Graphics;

namespace ContoursApp;

internal sealed class ProfileDrawing : IDrawable
{
    public CcProfilePart[] Parts { get; set; } = [];
    public CcProfilePart[] PreviewParts { get; set; } = [];
    public HashSet<int> FullCircles { get; set; } = [];
    public int Selected { get; set; } = -1;
    public ProfileViewport Viewport { get; set; } = new();

    // The horizontal coordinate is Z. Positive X points up on the drawing.
    private static double Angle(CcPoint p, CcPoint center) => Math.Atan2(p.X - center.X, p.Z - center.Z);
    private static double Positive(double angle) => (angle % Math.Tau + Math.Tau) % Math.Tau;
    private static double Travel(CcProfilePart part, double angle)
    {
        double start = Angle(part.Start, part.Center);
        return Positive(part.Direction == 0 ? angle - start : start - angle);
    }

    private double Sweep(CcProfilePart part) =>
        part.Start.X == part.End.X && part.Start.Z == part.End.Z && FullCircles.Contains(part.Source)
            ? Math.Tau : Travel(part, Angle(part.End, part.Center));

    public void Draw(ICanvas canvas, RectF area)
    {
        canvas.FillColor = Colors.White;
        canvas.FillRectangle(area);
        if (Parts.Length == 0 && PreviewParts.Length == 0 || area.Width <= 32 || area.Height <= 32) return;
        double left = double.PositiveInfinity, right = double.NegativeInfinity;
        double bottom = double.PositiveInfinity, top = double.NegativeInfinity;
        void Include(double z, double x)
        {
            left = Math.Min(left, z); right = Math.Max(right, z);
            bottom = Math.Min(bottom, x); top = Math.Max(top, x);
        }
        foreach (var part in Parts.Concat(PreviewParts))
        {
            if (part.Kind != 0) Include(part.Start.Z, part.Start.X);
            Include(part.End.Z, part.End.X);
            if (part.Kind != 2) continue;
            double sweep = Sweep(part);
            for (int i = 0; i < 4; i++)
            {
                double a = i * Math.PI / 2;
                if (Travel(part, a) <= sweep)
                    Include(part.Center.Z + part.Radius * Math.Cos(a), part.Center.X + part.Radius * Math.Sin(a));
            }
        }
        double scale = Viewport.Zoom * Math.Min((area.Width - 32) / Math.Max(1, right - left),
                                        (area.Height - 32) / Math.Max(1, top - bottom));
        float U(double z) => (float)(area.Center.X + Viewport.X + (z - (left / 2 + right / 2)) * scale);
        float V(double x) => (float)(area.Center.Y + Viewport.Y - (x - (bottom / 2 + top / 2)) * scale);
        double step = Math.Pow(10, Math.Floor(Math.Log10(48 / scale)));
        if (step * scale < 24) step *= 5;
        double spacing = step * scale;
        if (double.IsFinite(spacing) && spacing >= 1)
        {
            canvas.StrokeColor = Color.FromArgb("#ECECEC");
            canvas.StrokeSize = 1;
            for (double u = area.Left + ((U(0) - area.Left) % spacing + spacing) % spacing; u <= area.Right; u += spacing)
                canvas.DrawLine((float)u, area.Top, (float)u, area.Bottom);
            for (double v = area.Top + ((V(0) - area.Top) % spacing + spacing) % spacing; v <= area.Bottom; v += spacing)
                canvas.DrawLine(area.Left, (float)v, area.Right, (float)v);
        }
        canvas.StrokeColor = Colors.Gray;
        canvas.StrokeSize = 1;
        if (V(0) >= area.Top && V(0) <= area.Bottom) canvas.DrawLine(area.Left, V(0), area.Right, V(0));
        if (U(0) >= area.Left && U(0) <= area.Right) canvas.DrawLine(U(0), area.Top, U(0), area.Bottom);
        foreach (var part in Parts)
            DrawPart(part, part.Source == Selected ? Colors.DarkOrange : Colors.Black);
        foreach (var part in PreviewParts)
            DrawPart(part, Color.FromArgb("#1976D2"));

        void DrawPart(CcProfilePart part, Color color)
        {
            canvas.StrokeColor = canvas.FillColor = color;
            canvas.StrokeSize = 2;
            float u = U(part.Start.Z), v = V(part.Start.X);
            if (part.Kind == 0) canvas.FillCircle(U(part.End.Z), V(part.End.X), 3);
            else if (part.Kind == 1) canvas.DrawLine(u, v, U(part.End.Z), V(part.End.X));
            else
            {
                double start = Angle(part.Start, part.Center);
                double sweep = Sweep(part);
                int steps = (int)Math.Clamp(Math.Ceiling(sweep * Math.Sqrt(Math.Max(1, scale * part.Radius))), 2, 4096);
                for (int i = 1; i <= steps; i++)
                {
                    double a = start + (part.Direction == 0 ? sweep : -sweep) * i / steps;
                    float nextU = i == steps ? U(part.End.Z) : U(part.Center.Z + part.Radius * Math.Cos(a));
                    float nextV = i == steps ? V(part.End.X) : V(part.Center.X + part.Radius * Math.Sin(a));
                    canvas.DrawLine(u, v, nextU, nextV);
                    u = nextU; v = nextV;
                }
            }
        }
    }
}
