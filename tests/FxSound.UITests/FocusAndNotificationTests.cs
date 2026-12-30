using System.Collections.Concurrent;
using System.Drawing;
using FlaUI.Core.AutomationElements;
using FlaUI.Core.Capturing;
using FlaUI.Core.Definitions;
using FlaUI.Core.Tools;
using Xunit;

namespace FxSound.UITests;

/// <summary>
/// Issue #17, PR 3: a visible focus ring on the control that has keyboard focus, and screen reader
/// announcements for notification messages.
/// </summary>
[Collection(FxSoundCollection.Name)]
[Trait(TestArea.Name, TestArea.Main)]
public sealed class FocusAndNotificationTests : IDisposable
{
    private readonly FxSoundApp app_;

    public FocusAndNotificationTests(FxSoundApp app)
    {
        app_ = app;
        app_.CloseExtraWindows();
    }

    public void Dispose() => app_.CloseExtraWindows();

    [Fact]
    public void FocusRing_IsDrawnAroundTheFocusedButtonOnly()
    {
        var main = app_.MainWindow();
        var power = FxSoundApp.FindButton(main, "Power");
        var menu = FxSoundApp.FindButton(main, "Menu");

        // FxSound draws no ring when the focus moves within half a second of a mouse click (a click
        // focuses what it clicks): let any click from an earlier test age out
        Thread.Sleep(700);

        menu.Focus();
        FxSoundApp.Settle();
        var margin = MarginAround(power);
        using var without_focus = CaptureAround(power, margin);
        var elements_without_ring = main.FindAllDescendants().Length;

        power.Focus();
        FxSoundApp.Settle();
        using var with_focus = CaptureAround(power, margin);

        // The ring is a thin, half transparent line in the theme's highlight colour: count the pixels
        // around the button that changed when it got the focus
        var changed = ChangedPixelsOutside(without_focus, with_focus, margin);
        var perimeter = 2 * (power.BoundingRectangle.Width + power.BoundingRectangle.Height);
        Assert.True(changed > perimeter / 2, $"Expected a focus ring around Power: {changed} pixels changed, perimeter {perimeter}");

        // The ring is only a drawing: it adds no element for screen readers to read
        Assert.Equal(elements_without_ring, main.FindAllDescendants().Length);
    }

    [SkippableFact]
    public void PresetChangedFromOutside_IsAnnounced()
    {
        using var status = app_.ReadStatus();
        Skip.IfNot(status.RootElement.GetProperty("power").GetBoolean(), "FxSound is off: presets only change while it is on");
        var current = status.RootElement.GetProperty("selected_preset").GetString() ?? "";
        var other = status.RootElement.GetProperty("presets").GetProperty("built_in").EnumerateArray()
            .Concat(status.RootElement.GetProperty("presets").GetProperty("user_defined").EnumerateArray())
            .Select(p => p.GetProperty("name").GetString() ?? "")
            .FirstOrDefault(name => name.Length > 0 && name != current);
        Skip.If(other == null, "Only one preset");

        var notifications = new ConcurrentQueue<string>();
        using var handler = app_.Automation.GetDesktop().RegisterNotificationEvent(TreeScope.Subtree, (_, _, _, text, _) => notifications.Enqueue(text));

        // Like a hotkey or the tray menu, changes the preset without any FxSound control having the focus
        var expected = $"Preset: {other}";
        System.Diagnostics.Process.Start(app_.ExePath, $"--preset=\"{other}\"")?.WaitForExit(10000);
        try
        {
            var shown = Retry.WhileNull(() => app_.FindTopLevelWindow(expected), TimeSpan.FromSeconds(5), TimeSpan.FromMilliseconds(100)).Result;
            Skip.If(shown == null, "No notification shown: notifications are hidden in Settings, or Windows is in quiet hours");

            var announced = Retry.WhileFalse(() => notifications.Contains(expected), TimeSpan.FromSeconds(3), TimeSpan.FromMilliseconds(100)).Result;
            Assert.True(announced, $"Expected the announcement '{expected}', got [{string.Join(", ", notifications)}]");
        }
        finally
        {
            System.Diagnostics.Process.Start(app_.ExePath, $"--preset=\"{current}\"")?.WaitForExit(10000);
        }
    }

    [System.Runtime.InteropServices.DllImport("user32.dll")]
    private static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);

    private static readonly IntPtr PerMonitorAwareV2 = new(-4);

    // Around the element: an icon button's 36 pixel ring is up to half the button's size outside it, in
    // screen pixels (display scaling)
    internal static int MarginAround(AutomationElement element) =>
        Math.Max(8, Math.Max(element.BoundingRectangle.Width, element.BoundingRectangle.Height) * 3 / 4);

    internal static Bitmap CaptureAround(AutomationElement element, int margin)
    {
        // Screen pixels: the test host is not DPI aware, so its screen capture would be scaled and
        // would not line up with the element's position
        var previous = SetThreadDpiAwarenessContext(PerMonitorAwareV2);
        try
        {
            using var image = Capture.Rectangle(Rectangle.Inflate(element.BoundingRectangle, margin, margin));
            return new Bitmap(image.Bitmap);
        }
        finally
        {
            SetThreadDpiAwarenessContext(previous);
        }
    }

    /// <summary>Pixels outside the element (its own image may change with focus) that differ.</summary>
    internal static int ChangedPixelsOutside(Bitmap before, Bitmap after, int margin)
    {
        var count = 0;
        for (var y = 0; y < Math.Min(before.Height, after.Height); y++)
        {
            for (var x = 0; x < Math.Min(before.Width, after.Width); x++)
            {
                if (x >= margin && x < before.Width - margin && y >= margin && y < before.Height - margin)
                {
                    continue;
                }
                var a = before.GetPixel(x, y);
                var b = after.GetPixel(x, y);
                if (Math.Abs(a.R - b.R) + Math.Abs(a.G - b.G) + Math.Abs(a.B - b.B) > 30)
                {
                    count++;
                }
            }
        }
        return count;
    }
}
