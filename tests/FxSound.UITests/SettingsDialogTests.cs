using System.Collections.Concurrent;
using FlaUI.Core.AutomationElements;
using FlaUI.Core.Definitions;
using FlaUI.Core.WindowsAPI;
using Xunit;

namespace FxSound.UITests;

/// <summary>
/// Issue #17, item 3: the controls inside the Settings panes (language, check boxes, hotkeys) must be
/// reachable with Tab and named for screen readers.
/// </summary>
[Collection(FxSoundCollection.Name)]
[Trait(TestArea.Name, TestArea.Settings)]
public sealed class SettingsDialogTests : IDisposable
{
    private const string SettingsWindowName = "Settings";
    private static readonly string[] Categories = { "Audio", "General", "Help" };
    private static readonly string[] HotkeyNames =
    {
        "Turn FxSound On/Off", "Open/Close FxSound", "Use Next Preset", "Use Previous Preset", "Change Playback Device",
    };

    private readonly FxSoundApp app_;

    public SettingsDialogTests(FxSoundApp app)
    {
        app_ = app;
        app_.CloseExtraWindows();
    }

    public void Dispose() => app_.CloseExtraWindows();

    private Window OpenSettings()
    {
        app_.InvokeMainMenuItem("Settings");
        var settings = app_.WaitForWindow(SettingsWindowName);
        FxSoundApp.Settle();
        return settings;
    }

    [Fact]
    public void Settings_InitialFocus_IsOnFirstCategory()
    {
        OpenSettings();

        var focused = app_.Focused();
        Assert.True(focused.Name == "Audio", $"Expected initial focus on 'Audio', got {FxSoundApp.Describe(focused)}");
    }

    [Fact]
    public void Settings_Categories_AreNamedRadioButtons()
    {
        var settings = OpenSettings();

        foreach (var category in Categories)
        {
            var button = settings.FindFirstDescendant(cf => cf.ByName(category).And(cf.ByControlType(ControlType.RadioButton)));
            Assert.True(button != null, $"Category '{category}' should be a radio button");
        }
    }

    [Fact]
    public void Settings_ArrowKeys_MoveBetweenCategories()
    {
        OpenSettings();
        Assert.Equal("Audio", app_.Focused().Name);

        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        Assert.Equal("General", app_.Focused().Name);

        FxSoundApp.PressKey(VirtualKeyShort.UP);
        Assert.Equal("Audio", app_.Focused().Name);
    }

    [Fact]
    public void GeneralPane_ControlsAreReachableWithTab()
    {
        var settings = OpenSettings();
        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        Assert.Equal("General", app_.Focused().Name);

        var visited = TabThrough(settings, max_steps: 120);
        var description = string.Join(" -> ", visited);

        AssertVisited(visited, "Language", ControlType.ComboBox, description);
        AssertVisited(visited, "Hide help tips for audio controls", ControlType.CheckBox, description);
        AssertVisited(visited, "Hide notifications", ControlType.CheckBox, description);

        // Disabled controls are skipped by Tab; "Disable keyboard shortcuts" is disabled on systems
        // that cannot support hotkeys, and the hotkey fields when hotkeys are turned off.
        var disable_hotkeys = settings.FindFirstDescendant(cf => cf.ByName("Disable keyboard shortcuts"));
        Assert.True(disable_hotkeys != null, "'Disable keyboard shortcuts' check box not found");
        if (disable_hotkeys!.IsEnabled)
        {
            AssertVisited(visited, "Disable keyboard shortcuts", ControlType.CheckBox, description);
        }

        foreach (var name in HotkeyNames)
        {
            var field = settings.FindFirstDescendant(cf => cf.ByName(name).And(cf.ByControlType(ControlType.Edit)));
            Assert.True(field != null, $"Hotkey field '{name}' not found");
            if (field!.IsEnabled)
            {
                AssertVisited(visited, name, ControlType.Edit, description);
            }
        }
    }

