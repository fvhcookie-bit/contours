// P/Invoke-граница WPF-приложения с C ABI геометрического ядра (D-026).
using System.Runtime.InteropServices;
using System.Text;

namespace ContoursApp;

// Значения совпадают с CC_* константами core/contour_c.h.
public enum CcFieldState { Unset = 0, Given = 1, Computed = 2 }
public enum CcKind { Point = 0, Line = 1, Arc = 2 }
public enum CcDirection { CounterClockwise = 0, Clockwise = 1 }
public enum CcStatus { Solved = 0, Multiple = 1, Underdetermined = 2, Contradiction = 3 }
public enum CcAppendResult { Ok = 0, Empty = 1, Ambiguous = 2, UnresolvedPrevious = 3, Contradiction = 4, TailUnresolved = 5, InvalidTransition = 6 }

[StructLayout(LayoutKind.Sequential)]
public struct CcField
{
    public double Value;
    public int State;
}

[StructLayout(LayoutKind.Sequential)]
public struct CcPoint
{
    public double X;
    public double Z;
}

[StructLayout(LayoutKind.Sequential)]
public struct CcArcCenter { public double I; public double K; }

[StructLayout(LayoutKind.Sequential)]
public struct CcLineInput
{
    public CcField Length;
    public CcField A1;
    public CcField A2;
}

[StructLayout(LayoutKind.Sequential)]
public struct CcArcInput
{
    public CcField I;
    public CcField K;
    public CcField B1;
    public CcField B2;
    public int Direction;
}

[StructLayout(LayoutKind.Sequential)]
public struct CcBlock
{
    public int Kind;
    public CcField X;
    public CcField Z;
    public CcField Radius;
    public CcLineInput Line;
    public CcArcInput Arc;
    public int TangentToPrevious;
    public int Transition;
    public double TransitionSize;
    public int Approach;
}

[StructLayout(LayoutKind.Sequential)]
public struct CcProfilePart {
    public CcPoint Start, End, Center;
    public double Radius;
    public int Kind, Direction, Source;
}

