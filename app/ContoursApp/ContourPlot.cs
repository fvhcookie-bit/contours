using System.Globalization;
using System.Windows;
using System.Windows.Media;
using System.Windows.Input;

namespace ContoursApp;

// Координаты рисунка до масштабирования: (Z, −X), где X — радиус.
public sealed class ContourPlot : FrameworkElement
{
    private readonly List<(int Index, Geometry Geometry, bool IsPoint)> shapes = new();
    private readonly List<(Geometry Geometry, bool IsPoint)> allowanceShapes = new();
    private Rect bounds = Rect.Empty;
    private int selected = -1;
    private double zoom = 1;
    private Rect manualBounds = Rect.Empty;

    private Vector pan;
    private Point? dragPosition;

    public void SelectBlock(int index)
    {
        selected = index;
        InvalidateVisual();
    }

    public void ChangeZoom(double factor) =>
        ZoomAt(factor, new Point(ActualWidth / 2, ActualHeight / 2));

    private void ZoomAt(double factor, Point anchor)
    {
        if (bounds.IsEmpty) return;
        if (factor == 0) ResetView();
        else
        {
            if (manualBounds.IsEmpty) manualBounds = bounds;
            double next = Math.Clamp(zoom * factor, 0.125, 32);
            Vector offset = anchor - new Point(ActualWidth / 2, ActualHeight / 2);
            pan = offset + (pan - offset) * (next / zoom);
            zoom = next;
        }
        InvalidateVisual();
    }

    private void ResetView()
    {
        zoom = 1;
        manualBounds = Rect.Empty;
        pan = default;
        if (IsMouseCaptured) ReleaseMouseCapture();
    }

    protected override void OnMouseWheel(MouseWheelEventArgs e)
    {
        base.OnMouseWheel(e);
        ZoomAt(Math.Pow(1.25, e.Delta / 120.0), e.GetPosition(this));
        e.Handled = true;
    }

    protected override void OnMouseLeftButtonDown(MouseButtonEventArgs e)
    {
        base.OnMouseLeftButtonDown(e);
        if (bounds.IsEmpty || !CaptureMouse()) return;
        dragPosition = e.GetPosition(this);
        Cursor = Cursors.SizeAll;
        e.Handled = true;
    }

    protected override void OnMouseMove(MouseEventArgs e)
    {
        base.OnMouseMove(e);
        if (dragPosition is not Point last || !IsMouseCaptured) return;
        if (e.LeftButton == MouseButtonState.Released) { ReleaseMouseCapture(); return; }
        Point current = e.GetPosition(this);
        if (manualBounds.IsEmpty) manualBounds = bounds;
        pan += current - last;
        dragPosition = current;
        InvalidateVisual();
    }

    protected override void OnMouseLeftButtonUp(MouseButtonEventArgs e)
    {
        base.OnMouseLeftButtonUp(e);
        if (!IsMouseCaptured) return;
        ReleaseMouseCapture();
        e.Handled = true;
    }

    protected override void OnLostMouseCapture(MouseEventArgs e)
    {
        base.OnLostMouseCapture(e);
        dragPosition = null;
        Cursor = null;
    }

    internal void UpdateContour(SafeContour contour)
    {
        UpdateContour(contour.Profile(), contour, null);
    }

    internal void UpdateContour(CcProfilePart[] profile, SafeContour source, CcProfilePart[]? allowance)
    {
        shapes.Clear();
        allowanceShapes.Clear();
        bounds = Rect.Empty;
        (Geometry Shape, bool IsPoint) MakeShape(CcProfilePart part)
        {
            Point end = new(part.End.Z, -part.End.X);
            bool point = part.Kind == (int)CcKind.Point;
            Point start = point ? end : new Point(part.Start.Z, -part.Start.X);
            Geometry shape;
            if (part.Kind == (int)CcKind.Arc)
            {
                var b = source.Block(part.Source);
                b.Arc.I.Value = part.Center.X;
                b.Arc.K.Value = part.Center.Z;
                b.Arc.Direction = part.Direction;
                shape = Arc(start, end, b);
            }
            else shape = new LineGeometry(start, end);
            return (shape, point);
        }
        foreach (var part in profile)
        {
            var (shape, point) = MakeShape(part);
            shapes.Add((part.Source, shape, point));
            bounds.Union(shape.Bounds);
        }
        if (allowance != null)
            foreach (var part in allowance)
            {
                var item = MakeShape(part);
                allowanceShapes.Add(item);
                bounds.Union(item.Shape.Bounds);
            }
        if (shapes.Count == 0) ResetView();
        InvalidateVisual();
    }