    [Fact]
    public void GeneralPane_HotkeyFields_ExposeNameAndKeyCombination()
    {
        var settings = OpenSettings();
        FxSoundApp.PressKey(VirtualKeyShort.DOWN);

        foreach (var name in HotkeyNames)
        {
            var field = settings.FindFirstDescendant(cf => cf.ByName(name).And(cf.ByControlType(ControlType.Edit)));
            Assert.True(field != null, $"Hotkey field '{name}' not found");
            Assert.True(field!.Patterns.Value.IsSupported, $"Hotkey field '{name}' should support the Value pattern");

            var value = field.Patterns.Value.Pattern.Value.Value;
            Assert.False(string.IsNullOrWhiteSpace(value), $"Hotkey field '{name}' has no value");
            Assert.True(field.Patterns.Value.Pattern.IsReadOnly.Value, $"Hotkey field '{name}' value should be read-only");
        }
    }

    [Fact]
    public void AudioPane_ControlsAreReachableWithTab()
    {
        var settings = OpenSettings();
        Assert.Equal("Audio", app_.Focused().Name);

        var visited = TabThrough(settings, max_steps: 120);
        var description = string.Join(" -> ", visited);

        AssertVisited(visited, "Prioritize new output devices", ControlType.CheckBox, description);
    }

    [Fact]
    public void AudioPane_OutputDeviceRows_TabLeftToRight()
    {
        var settings = OpenSettings();
        Assert.Equal("Audio", app_.Focused().Name);

        var visited = TabThrough(settings, max_steps: 120);
        var description = string.Join(" -> ", visited);

        // Within each device row (the controls' parent list item) Tab must go left to right:
        // Move up, Move down, preset, Remove. Compare names, as the list scrolls while tabbing.
        static int Rank(string name) => name switch
        {
            "Move up" => 0,
            "Move down" => 1,
            "Remove" => 3,
            _ when name.StartsWith("Preset for ") => 2,
            _ => -1,
        };
        var row_controls = visited.Where(e => Rank(e.Name) >= 0).ToList();
        Assert.True(row_controls.Count > 0, $"No output device row controls reached with Tab. Tab order: {description}");

        foreach (var row in row_controls.GroupBy(e => e.ParentName))
        {
            var ranks = row.Select(e => Rank(e.Name)).ToArray();
            Assert.True(ranks.SequenceEqual(ranks.OrderBy(x => x)) && ranks.Distinct().Count() == ranks.Length,
                $"Controls of row '{row.Key}' are not in left to right order. Tab order: {description}");
        }
    }

    [Fact]
    public void HelpPane_VersionIsReachableWithTab()
    {
        var settings = OpenSettings();
        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        Assert.Equal("Help", app_.Focused().Name);

        var visited = TabThrough(settings, max_steps: 30);
        var description = string.Join(" -> ", visited);

        Assert.True(visited.Any(e => e.Name.StartsWith("Version v")), $"Tab did not reach the version text. Tab order: {description}");
    }

    [Theory]
    [InlineData("Help center", "Support")]
    [InlineData("Automatic updates", "Maintenance")]
    public void HelpPane_ControlsAreInGroupsNamedAfterTheirHeading(string control, string heading)
    {
        // Narrator announces the group name ("Support, group") when focus moves into it
        var settings = OpenSettings();
        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        Assert.Equal("Help", app_.Focused().Name);

        var element = settings.FindFirstDescendant(cf => cf.ByName(control));
        Assert.True(element != null, $"'{control}' not found");
        var parent = element!.Parent;
        Assert.True(parent != null && parent.ControlType == ControlType.Group && parent.Name == heading,
            $"'{control}' should be in a group named '{heading}', is in {FxSoundApp.Describe(parent)}");
    }

