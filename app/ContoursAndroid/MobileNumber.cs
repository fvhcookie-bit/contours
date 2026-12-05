using System.Globalization;

namespace ContoursApp;

internal static class MobileNumber
{
    internal static bool Calculate(string expression, bool coordinate, out string result)
    {
        result = "";
        if (!Read(expression, coordinate, out double number, out bool relative)) return false;
        string prefix = relative ? (number < 0 ? "--" : "++") : "";
        result = prefix + (relative ? Math.Abs(number) : number).ToString("R", CultureInfo.InvariantCulture);
        return true;
    }
    internal static bool Read(string text, bool coord, out double number, out bool relative)
    {
        text = text.Trim();
        relative = text.StartsWith("++") || text.StartsWith("--");
        number = 0;
        if (relative && !coord) return false;
        if (!NumericExpression.TryRead(relative ? text[2..] : text, out number)) return false;
        if (relative && text.StartsWith("--")) number = -number;
        return true;
    }
}