internal static class NativeMethods
{
#if ANDROID
    private const string Library = "libcontour.so";
#else
    private const string Library = "contour.dll";
#endif
    [DllImport(Library, EntryPoint = "contour_profile", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int Profile(IntPtr handle, [Out] CcProfilePart[]? parts, int capacity);
    [DllImport(Library, EntryPoint = "contour_create", CallingConvention = CallingConvention.Cdecl)]
    internal static extern IntPtr ContourCreate();
    [DllImport(Library, EntryPoint = "contour_destroy", CallingConvention = CallingConvention.Cdecl)]
    internal static extern void ContourDestroy(IntPtr handle);
    [DllImport(Library, EntryPoint = "contour_append_transition", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourAppend(IntPtr handle, ref CcBlock block);
    [DllImport(Library, EntryPoint = "contour_size", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourSize(IntPtr handle);
    [DllImport(Library, EntryPoint = "contour_status", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourStatus(IntPtr handle, int index);
    [DllImport(Library, EntryPoint = "contour_transition_block", CallingConvention = CallingConvention.Cdecl)]
    internal static extern CcBlock ContourBlock(IntPtr handle, int index);
    [DllImport(Library, EntryPoint = "contour_start", CallingConvention = CallingConvention.Cdecl)]
    internal static extern CcPoint ContourStart(IntPtr handle, int index);
    [DllImport(Library, EntryPoint = "contour_output_count", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourOutputCount(IntPtr handle);
    [DllImport(Library, EntryPoint = "contour_output_line", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourOutputLine(IntPtr handle, int index, byte[]? buffer, int bufferSize);
    [DllImport(Library, EntryPoint = "contour_output_count_scaled", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourOutputCountScaled(IntPtr handle, int scaleX);
    [DllImport(Library, EntryPoint = "contour_output_line_scaled", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourOutputLineScaled(IntPtr handle, int index, int scaleX, byte[]? buffer, int bufferSize);
    [DllImport(Library, EntryPoint = "contour_transition_block_given", CallingConvention = CallingConvention.Cdecl)]
    internal static extern CcBlock ContourBlockGiven(IntPtr handle, int index);
    [DllImport(Library, EntryPoint = "contour_alternative_count", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourAlternativeCount(IntPtr handle, int index);
    [DllImport(Library, EntryPoint = "contour_alternative", CallingConvention = CallingConvention.Cdecl)]
    internal static extern CcPoint ContourAlternative(IntPtr handle, int index, int which);
    [DllImport(Library, EntryPoint = "contour_resolve_alternative", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourResolveAlternative(IntPtr handle, int index, int which);
    [DllImport(Library, EntryPoint = "contour_arc_center_alternative_count", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourArcCenterAlternativeCount(IntPtr handle, int index);
    [DllImport(Library, EntryPoint = "contour_arc_center_alternative", CallingConvention = CallingConvention.Cdecl)]
    internal static extern CcArcCenter ContourArcCenterAlternative(IntPtr handle, int index, int which);
    [DllImport(Library, EntryPoint = "contour_resolve_arc_center_alternative", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourResolveArcCenterAlternative(IntPtr handle, int index, int which);
    [DllImport(Library, EntryPoint = "contour_angle", CallingConvention = CallingConvention.Cdecl)]
    internal static extern double ContourAngle(IntPtr handle, int index);
    [DllImport(Library, EntryPoint = "contour_turning_preferred", CallingConvention = CallingConvention.Cdecl)]
    internal static extern int ContourTurningPreferred(double startX, double startZ, double previousAngleRad,
        double firstX, double firstZ, double secondX, double secondZ);
    [DllImport(Library, EntryPoint = "contour_clear", CallingConvention = CallingConvention.Cdecl)]
    internal static extern void ContourClear(IntPtr handle);
}

internal sealed class SafeContour : IDisposable
{
    private IntPtr handle;

    public SafeContour()
    {
        handle = NativeMethods.ContourCreate();
        if (handle == IntPtr.Zero) throw new InvalidOperationException("Не удалось создать контур ядра.");
    }

    public CcProfilePart[] Profile()
    {
        int count = NativeMethods.Profile(handle, null, 0);
        if (count < 0) throw new InvalidOperationException("Ошибка построения профиля");
        var parts = new CcProfilePart[count];
        if (count > 0 && NativeMethods.Profile(handle, parts, count) != count)
            throw new InvalidOperationException("Ошибка чтения профиля");
        return parts;
    }
    public int Append(ref CcBlock block) => NativeMethods.ContourAppend(handle, ref block);
    public int Size => NativeMethods.ContourSize(handle);
    public int Status(int index) => NativeMethods.ContourStatus(handle, index);
    public CcBlock Block(int index) => NativeMethods.ContourBlock(handle, index);
    public CcBlock BlockGiven(int index) => NativeMethods.ContourBlockGiven(handle, index);
    public CcPoint Start(int index) => NativeMethods.ContourStart(handle, index);
    public int AlternativeCount(int index) => NativeMethods.ContourAlternativeCount(handle, index);
    public CcPoint Alternative(int index, int which) => NativeMethods.ContourAlternative(handle, index, which);
    public bool ResolveAlternative(int index, int which) => NativeMethods.ContourResolveAlternative(handle, index, which) == 0;
    public int ArcCenterAlternativeCount(int index) => NativeMethods.ContourArcCenterAlternativeCount(handle, index);
    public CcArcCenter ArcCenterAlternative(int index, int which) => NativeMethods.ContourArcCenterAlternative(handle, index, which);
    public bool ResolveArcCenterAlternative(int index, int which) => NativeMethods.ContourResolveArcCenterAlternative(handle, index, which) == 0;
    public double Angle(int index) => NativeMethods.ContourAngle(handle, index);
    public static int TurningPreferred(CcPoint start, double previousAngle, CcPoint first, CcPoint second) =>
        NativeMethods.ContourTurningPreferred(start.X, start.Z, previousAngle, first.X, first.Z, second.X, second.Z);
    public int OutputCount => NativeMethods.ContourOutputCount(handle);
    public int OutputCountScaled(int scaleX) => NativeMethods.ContourOutputCountScaled(handle, scaleX);
    public string OutputLine(int index)
    {
        int length = NativeMethods.ContourOutputLine(handle, index, null, 0);
        if (length < 0) return string.Empty;  // некорректный index/хэндл — не давать упасть
        byte[] buffer = new byte[length + 1];
        int written = NativeMethods.ContourOutputLine(handle, index, buffer, buffer.Length);
        return System.Text.Encoding.ASCII.GetString(buffer, 0, written);
    }
    public string OutputLineScaled(int index, int scaleX)
    {
        int length = NativeMethods.ContourOutputLineScaled(handle, index, scaleX, null, 0);
        if (length < 0) return string.Empty;
        byte[] buffer = new byte[length + 1];
        int written = NativeMethods.ContourOutputLineScaled(handle, index, scaleX, buffer, buffer.Length);
        return Encoding.ASCII.GetString(buffer, 0, written);
    }
    public void Clear() => NativeMethods.ContourClear(handle);

    public void Dispose()
    {
        if (handle != IntPtr.Zero)
        {
            NativeMethods.ContourDestroy(handle);
            handle = IntPtr.Zero;
        }
        GC.SuppressFinalize(this);
    }
}
