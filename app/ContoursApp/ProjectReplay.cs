using System.IO;

namespace ContoursApp;

internal static class ProjectReplay
{
    internal static SafeContour Build(ContourDocument document, Func<SafeContour, int, bool, int?>? pick = null, Func<CcAppendResult, string>? describe = null)
    {
        var temp = new SafeContour();
        void Resolve(int index)
        {
            bool centers = temp.ArcCenterAlternativeCount(index) > 0;
            var entry = document.Blocks[index];
            int? choice = centers ? entry.CenterChoice : entry.EndChoice;
            int count = centers ? temp.ArcCenterAlternativeCount(index) : temp.AlternativeCount(index);
            if ((choice == null || choice >= count) && pick != null)
                choice = pick(temp, index, centers) ?? throw new OperationCanceledException();
            if (choice == null || !(centers ? temp.ResolveArcCenterAlternative(index, choice.Value) :
                                              temp.ResolveAlternative(index, choice.Value)))
                throw new InvalidDataException($"Не удалось восстановить выбор для блока №{index + 1}.");
            if (centers) entry.CenterChoice = choice; else entry.EndChoice = choice;
        }
        try
        {
            for (int i = 0; i < document.Blocks.Count; i++)
            {
                var entry = document.Blocks[i];
                var b = entry.Input;
                var result = (CcAppendResult)temp.Append(ref b);
                if (result == CcAppendResult.Ambiguous && i > 0)
                {
                    Resolve(i - 1);
                    result = (CcAppendResult)temp.Append(ref b);
                }
                if (result != CcAppendResult.Ok)
                    throw new InvalidDataException($"Блок №{i + 1}: {describe?.Invoke(result) ?? result.ToString()}");
                if (temp.Status(i) == (int)CcStatus.Multiple &&
                    (entry.EndChoice != null || entry.CenterChoice != null || i + 1 < document.Blocks.Count || pick != null))
                    Resolve(i);
            }
            if (document.Pending is CcBlock draft &&
                (CcAppendResult)temp.Append(ref draft) != CcAppendResult.Ambiguous)
                throw new InvalidDataException("Не удалось восстановить отложенный выбор точки стыка.");
            temp.SetEnd(document.End);
            return temp;
        }
        catch { temp.Dispose(); throw; }
    }
}