    [SkippableFact]
    public void AudioPane_DeviceRowOutsideTheView_ScrollsIntoViewForScreenReaders()
    {
        // Every device row is exposed to screen readers, including rows scrolled out of view, as in
        // native Windows lists. A screen reader moving to such a row uses the UIA ScrollItem pattern
        // to bring it into view.
        var settings = OpenSettings();
        var list = settings.FindFirstDescendant(cf => cf.ByControlType(ControlType.List).And(cf.ByName("Output Device Preference")));
        Assert.True(list != null, "Output device list not found");

        var rows = list!.FindAllChildren(cf => cf.ByControlType(ControlType.ListItem));
        Assert.NotEmpty(rows);
        var view = list.BoundingRectangle;
        var hidden = rows.FirstOrDefault(r => r.BoundingRectangle.Bottom > view.Bottom || r.BoundingRectangle.Top < view.Top);
        Skip.If(hidden == null, "All output devices fit in the list; nothing to scroll");

        var name = hidden!.Name;
        Assert.True(hidden.Patterns.ScrollItem.IsSupported, $"Row '{name}' should support the ScrollItem pattern");
        hidden.Patterns.ScrollItem.Pattern.ScrollIntoView();
        FxSoundApp.Settle();

        var row = list.FindFirstChild(cf => cf.ByControlType(ControlType.ListItem).And(cf.ByName(name)));
        Assert.True(row != null, $"Row '{name}' disappeared after scrolling");
        var rect = row!.BoundingRectangle;
        Assert.True(rect.Top >= view.Top && rect.Bottom <= view.Bottom,
            $"Row '{name}' at {rect} is still outside the list view {view}");
    }

    [SkippableFact]
    public void AudioPane_SpaceOnMoveDown_MovesTheDeviceAndAnnouncesItsPosition()
    {
        var settings = OpenSettings();
        var list = settings.FindFirstDescendant(cf => cf.ByControlType(ControlType.List).And(cf.ByName("Output Device Preference")));
        Assert.True(list != null, "Output device list not found");
        var rows = list!.FindAllChildren(cf => cf.ByControlType(ControlType.ListItem));
        Skip.If(rows.Length < 2, "Fewer than two output devices");

        var first_row_name = rows[0].Name;
        var move_down = rows[0].FindFirstDescendant(cf => cf.ByControlType(ControlType.Button).And(cf.ByName("Move down")));
        Assert.True(move_down != null, "'Move down' not found in the first device row");

        // Announcements are UI Automation notifications, which the screen reader speaks in its own voice
        var notifications = new ConcurrentQueue<string>();
        using var handler = app_.Automation.GetDesktop().RegisterNotificationEvent(TreeScope.Subtree, (_, _, _, text, _) => notifications.Enqueue(text));

        move_down!.Focus();
        FxSoundApp.Settle();
        FxSoundApp.PressKey(VirtualKeyShort.SPACE);
        try
        {
            rows = list.FindAllChildren(cf => cf.ByControlType(ControlType.ListItem));
            Assert.Equal(first_row_name, rows[1].Name);

            // The focus follows the device to its new row
            var focused = app_.Focused();
            Assert.True(focused.ControlType == ControlType.Button && focused.Name is "Move down" or "Move up",
                $"Expected focus on a move button, got {FxSoundApp.Describe(focused)}");
            var row = focused.Parent;
            while (row != null && row.ControlType != ControlType.ListItem)
            {
                row = row.Parent;
            }
            Assert.Equal(first_row_name, row?.Name);

            var expected = $"position 2 of {rows.Length}";
            var announced = FlaUI.Core.Tools.Retry.WhileFalse(() => notifications.Contains(expected),
                TimeSpan.FromSeconds(3), TimeSpan.FromMilliseconds(100)).Result;
            Assert.True(announced, $"Expected the announcement '{expected}', got [{string.Join(", ", notifications)}]");
        }
        finally
        {
            // Put the device back
            rows = list.FindAllChildren(cf => cf.ByControlType(ControlType.ListItem));
            if (rows.Length > 1 && rows[1].Name == first_row_name)
            {
                rows[1].FindFirstDescendant(cf => cf.ByControlType(ControlType.Button).And(cf.ByName("Move up")))?
                    .Patterns.Invoke.Pattern.Invoke();
                FxSoundApp.Settle();
            }
        }
    }

