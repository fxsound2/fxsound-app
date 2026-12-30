using FlaUI.Core.AutomationElements;
using FlaUI.Core.Definitions;
using FlaUI.Core.WindowsAPI;
using Xunit;

namespace FxSound.UITests;

/// <summary>
/// Issue #17, item 1: the title bar buttons (Menu, Donate, Power, Resize, Minimize, Close) must be
/// reachable with Tab, in visual order, and have names a screen reader can read.
/// </summary>
[Collection(FxSoundCollection.Name)]
[Trait(TestArea.Name, TestArea.Main)]
public sealed class MainWindowTests : IDisposable
{
    private static readonly string[] ResizeNames = { "Switch to compact view", "Switch to full view" };

    private readonly FxSoundApp app_;

    public MainWindowTests(FxSoundApp app)
    {
        app_ = app;
        app_.CloseExtraWindows();
    }

    public void Dispose() => app_.CloseExtraWindows();

    [Theory]
    [InlineData("Menu")]
    [InlineData("Donate")]
    [InlineData("Power")]
    [InlineData("Minimize")]
    [InlineData("Close")]
    public void TitleBarButton_HasAccessibleName(string name)
    {
        var main = app_.MainWindow();

        FxSoundApp.FindButton(main, name);
    }

    [Fact]
    public void ResizeButton_NameDescribesTheAction()
    {
        var main = app_.MainWindow();

        var resize = main.FindFirstDescendant(cf => cf.ByControlType(ControlType.Button)
            .And(cf.ByName(ResizeNames[0]).Or(cf.ByName(ResizeNames[1]))));

        Assert.True(resize != null, "Resize button should be named 'Switch to compact view' or 'Switch to full view'");
    }

    [Theory]
    [InlineData("menuButton")]
    [InlineData("powerButton")]
    [InlineData("resizeButton")]
    [InlineData("donateButton")]
    [InlineData("minimizeButton")]
    [InlineData("fxClose")]
    [InlineData("flipButton")]
    [InlineData("presetUndoButton")]
    [InlineData("restoreDefaultsButton")]
    public void TitleBarButton_DoesNotExposeInternalComponentName(string internal_name)
    {
        var main = app_.MainWindow();

        Assert.Null(main.FindFirstDescendant(cf => cf.ByName(internal_name)));
    }

    [Fact]
    public void TitleBar_TabOrder_FollowsVisualOrder()
    {
        var main = app_.MainWindow();
        FxSoundApp.FindButton(main, "Menu").Focus();
        FxSoundApp.Settle();
        Assert.Equal("Menu", app_.Focused().Name);

        var visited = new List<AutomationElement> { app_.Focused() };
        for (var i = 0; i < 5; i++)
        {
            visited.Add(app_.Tab());
        }

        var names = visited.Select(e => e.Name).ToArray();
        var description = string.Join(" -> ", visited.Select(FxSoundApp.Describe));

        Assert.True(names.Length == 6
                    && names[0] == "Menu" && names[1] == "Donate" && names[2] == "Power"
                    && ResizeNames.Contains(names[3]) && names[4] == "Minimize" && names[5] == "Close",
            $"Unexpected title bar Tab order: {description}");
        Assert.All(visited, e => Assert.Equal(ControlType.Button, e.ControlType));

        // The visual order must be left to right
        var lefts = visited.Select(e => e.BoundingRectangle.Left).ToArray();
        Assert.True(lefts.SequenceEqual(lefts.OrderBy(x => x)), $"Tab order is not left to right: {description}");
    }

    [Fact]
    public void TitleBar_IsNotAKeyboardTrap()
    {
        var main = app_.MainWindow();
        FxSoundApp.FindButton(main, "Close").Focus();
        FxSoundApp.Settle();
        Assert.Equal("Close", app_.Focused().Name);

        // Tab from Close moves into the window content...
        var next = app_.Tab();
        Assert.NotEqual("Close", next.Name);
        Assert.NotEqual("Menu", next.Name);
        Assert.False(string.IsNullOrWhiteSpace(next.Name), $"First content control has no name: {FxSoundApp.Describe(next)}");

        // ...and Shift+Tab comes back to Close
        var back = app_.Tab(shift: true);
        Assert.Equal("Close", back.Name);
    }

    [Fact]
    public void PowerButton_ExposesToggleState()
    {
        var main = app_.MainWindow();
        var power = FxSoundApp.FindButton(main, "Power");

        Assert.True(power.Patterns.Toggle.IsSupported, "Power button should support the UIA Toggle pattern");
        var state = power.Patterns.Toggle.Pattern.ToggleState.Value;
        Assert.True(state == ToggleState.On || state == ToggleState.Off, $"Unexpected toggle state {state}");
    }

    [Fact]
    public void Sliders_HaveAccessibleNames()
    {
        var main = app_.MainWindow();

        // Effects and equalizer sliders must say what they control, not just "slider"
        var sliders = main.FindAllDescendants(cf => cf.ByControlType(ControlType.Slider))
            .Where(s => !s.IsOffscreen)
            .ToArray();
        Assert.NotEmpty(sliders);

        var unnamed = sliders.Where(s => string.IsNullOrWhiteSpace(s.Name)).ToArray();
        Assert.True(unnamed.Length == 0, $"{unnamed.Length} of {sliders.Length} sliders have no name");
    }

