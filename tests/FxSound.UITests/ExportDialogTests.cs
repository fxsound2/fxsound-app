using System.Collections.Concurrent;
using System.Text.RegularExpressions;
using FlaUI.Core.AutomationElements;
using FlaUI.Core.Definitions;
using FlaUI.Core.Tools;
using FlaUI.Core.WindowsAPI;
using Xunit;

namespace FxSound.UITests;

/// <summary>
/// Export Presets dialog: a screen reader must read the instruction label and the preset names
/// while the user moves through the list with the arrow keys.
/// </summary>
[Collection(FxSoundCollection.Name)]
[Trait(TestArea.Name, TestArea.Export)]
public sealed class ExportDialogTests : IDisposable
{
    private const string ExportWindowName = "Export Presets";
    private const string PresetListName = "Select the presets to export...";

    private readonly FxSoundApp app_;

    public ExportDialogTests(FxSoundApp app)
    {
        app_ = app;
        app_.CloseExtraWindows();
    }

    public void Dispose() => app_.CloseExtraWindows();

    private Window OpenExportDialog()
    {
        var item = app_.OpenMainMenu("Export Presets");
        if (!item.IsEnabled)
        {
            FxSoundApp.PressKey(VirtualKeyShort.ESCAPE);
            Skip.If(true, "'Export Presets' is disabled");
        }
        item.Patterns.Invoke.Pattern.Invoke();

        var dialog = app_.WaitForWindow(ExportWindowName);
        FxSoundApp.Settle();
        return dialog;
    }

    private static AutomationElement FindPresetList(Window dialog)
    {
        var list = dialog.FindFirstDescendant(cf => cf.ByControlType(ControlType.List).And(cf.ByName(PresetListName)));
        Assert.True(list != null, $"Preset list named '{PresetListName}' not found");
        return list!;
    }

    [SkippableFact]
    public void ExportDialog_InitialFocus_IsOnPresetList()
    {
        var dialog = OpenExportDialog();
        var list = FindPresetList(dialog);

        var focused = app_.Focused();
        var on_list = focused.Equals(list) || focused.Parent?.Equals(list) == true;
        Assert.True(on_list, $"Expected focus on the preset list, got {FxSoundApp.Describe(focused)}");
    }

    [SkippableFact]
    public void ExportDialog_PresetItems_AreNamedAfterThePresets()
    {
        var dialog = OpenExportDialog();
        var items = Retry.WhileEmpty(() => FindPresetList(dialog).FindAllChildren(cf => cf.ByControlType(ControlType.ListItem)),
            TimeSpan.FromSeconds(5), TimeSpan.FromMilliseconds(200)).Result ?? Array.Empty<AutomationElement>();
        Assert.NotEmpty(items);

        Assert.All(items, item =>
        {
            Assert.False(string.IsNullOrWhiteSpace(item.Name), "A preset list item has no name");
            Assert.DoesNotMatch(new Regex(@"^Row \d+$"), item.Name);
        });
    }

    [SkippableFact]
    public void ExportDialog_IsAChecklist_ArrowsMoveSpaceSelects()
    {
        var dialog = OpenExportDialog();
        var list = FindPresetList(dialog);
        var count = list.FindAllChildren(cf => cf.ByControlType(ControlType.ListItem)).Length;
        Skip.If(count < 3, "Fewer than three presets");

        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        FxSoundApp.PressKey(VirtualKeyShort.SPACE);
        var first = app_.Focused();
        Assert.True(first.ControlType == ControlType.ListItem, $"Expected focus on a preset, got {FxSoundApp.Describe(first)}");
        var first_name = first.Name;

        // Moving on keeps the ticked preset selected, and does not select the next one
        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        var second = app_.Focused();
        Assert.NotEqual(first_name, second.Name);
        Assert.False(second.Patterns.SelectionItem.Pattern.IsSelected.Value, $"'{second.Name}' was selected by moving to it");

        FxSoundApp.PressKey(VirtualKeyShort.SPACE);
        var selected = list.FindAllChildren(cf => cf.ByControlType(ControlType.ListItem))
            .Where(i => i.Patterns.SelectionItem.Pattern.IsSelected.Value)
            .Select(i => i.Name)
            .ToArray();
        Assert.Contains(first_name, selected);
        Assert.Contains(second.Name, selected);
        Assert.Equal(2, selected.Length);

        // Space again unticks
        FxSoundApp.PressKey(VirtualKeyShort.SPACE);
        Assert.False(app_.Focused().Patterns.SelectionItem.Pattern.IsSelected.Value, "Space did not untick the preset");

        // The Export button is enabled while a preset is ticked
        var export = dialog.FindFirstDescendant(cf => cf.ByControlType(ControlType.Button).And(cf.ByName("Export")));
        Assert.True(export != null && export.IsEnabled, "Export should be enabled with a preset ticked");
    }