    [Fact]
    public void AudioPane_DeviceRows_HaveNoUnnamedElements()
    {
        // Narrator reads a device row as a table cell ("row 2 of 5") followed by the cell's content. An
        // unnamed element in the row left that content empty, so the device name was not heard.
        var settings = OpenSettings();
        var list = settings.FindFirstDescendant(cf => cf.ByControlType(ControlType.List).And(cf.ByName("Output Device Preference")));
        Assert.True(list != null, "Output device list not found");

        var rows = list!.FindAllChildren(cf => cf.ByControlType(ControlType.ListItem));
        Assert.NotEmpty(rows);
        Assert.All(rows, row =>
        {
            var unnamed = row.FindAllChildren().Where(c => string.IsNullOrWhiteSpace(c.Name)).ToArray();
            Assert.True(unnamed.Length == 0,
                $"Row '{row.Name}' has unnamed elements: {string.Join(", ", unnamed.Select(FxSoundApp.Describe))}");
        });
    }

    [Fact]
    public void Settings_EscapeClosesDialog()
    {
        OpenSettings();

        FxSoundApp.PressKey(VirtualKeyShort.ESCAPE);

        Assert.Null(app_.FindTopLevelWindow(SettingsWindowName));
    }

    [Fact]
    public void AudioPane_OutputDeviceList_IsASingleTabStopWithNamedControls()
    {
        var settings = OpenSettings();

        var visited = TabThrough(settings, max_steps: 120);
        var description = string.Join(" -> ", visited);

        Assert.All(visited, e => Assert.False(string.IsNullOrWhiteSpace(e.Name), $"Unnamed Tab stop. Tab order: {description}"));
        Assert.True(visited.Count(e => e.Type == ControlType.List) == 1,
            $"The output device list should be a single Tab stop. Tab order: {description}");
        Assert.DoesNotContain(visited, e => e.Name == "Preset for ");
    }

    [Fact]
    public void AudioPane_ShiftTab_MovesBackIntoTheDeviceList()
    {
        var settings = OpenSettings();
        var toggle = settings.FindFirstDescendant(cf => cf.ByName("Prioritize new output devices").And(cf.ByControlType(ControlType.CheckBox)));
        Assert.True(toggle != null, "'Prioritize new output devices' not found");
        toggle!.Focus();
        FxSoundApp.Settle();
        Assert.Equal("Prioritize new output devices", app_.Focused().Name);

        var back = app_.Tab(shift: true);
        Assert.True(back.Name.StartsWith("Preset for ") || back.Name == "Remove",
            $"Shift+Tab should move to the last device row control, got {FxSoundApp.Describe(back)}");
    }

    /// <summary>A Tab stop, recorded when it had focus: the list rows' controls are recreated as the list scrolls.</summary>
    private sealed record Stop(string Name, ControlType Type, string ParentName)
    {
        public override string ToString() => $"{Name} ({Type})";
    }

    /// <summary>
    /// Presses Tab until focus cycles back to the element that had focus at the start (one full
    /// round of the window's Tab order) and returns the Tab stops visited, in order.
    /// </summary>
    private List<Stop> TabThrough(Window window, int max_steps)
    {
        var start = app_.Focused();
        var visited = new List<Stop>();
        for (var i = 0; i < max_steps; i++)
        {
            var focused = app_.Tab();
            if (focused.Equals(start))
            {
                break;
            }
            string parent;
            try { parent = focused.Parent?.Name ?? ""; } catch (Exception) { parent = ""; }
            visited.Add(new Stop(focused.Name, focused.ControlType, parent));
        }
        return visited;
    }

    private static void AssertVisited(List<Stop> visited, string name, ControlType type, string description)
    {
        Assert.True(visited.Any(e => e.Name == name && e.Type == type),
            $"Tab did not reach '{name}' ({type}). Tab order: {description}");
    }
}