    [Fact]
    public void FlipButton_NameSaysWhatItShowsAndChangesOnFlip()
    {
        var main = app_.MainWindow();
        var flip = main.FindFirstDescendant(cf => cf.ByControlType(ControlType.Button)
            .And(cf.ByName("Show equalizer").Or(cf.ByName("Show effects"))));
        Assert.True(flip != null, "Effects/equalizer switch button should be named 'Show equalizer' or 'Show effects'");

        var before = flip!.Name;
        flip.Patterns.Invoke.Pattern.Invoke();
        FxSoundApp.Settle();
        try
        {
            var expected = before == "Show equalizer" ? "Show effects" : "Show equalizer";
            Assert.Equal(expected, flip.Name);

            // With the equalizer settings shown, the band count box is named
            if (expected == "Show effects")
            {
                Assert.NotNull(main.FindFirstDescendant(cf => cf.ByControlType(ControlType.ComboBox).And(cf.ByName("Equalizer"))));
            }
        }
        finally
        {
            // Leave the view as it was
            flip.Patterns.Invoke.Pattern.Invoke();
            FxSoundApp.Settle();
        }
    }

    [Fact]
    public void FlipButton_FollowsThePlaybackDeviceList_AndLeadsIntoItsPanel()
    {
        // The flip button sits at the panel's top right; Tab reaches it before the panel's controls, so after
        // flipping, Tab goes into the panel just shown
        var main = app_.MainWindow();
        var device_list = main.FindFirstDescendant(cf => cf.ByControlType(ControlType.ComboBox).And(cf.ByName("Playback device")));
        Assert.True(device_list != null, "Playback device list not found");
        device_list!.Focus();
        FxSoundApp.Settle();

        var flip = app_.Tab();
        Assert.True(flip.Name == "Show equalizer" || flip.Name == "Show effects", $"Expected the flip button after the playback device list, got {FxSoundApp.Describe(flip)}");

        var panel_control = app_.Tab();
        // Not the equalizer bands to the right of the panel
        Assert.True((panel_control.ControlType == ControlType.Slider || panel_control.ControlType == ControlType.ComboBox)
                    && !panel_control.Name.StartsWith("Band "),
            $"Expected the first control of the effects or equalizer panel, got {FxSoundApp.Describe(panel_control)}");
    }

    [Fact]
    public void FlipButton_SpaceKeyPressesIt()
    {
        // Windows buttons click with Space as well as Enter; JUCE buttons only handle Enter
        var main = app_.MainWindow();
        var flip = main.FindFirstDescendant(cf => cf.ByControlType(ControlType.Button)
            .And(cf.ByName("Show equalizer").Or(cf.ByName("Show effects"))));
        Assert.True(flip != null, "Effects/equalizer switch button not found");

        var before = flip!.Name;
        flip.Focus();
        FxSoundApp.Settle();
        FxSoundApp.PressKey(VirtualKeyShort.SPACE);
        try
        {
            Assert.NotEqual(before, flip.Name);
        }
        finally
        {
            if (flip.Name != before)
            {
                flip.Patterns.Invoke.Pattern.Invoke();
                FxSoundApp.Settle();
            }
        }
    }

    [SkippableTheory]
    [InlineData("Save New Preset", "Enter your preset name")]
    [InlineData("Rename Preset", "Enter new preset name")]
    public void PresetNameBox_IsFocusedWhenItsMenuIsOpenedWithTheKeyboard(string menu_item, string box_name)
    {
        var item = app_.TryOpenMainMenu(menu_item, TimeSpan.FromSeconds(3));
        Skip.If(item == null, $"'{menu_item}' is disabled (Save needs preset changes, Rename a user preset without changes)");
        if (!item!.IsEnabled)
        {
            FxSoundApp.PressKey(VirtualKeyShort.ESCAPE);
            Skip.If(true, $"'{menu_item}' is disabled");
        }

        // Arrow down to the item, then Right opens its submenu with the name box
        for (var i = 0; i < 20 && app_.Focused().Name != menu_item; i++)
        {
            FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        }
        Assert.Equal(menu_item, app_.Focused().Name);

        FxSoundApp.PressKey(VirtualKeyShort.RIGHT);
        var focused = app_.Focused();
        Assert.True(focused.ControlType == ControlType.Edit && focused.Name == box_name,
            $"Expected focus on the '{box_name}' box, got {FxSoundApp.Describe(focused)}");

        // Escape in the box closes the menu without saving
        FxSoundApp.PressKey(VirtualKeyShort.ESCAPE);
    }

    [Fact]
    public void EqualizerBandSliders_NameTheirFrequency()
    {
        var main = app_.MainWindow();

        var bands = main.FindAllDescendants(cf => cf.ByControlType(ControlType.Slider))
            .Where(s => s.Name.StartsWith("Band ") && s.Name.Contains(" gain"))
            .ToArray();
        Assert.NotEmpty(bands);
        Assert.All(bands, b => Assert.Matches(new System.Text.RegularExpressions.Regex(@"^Band \d+ gain, [\d.]+ k?Hz$"), b.Name));
    }

    [Fact]
    public void MainWindow_HasName()
    {
        var main = app_.MainWindow();

        Assert.Equal("FxSound", main.Name);
    }
}
