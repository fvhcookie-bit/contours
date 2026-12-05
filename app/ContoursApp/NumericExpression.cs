using System;
using System.Globalization;
using System.Text.RegularExpressions;

namespace ContoursApp;

internal static class NumericExpression
{
    private static readonly Regex Number = new(@"\G(?:[0-9]+(?:[.,][0-9]*)?|[.,][0-9]+)(?:[eE][+-]?[0-9]+)?");

    public static bool TryRead(string input, out double value)
    {
        value = 0;
        string text = input.Trim();
        if (text.Length > 1024) return false;
        int pos = text.StartsWith('=') ? 1 : 0;

        bool Take(char token)
        {
            while (pos < text.Length && char.IsWhiteSpace(text[pos])) pos++;
            if (pos == text.Length || text[pos] != token) return false;
            pos++;
            return true;
        }

        double Factor()
        {
            bool negative = Take('-');
            if (!negative) Take('+');
            double result;
            if (Take('('))
            {
                result = Sum();
                if (!Take(')')) throw new FormatException();
            }
            else
            {
                Match number = Number.Match(text, pos);
                if (!number.Success) throw new FormatException();
                pos += number.Length;
                result = double.Parse(number.Value.Replace(',', '.'), CultureInfo.InvariantCulture);
            }
            return negative ? -result : result;
        }

        double Product()
        {
            double result = Factor();
            while (true)
            {
                if (Take('*')) result *= Factor();
                else if (Take('/')) result /= Factor();
                else return result;
                if (!double.IsFinite(result)) throw new FormatException();
            }
        }

        double Sum()
        {
            double result = Product();
            while (true)
            {
                if (Take('+')) result += Product();
                else if (Take('-')) result -= Product();
                else return result;
            }
        }

        try
        {
            value = Sum();
            return pos == text.Length && double.IsFinite(value);
        }
        catch (FormatException) { return false; }
    }
}
