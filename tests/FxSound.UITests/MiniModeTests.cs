using FlaUI.Core.AutomationElements;
using FlaUI.Core.Definitions;
using Xunit;

namespace FxSound.UITests;

/// <summary>
/// The main window in the compact (mini, "Lite") view: the title bar and the preset and playback device
/// lists must be reachable with Tab, named, and show a focus ring. The tests switch FxSound to the compact
/// view and back to the full view when they finish.
/// </summary>
[Collection(FxSoundCollection.Name)]
[Trait(TestArea.Name, TestArea.MiniMode)]
public sealed class MiniModeTests : IDisposable
{
    private readonly FxSoundApp app_;

    public MiniModeTests(FxSoundApp app)
    {
        app_ = app;
        app_.CloseExtraWindows();
    }

    // Leave FxSound in the full view, which the other tests expect
    public void Dispose()
    {
        app_.CloseExtraWindows();
        app_.MainWindow();
    }

    [Fact]
    public void MiniMode_ResizeButton_SwitchesToTheFullView()
    {
        var mini = app_.MiniWindow();

        FxSoundApp.FindButton(mini, "Switch to full view");
    }

    [Fact]
    public void MiniMode_TitleBar_TabOrderIsLeftToRightAndNamed()
    {
        var mini = app_.MiniWindow();
        FxSoundApp.FindButton(mini, "Menu").Focus();
        FxSoundApp.Settle();
        Assert.Equal("Menu", app_.Focused().Name);

        // Tab through the title bar to Close
        var visited = new List<AutomationElement> { app_.Focused() };
        while (visited.Count < 8 && visited[^1].Name != "Close")
        {
            visited.Add(app_.Tab());
        }
        var description = string.Join(" -> ", visited.Select(FxSoundApp.Describe));

        Assert.True(visited[^1].Name == "Close", $"Close not reached from Menu: {description}");
        Assert.All(visited, e =>
        {
            Assert.Equal(ControlType.Button, e.ControlType);
            Assert.False(string.IsNullOrWhiteSpace(e.Name), $"Unnamed title bar button: {description}");
        });
        var lefts = visited.Select(e => e.BoundingRectangle.Left).ToArray();
        Assert.True(lefts.SequenceEqual(lefts.OrderBy(x => x)), $"Tab order is not left to right: {description}");
    }

    [Theory]
    [InlineData("Preset")]
    [InlineData("Playback device")]
    public void MiniMode_List_IsNamedAndReachableWithTab(string name)
    {
        var mini = app_.MiniWindow();
        var list = mini.FindFirstDescendant(cf => cf.ByControlType(ControlType.ComboBox).And(cf.ByName(name)));
        Assert.True(list != null, $"List box '{name}' not found");

        // Tab from Close moves into the content and reaches the list
        FxSoundApp.FindButton(mini, "Close").Focus();
        FxSoundApp.Settle();
        var visited = new List<AutomationElement>();
        for (var i = 0; i < 6 && (visited.Count == 0 || visited[^1].Name != name); i++)
        {
            visited.Add(app_.Tab());
        }
        Assert.True(visited.Count > 0 && visited[^1].Name == name,
            $"'{name}' not reached with Tab: {string.Join(" -> ", visited.Select(FxSoundApp.Describe))}");
    }

    [Fact]
    public void MiniMode_FocusRing_IsDrawnAroundTheFocusedButton()
    {
        var mini = app_.MiniWindow();
        var power = FxSoundApp.FindButton(mini, "Power");
        var menu = FxSoundApp.FindButton(mini, "Menu");

        // No ring for focus that follows a mouse click: let any click from an earlier test age out
        Thread.Sleep(700);

        menu.Focus();
        FxSoundApp.Settle();
        var margin = FocusAndNotificationTests.MarginAround(power);
        using var without_focus = FocusAndNotificationTests.CaptureAround(power, margin);

        power.Focus();
        FxSoundApp.Settle();
        using var with_focus = FocusAndNotificationTests.CaptureAround(power, margin);

        var changed = FocusAndNotificationTests.ChangedPixelsOutside(without_focus, with_focus, margin);
        var perimeter = 2 * (power.BoundingRectangle.Width + power.BoundingRectangle.Height);
        Assert.True(changed > perimeter / 2, $"Expected a focus ring around Power: {changed} pixels changed, perimeter {perimeter}");
    }
}