    private static Geometry Arc(Point start, Point end, CcBlock b)
    {
        Point center = new(b.Arc.K.Value, -b.Arc.I.Value);
        double radius = (start - center).Length;
        if (radius == 0) return new LineGeometry(start, end);
        bool clockwiseOnScreen = b.Arc.Direction == (int)CcDirection.Clockwise;
        if (start == end && b.Arc.B2.Value >= 360)
            return new EllipseGeometry(center, radius, radius);
        double turn = Vector.AngleBetween(start - center, end - center);
        bool large = clockwiseOnScreen ? turn < 0 : turn > 0;
        StreamGeometry path = new();
        using var pen = path.Open();
        pen.BeginFigure(start, false, false);
        pen.ArcTo(end, new Size(radius, radius), 0, large,
            clockwiseOnScreen ? SweepDirection.Clockwise : SweepDirection.Counterclockwise, true, false);
        return path;
    }

    protected override void OnRender(DrawingContext dc)
    {
        base.OnRender(dc);
        dc.DrawRectangle(Brushes.WhiteSmoke, null, new Rect(RenderSize));
        Rect view = manualBounds.IsEmpty ? bounds : manualBounds;
        if (view.IsEmpty) view = new Rect(-5, -5, 10, 10);
        double scale = zoom * Math.Min(Math.Max(1, ActualWidth - 90) / Math.Max(1, view.Width),
                                       Math.Max(1, ActualHeight - 90) / Math.Max(1, view.Height));
        double ox = ActualWidth / 2 + pan.X - (view.X + view.Width / 2) * scale;
        double oy = ActualHeight / 2 + pan.Y - (view.Y + view.Height / 2) * scale;
        var transform = new MatrixTransform(scale, 0, 0, scale, ox, oy);
        double step = Math.Pow(10, Math.Ceiling(Math.Log10(55 / scale)));
        if (step * scale > 240) step /= 4;
        var grid = new Pen(Brushes.Gainsboro, 1);
        void Label(string text, double x, double y) => dc.DrawText(new FormattedText(text,
            CultureInfo.CurrentCulture, FlowDirection.LeftToRight, new Typeface("Segoe UI"), 11,
            Brushes.DimGray, VisualTreeHelper.GetDpi(this).PixelsPerDip), new Point(x,y));
        for (double x = ox % (step * scale); x < ActualWidth; x += step * scale)
        {
            dc.DrawLine(grid, new Point(x,0), new Point(x,ActualHeight));
            Label(((x-ox)/scale).ToString("0.###"), x+2, ActualHeight-18);
        }
        for (double y = oy % (step * scale); y < ActualHeight; y += step * scale)
        {
            dc.DrawLine(grid, new Point(0,y), new Point(ActualWidth,y));
            Label((2*(oy-y)/scale).ToString("0.###"), 2, y+1);
        }
        Label("X ⌀ ↑", 4, 3);
        Label("Z →", Math.Max(0,ActualWidth-32), ActualHeight-34);
        foreach (var item in shapes)
        {
            var brush = item.Index == selected ? Brushes.DarkOrange : Brushes.Black;
            if (item.IsPoint)
                dc.DrawEllipse(brush, null, transform.Transform(((LineGeometry)item.Geometry).StartPoint), 3, 3);
            else
            {
                var geometry = item.Geometry.Clone();
                geometry.Transform = transform;
                dc.DrawGeometry(null, new Pen(brush, item.Index == selected ? 3 : 1.7), geometry);
            }
        }
        foreach (var item in allowanceShapes)
        {
            var pen = new Pen(Brushes.Crimson, item.IsPoint ? 2.5 : 2.2) { DashStyle = DashStyles.Dash };
            if (item.IsPoint)
                dc.DrawEllipse(Brushes.Crimson, null, transform.Transform(((LineGeometry)item.Geometry).StartPoint), 4, 4);
            else
            {
                var geometry = item.Geometry.Clone();
                geometry.Transform = transform;
                dc.DrawGeometry(null, pen, geometry);
            }
        }
    }
}
