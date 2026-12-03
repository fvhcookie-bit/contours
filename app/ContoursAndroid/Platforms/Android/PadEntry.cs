using Android.Content;
using Android.Graphics;
using Android.Views;
using Android.Views.InputMethods;
using Microsoft.Maui.Handlers;
using Microsoft.Maui.Platform;

namespace ContoursApp;

internal sealed class PadEntry : Entry { }

internal sealed class PadEntryHandler : EntryHandler
{
    protected override MauiAppCompatEditText CreatePlatformView() => new PadEditText(Context)
    {
        ShowSoftInputOnFocus = false,
    };

    // Keep native touch selection and caret rendering while the in-app keypad owns input.
    private sealed class PadEditText(Context context) : MauiAppCompatEditText(context)
    {
        private float downX, downY;
        private readonly int touchSlop = ViewConfiguration.Get(context)!.ScaledTouchSlop;
        private readonly Android.Graphics.Paint caret = new() { Color = Android.Graphics.Color.Rgb(11, 92, 173), StrokeWidth = 3 };

        public override bool OnTouchEvent(MotionEvent? e)
        {
            if (e == null) return false;
            if (e.ActionMasked == MotionEventActions.Down)
            {
                downX = e.GetX();
                downY = e.GetY();
            }
            bool handled = base.OnTouchEvent(e);
            if (e.ActionMasked == MotionEventActions.Up && HasFocus && Layout is { } layout &&
                e.EventTime - e.DownTime < ViewConfiguration.LongPressTimeout &&
                Math.Abs(e.GetX() - downX) < touchSlop &&
                Math.Abs(e.GetY() - downY) < touchSlop &&
                SelectionStart == SelectionEnd)
            {
                float x = e.GetX() - TotalPaddingLeft + ScrollX;
                int offset = layout.GetOffsetForHorizontal(0, x);
                SetSelection(offset);
            }
            return handled;
        }

        protected override void OnDraw(Canvas canvas)
        {
            base.OnDraw(canvas);
            if (!HasFocus || SelectionStart < 0 || SelectionStart != SelectionEnd || Layout is not { } layout) return;
            float x = TotalPaddingLeft + layout.GetPrimaryHorizontal(SelectionStart);
            float y = Baseline;
            canvas.DrawLine(x, y + Paint!.Ascent(), x, y + Paint.Descent(), caret);
        }

        public override IInputConnection? OnCreateInputConnection(EditorInfo? attributes) => null;
        public override bool OnCheckIsTextEditor() => false;
    }
}