    [SkippableFact]
    public void ExportDialog_ClickingTheFocusedPreset_AnnouncesItsState()
    {
        var dialog = OpenExportDialog();
        var list = FindPresetList(dialog);

        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        var preset = app_.Focused();
        Assert.True(preset.ControlType == ControlType.ListItem, $"Expected focus on a preset, got {FxSoundApp.Describe(preset)}");

        var notifications = new ConcurrentQueue<string>();
        using var handler = app_.Automation.GetDesktop().RegisterNotificationEvent(TreeScope.Subtree, (_, _, _, text, _) => notifications.Enqueue(text));

        // Clicking the preset under the cursor does not move the focus, so its new state is announced
        preset.Click();
        FxSoundApp.Settle();
        Assert.True(preset.Patterns.SelectionItem.Pattern.IsSelected.Value, "Clicking did not tick the preset");
        Assert.True(Retry.WhileFalse(() => notifications.Contains("Selected"), TimeSpan.FromSeconds(3), TimeSpan.FromMilliseconds(100)).Result,
            $"Expected 'Selected', got [{string.Join(", ", notifications)}]");

        preset.Click();
        FxSoundApp.Settle();
        Assert.False(preset.Patterns.SelectionItem.Pattern.IsSelected.Value, "Clicking again did not untick the preset");
        Assert.True(Retry.WhileFalse(() => notifications.Contains("Not selected"), TimeSpan.FromSeconds(3), TimeSpan.FromMilliseconds(100)).Result,
            $"Expected 'Not selected', got [{string.Join(", ", notifications)}]");
    }

    [SkippableFact]
    public void ExportDialog_OverwriteQuestion_KeepsTheFocus()
    {
        var dialog = OpenExportDialog();
        FindPresetList(dialog);

        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        var preset = app_.Focused().Name;
        var export_folder = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "FxSound", "Presets", "Export");
        Skip.IfNot(File.Exists(Path.Combine(export_folder, preset + ".fac")), $"'{preset}' has not been exported before, so there is no overwrite question");
        FxSoundApp.PressKey(VirtualKeyShort.SPACE);

        var focus = new ConcurrentQueue<string>();
        using var handler = app_.Automation.RegisterFocusChangedEvent(e =>
        {
            try { focus.Enqueue(e.Parent?.Name ?? ""); } catch { focus.Enqueue(""); }
        });

        var export = FxSoundApp.FindButton(dialog, "Export");
        export.Focus();
        FxSoundApp.Settle();
        FxSoundApp.PressKey(VirtualKeyShort.SPACE);
        Thread.Sleep(1000);

        var question = app_.Focused();
        try
        {
            Assert.True(question.ControlType == ControlType.Button && question.Name == "Yes",
                $"Expected focus on 'Yes' in the overwrite question, got {FxSoundApp.Describe(question)}");

            // Once the question has the focus, the Export dialog must not take it back: Narrator stops
            // reading the question when the focus moves
            var events = focus.ToArray();
            var first_in_question = Array.FindIndex(events, p => p.Contains("already exists"));
            Assert.True(first_in_question >= 0, $"The question never had the focus. Focus went to: {string.Join(" -> ", events)}");
            Assert.DoesNotContain(events.Skip(first_in_question), p => p.StartsWith("Select the presets") || p == ExportWindowName);
        }
        finally
        {
            // No: don't overwrite, which closes the dialog without opening the export folder
            FxSoundApp.PressKey(VirtualKeyShort.ESCAPE);
        }
    }

    [SkippableFact]
    public void ExportDialog_ArrowKey_MovesScreenReaderFocusToThePreset()
    {
        var dialog = OpenExportDialog();
        FindPresetList(dialog);

        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        FxSoundApp.PressKey(VirtualKeyShort.DOWN);

        var focused = app_.Focused();
        Assert.True(focused.ControlType == ControlType.ListItem, $"Expected focus on a preset item, got {FxSoundApp.Describe(focused)}");
        Assert.DoesNotMatch(new Regex(@"^Row \d+$"), focused.Name);
    }
}
