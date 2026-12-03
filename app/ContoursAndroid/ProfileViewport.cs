namespace ContoursApp;

// Coordinates are relative to the centre of the drawing, in display-independent units.
internal sealed class ProfileViewport
{
    public double Zoom { get; private set; } = 1;
    public double X { get; private set; }
    public double Y { get; private set; }

    private int contacts;
    private double previousX, previousY, previousSpan;

    public void EndGesture() => contacts = 0;

    public bool Track(int count, double x, double y, double span, bool moving)
    {
        bool update = moving && count == contacts;
        if (update)
            Move(previousX, previousY, x, y, span > 0 && previousSpan > 0 ? span / previousSpan : 1);
        contacts = count;
        previousX = x;
        previousY = y;
        previousSpan = span;
        return update;
    }

    public void Move(double fromX, double fromY, double toX, double toY, double factor)
    {
        double zoom = Math.Clamp(Zoom * factor, 0.25, 16);
        double ratio = zoom / Zoom;
        X = toX + (X - fromX) * ratio;
        Y = toY + (Y - fromY) * ratio;
        Zoom = zoom;
    }
}
