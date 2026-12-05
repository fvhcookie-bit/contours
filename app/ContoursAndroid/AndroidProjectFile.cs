using Android.App;
using Android.Content;
using Android.Provider;
using System.Text;

namespace ContoursApp;

internal sealed record AndroidProjectFile(Android.Net.Uri Uri, string Name)
{
    private const int RequestCode = 4107;
    private static TaskCompletionSource<AndroidProjectFile?>? pending;

    internal static Task<AndroidProjectFile?> PickAsync(bool create, string suggestedName)
    {
        if (pending != null) throw new InvalidOperationException("Выбор файла уже открыт.");

        var activity = Platform.CurrentActivity ?? throw new InvalidOperationException("Нет активного окна Android.");
        var completion = new TaskCompletionSource<AndroidProjectFile?>(TaskCreationOptions.RunContinuationsAsynchronously);
        pending = completion;
        var intent = new Intent(create ? Intent.ActionCreateDocument : Intent.ActionOpenDocument);
        intent.AddCategory(Intent.CategoryOpenable);
        intent.SetType("*/*");
        intent.PutExtra(Intent.ExtraMimeTypes, new[] { "application/octet-stream", "application/json", "text/plain" });
        intent.AddFlags(ActivityFlags.GrantReadUriPermission | ActivityFlags.GrantWriteUriPermission);
        if (create)
        {
            intent.PutExtra(Intent.ExtraTitle, string.IsNullOrWhiteSpace(suggestedName) ? "Контур.contour" : suggestedName);
        }

        try { activity.StartActivityForResult(intent, RequestCode); }
        catch
        {
            pending = null;
            throw;
        }
        return completion.Task;
    }

    internal static void Complete(int requestCode, Result resultCode, Intent? data)
    {
        if (requestCode != RequestCode || pending is not { } completion) return;
        pending = null;
        if (resultCode != Result.Ok || data?.Data is not Android.Net.Uri uri)
        {
            completion.TrySetResult(null);
            return;
        }

        try
        {
            using var cursor = Android.App.Application.Context.ContentResolver!.Query(uri, ["_display_name"], null, null, null);
            string name = cursor != null && cursor.MoveToFirst() ? cursor.GetString(0) ?? "Контур.contour" : "Контур.contour";
            completion.TrySetResult(new AndroidProjectFile(uri, name));
        }
        catch (Exception ex) { completion.TrySetException(ex); }
    }

    internal ContourDocument Read()
    {
        using var stream = Android.App.Application.Context.ContentResolver!.OpenInputStream(Uri)
            ?? throw new IOException("Не удалось открыть файл проекта.");
        return ContourDocument.ReadStream(stream);
    }

    internal void Write(ContourDocument document)
    {
        byte[] replacement = Encoding.UTF8.GetBytes(document.Encode());
        var resolver = Android.App.Application.Context.ContentResolver!;
        byte[]? previous = null;
        try
        {
            using var oldStream = resolver.OpenInputStream(Uri);
            if (oldStream != null)
            {
                using var buffer = new MemoryStream();
                oldStream.CopyTo(buffer);
                previous = buffer.ToArray();
            }
        }
        catch (FileNotFoundException) { }

        try
        {
            using var stream = resolver.OpenOutputStream(Uri, "wt")
                ?? throw new IOException("Не удалось открыть файл для записи.");
            stream.Write(replacement, 0, replacement.Length);
            stream.Flush();
        }
        catch
        {
            if (previous != null)
            {
                try
                {
                    using var restore = resolver.OpenOutputStream(Uri, "wt");
                    if (restore == null) throw new IOException("Недоступен поток восстановления.");
                    {
                        restore.Write(previous, 0, previous.Length);
                        restore.Flush();
                    }
                }
                catch (Exception restoreError)
                {
                    throw new IOException("Запись прервана, восстановить прежнее содержимое файла не удалось.", restoreError);
                }
            }
            throw;
        }
    }
}
