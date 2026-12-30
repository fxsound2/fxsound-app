using System.Text.RegularExpressions;
using FlaUI.Core.AutomationElements;
using FlaUI.Core.Definitions;
using FlaUI.Core.Input;
using FlaUI.Core.Tools;
using FlaUI.Core.WindowsAPI;
using Xunit;

namespace FxSound.UITests;

/// <summary>
/// Issue #17, item 2: in the Import Presets dialog a screen reader must be able to read the names of
/// the folders in the list. The dialog opens on the user's Documents folder.
/// </summary>
[Collection(FxSoundCollection.Name)]
[Trait(TestArea.Name, TestArea.Import)]
public sealed class ImportDialogTests : IDisposable
{
    private const string ImportWindowName = "Import Presets";
    private const string FolderListName = "Select the folder which contains the presets...";

    private readonly FxSoundApp app_;

    public ImportDialogTests(FxSoundApp app)
    {
        app_ = app;
        app_.CloseExtraWindows();
    }

    public void Dispose() => app_.CloseExtraWindows();

    private Window OpenImportDialog()
    {
        // Import is disabled while FxSound is off or the current preset has unsaved changes
        var item = app_.OpenMainMenu("Import Presets");
        if (!item.IsEnabled)
        {
            FxSoundApp.PressKey(VirtualKeyShort.ESCAPE);
            Skip.If(true, "'Import Presets' is disabled (FxSound is off or the preset is modified)");
        }
        item.Patterns.Invoke.Pattern.Invoke();

        var dialog = app_.WaitForWindow(ImportWindowName);
        FxSoundApp.Settle();
        return dialog;
    }

    // Named "Folder" while it is empty, or "Folder, <name>" once a folder is selected or typed
    private static AutomationElement? FindFolderBox(Window dialog) =>
        dialog.FindAllDescendants(cf => cf.ByControlType(ControlType.Edit))
              .FirstOrDefault(e => e.Name == "Folder" || e.Name.StartsWith("Folder, "));

    private static AutomationElement FindFolderList(Window dialog)
    {
        // The list is named after the dialog's instruction, so a screen reader reads it on entry
        var list = dialog.FindFirstDescendant(cf => cf.ByControlType(ControlType.List).And(cf.ByName(FolderListName)));
        Assert.True(list != null, $"Folder list named '{FolderListName}' not found");
        return list!;
    }

    private static AutomationElement[] WaitForListItems(AutomationElement list)
    {
        // JUCE scans the folder on a background thread
        return Retry.WhileEmpty(() => list.FindAllChildren(cf => cf.ByControlType(ControlType.ListItem)),
            TimeSpan.FromSeconds(10), TimeSpan.FromMilliseconds(200)).Result ?? Array.Empty<AutomationElement>();
    }

    [SkippableFact]
    public void ImportDialog_HasName()
    {
        var dialog = OpenImportDialog();

        Assert.Equal(ImportWindowName, dialog.Name);
    }

    [SkippableFact]
    public void ImportDialog_InitialFocus_IsOnFolderList()
    {
        var dialog = OpenImportDialog();
        var list = FindFolderList(dialog);

        var focused = app_.Focused();
        var on_list = focused.Equals(list) || focused.Parent?.Equals(list) == true;
        Assert.True(on_list, $"Expected focus on the folder list, got {FxSoundApp.Describe(focused)}");
    }

    [SkippableFact]
    public void ImportDialog_FolderItems_AreNamedAfterTheFolders()
    {
        var documents = Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);
        var entries = Directory.EnumerateDirectories(documents)
            .Select(Path.GetFileName)
            .ToHashSet(StringComparer.OrdinalIgnoreCase);
        Skip.If(entries.Count == 0, "The Documents folder has no sub-folders");

        var dialog = OpenImportDialog();
        var items = WaitForListItems(FindFolderList(dialog));
        Assert.NotEmpty(items);

        var names = items.Select(i => i.Name).ToArray();
        Assert.All(names, name =>
        {
            Assert.False(string.IsNullOrWhiteSpace(name), "A folder list item has no name");
            Assert.DoesNotMatch(new Regex(@"^Row \d+$"), name);
        });
        Assert.True(names.Any(entries.Contains),
            $"None of the list item names match an entry in '{documents}': {string.Join(", ", names)}");
    }

    private static AutomationElement[] SelectedItems(AutomationElement list) =>
        list.FindAllChildren(cf => cf.ByControlType(ControlType.ListItem))
            .Where(i => i.Patterns.SelectionItem.IsSupported && i.Patterns.SelectionItem.Pattern.IsSelected.Value)
            .ToArray();

    [SkippableFact]
    public void ImportDialog_Open_PutsScreenReaderFocusOnAFolder_WithoutSelectingIt()
    {
        var dialog = OpenImportDialog();
        var list = FindFolderList(dialog);
        Skip.If(WaitForListItems(list).Length == 0, "The Documents folder has no entries");
        FxSoundApp.Settle();

        // Selecting a folder would put its name in the folder box, and Import would search that subfolder
        // instead of the folder shown
        Assert.Empty(SelectedItems(list));
        var box = FindFolderBox(dialog);
        Assert.True(box != null, "Folder box not found");
        Assert.Equal("Folder", box!.Name);

        // Narrator still reads a folder on entry
        var focused = app_.Focused();
        Assert.True(focused.ControlType == ControlType.ListItem, $"Expected focus on a folder item, got {FxSoundApp.Describe(focused)}");
        Assert.DoesNotMatch(new Regex(@"^Row \d+$"), focused.Name);
    }

    [SkippableFact]
    public void ImportDialog_TabThroughList_KeepsTheTypedFolder()
    {
        var dialog = OpenImportDialog();
        var list = FindFolderList(dialog);
        Skip.If(WaitForListItems(list).Length == 0, "The Documents folder has no entries");

        var box = FindFolderBox(dialog);
        Assert.True(box != null, "Folder box not found");
        box!.Focus();
        FxSoundApp.Settle();
        var typed = Path.GetTempPath().TrimEnd('\\');
        Keyboard.TypeSimultaneously(VirtualKeyShort.CONTROL, VirtualKeyShort.KEY_A);
        Keyboard.Type(typed);
        FxSoundApp.Settle();

        // Shift+Tab from the folder box goes back to the list; that must not select a folder over the typed one
        var focused = app_.Tab(shift: true);
        Assert.True(focused.Equals(list) || focused.Parent?.Equals(list) == true, $"Expected Shift+Tab to reach the folder list, got {FxSoundApp.Describe(focused)}");

        Assert.Empty(SelectedItems(list));
        Assert.Equal($"Folder, {typed}", FindFolderBox(dialog)!.Name);
    }

    [SkippableFact]
    public void ImportDialog_ArrowKey_SelectsANamedFolder()
    {
        var dialog = OpenImportDialog();
        var list = FindFolderList(dialog);
        Skip.If(WaitForListItems(list).Length == 0, "The Documents folder has no entries");

        FxSoundApp.PressKey(VirtualKeyShort.DOWN);

        // JUCE reports selection on the list items (SelectionItem pattern); the list container's
        // Selection property stays empty, so check the items.
        var selected = list.FindAllChildren(cf => cf.ByControlType(ControlType.ListItem))
            .Where(i => i.Patterns.SelectionItem.IsSupported && i.Patterns.SelectionItem.Pattern.IsSelected.Value)
            .ToArray();
        Assert.True(selected.Length == 1, $"Expected one selected folder after pressing Down, found {selected.Length}");
        Assert.False(string.IsNullOrWhiteSpace(selected[0].Name), "The selected folder has no name");
        Assert.DoesNotMatch(new Regex(@"^Row \d+$"), selected[0].Name);
    }

    [SkippableFact]
    public void ImportDialog_ArrowKey_MovesScreenReaderFocusToTheFolder()
    {
        var dialog = OpenImportDialog();
        var list = FindFolderList(dialog);
        Skip.If(WaitForListItems(list).Length < 2, "The Documents folder has fewer than two entries");

        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        FxSoundApp.PressKey(VirtualKeyShort.DOWN);

        // Narrator reads the element with UIA focus: it must be the selected folder, not the list
        var focused = app_.Focused();
        Assert.True(focused.ControlType == ControlType.ListItem, $"Expected focus on a folder item, got {FxSoundApp.Describe(focused)}");
        Assert.True(focused.Patterns.SelectionItem.Pattern.IsSelected.Value, $"The focused folder is not the selected one: {FxSoundApp.Describe(focused)}");
        Assert.DoesNotMatch(new Regex(@"^Row \d+$"), focused.Name);
    }

    [SkippableTheory]
    [InlineData("Current folder", "ComboBox")]
    [InlineData("Go to parent folder", "Button")]
    [InlineData("Import", "Button")]
    public void ImportDialog_Controls_AreNamed(string name, string control_type)
    {
        var dialog = OpenImportDialog();
        var type = Enum.Parse<ControlType>(control_type);

        var element = dialog.FindFirstDescendant(cf => cf.ByName(name).And(cf.ByControlType(type)));

        Assert.True(element != null, $"{control_type} named '{name}' not found");
    }

    [SkippableFact]
    public void ImportDialog_FolderBox_NameIncludesTheSelectedFolder()
    {
        var dialog = OpenImportDialog();
        var list = FindFolderList(dialog);
        Skip.If(WaitForListItems(list).Length == 0, "The Documents folder has no entries");

        FxSoundApp.PressKey(VirtualKeyShort.DOWN);
        var selected = app_.Focused().Name;

        // Narrator reads an edit box's name and Value pattern; JUCE gives the box no Value pattern,
        // so the folder name has to be part of the name
        var box = app_.Tab();
        Assert.True(box.ControlType == ControlType.Edit, $"Expected Tab to reach the folder box, got {FxSoundApp.Describe(box)}");
        Assert.Equal($"Folder, {selected}", box.Name);
    }

    [SkippableFact]
    public void ImportDialog_EscapeInFolderBox_ClosesDialog()
    {
        var dialog = OpenImportDialog();
        var box = FindFolderBox(dialog);
        Assert.True(box != null, "Folder box not found");
        box!.Focus();
        FxSoundApp.Settle();

        FxSoundApp.PressKey(VirtualKeyShort.ESCAPE);

        var closed = Retry.WhileNotNull(() => app_.FindTopLevelWindow(ImportWindowName), TimeSpan.FromSeconds(3), TimeSpan.FromMilliseconds(100)).Success;
        Assert.True(closed, "Escape in the folder box did not close the dialog");
    }

    [SkippableFact]
    public void ConfirmationMessage_IsNamedAfterItsMessage_AndEscapeClosesIt()
    {
        // Import with no folder selected uses the Documents folder; with no preset files there it
        // shows an OK message instead of importing anything
        var documents = Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);
        Skip.If(Directory.EnumerateFiles(documents, "*.fac").Any(), "Documents contains preset files: Import would import them");

        var dialog = OpenImportDialog();
        var import = dialog.FindFirstDescendant(cf => cf.ByControlType(ControlType.Button).And(cf.ByName("Import")));
        Assert.True(import != null, "Import button not found");
        import!.Patterns.Invoke.Pattern.Invoke();

        const string message = "Preset files not found in the selected folder.";
        var window = app_.WaitForWindow(message);
        FxSoundApp.Settle();

        var focused = app_.Focused();
        Assert.True(focused.Name == "OK" && focused.ControlType == ControlType.Button, $"Expected focus on OK, got {FxSoundApp.Describe(focused)}");

        FxSoundApp.PressKey(VirtualKeyShort.ESCAPE);
        var closed = Retry.WhileNotNull(() => app_.FindTopLevelWindow(message), TimeSpan.FromSeconds(3), TimeSpan.FromMilliseconds(100)).Success;
        Assert.True(closed, "Escape did not close the message");
    }

    [SkippableFact]
    public void ImportResult_ListsAreNamedAndTheirPresetsAreRead()
    {
        // Import only exported presets that FxSound has now. They are skipped as duplicates, so the
        // import changes nothing (an exported preset deleted since would really be imported).
        var export_folder = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "FxSound", "Presets", "Export");
        var current = CurrentPresetNames();
        var exported = Directory.Exists(export_folder) ? Directory.GetFiles(export_folder, "*.fac") : Array.Empty<string>();
        var files = exported.Where(f => current.Contains(Path.GetFileNameWithoutExtension(f))).ToArray();
        Skip.If(files.Length == 0, "No exported presets that FxSound still has");

        var import_folder = Directory.CreateTempSubdirectory("FxSoundImportTest").FullName;
        try
        {
            foreach (var file in files)
            {
                File.Copy(file, Path.Combine(import_folder, Path.GetFileName(file)));
            }
            CheckImportResult(import_folder, files);
        }
        finally
        {
            Directory.Delete(import_folder, true);
        }
    }

    /// <summary>The names of all presets, built-in and user, from the running FxSound's --status output.</summary>
    private HashSet<string> CurrentPresetNames()
    {
        using var status = app_.ReadStatus();
        var presets = status.RootElement.GetProperty("presets");
        return presets.GetProperty("built_in").EnumerateArray()
            .Concat(presets.GetProperty("user_defined").EnumerateArray())
            .Select(p => p.GetProperty("name").GetString() ?? "")
            .ToHashSet();
    }

    private void CheckImportResult(string import_folder, string[] files)
    {
        var dialog = OpenImportDialog();
        var box = FindFolderBox(dialog);
        Assert.True(box != null, "Folder box not found");
        box!.Focus();
        FxSoundApp.Settle();
        Keyboard.TypeSimultaneously(VirtualKeyShort.CONTROL, VirtualKeyShort.KEY_A);
        Keyboard.Type(import_folder);
        FxSoundApp.Settle();
        var typed = FxSoundApp.Describe(app_.Focused()) + " / box: " + box.Name;
        FxSoundApp.FindButton(dialog, "Import").Patterns.Invoke.Pattern.Invoke();

        // The result window replaces the Import Presets dialog under the same name
        const string Imported = "Presets successfully imported";
        const string Skipped = "Duplicate presets not imported";
        var result = Retry.WhileNull(() => app_.Automation.GetDesktop()
                .FindAllChildren(cf => cf.ByProcessId(app_.App.ProcessId).And(cf.ByName(ImportWindowName)))
                .FirstOrDefault(w => w.FindFirstDescendant(cf => cf.ByControlType(ControlType.Button).And(cf.ByName("OK"))) != null),
            TimeSpan.FromSeconds(10), TimeSpan.FromMilliseconds(200)).Result;
        Assert.True(result != null, "Import result window not found. Typed into: " + typed + ". Windows: " + string.Join("; ",
            app_.Automation.GetDesktop().FindAllChildren(cf => cf.ByProcessId(app_.App.ProcessId))
                .Select(w => w.Name + " [" + string.Join(", ", w.FindAllDescendants().Take(12).Select(FxSoundApp.Describe)) + "]")));
        FxSoundApp.Settle();

        // Each list is one text that reads its heading and its presets, e.g. "Presets successfully
        // imported: Bass, Music", rather than a table that screen readers describe row by row
        var texts = result!.FindAllDescendants(cf => cf.ByControlType(ControlType.Text));
        var imported = texts.SingleOrDefault(e => e.Name.StartsWith(Imported));
        var skipped = texts.SingleOrDefault(e => e.Name.StartsWith(Skipped));
        Assert.True(imported != null && skipped != null, $"Texts: {string.Join(", ", texts.Select(FxSoundApp.Describe))}");
        Assert.Empty(result.FindAllDescendants(cf => cf.ByControlType(ControlType.List).Or(cf.ByControlType(ControlType.ListItem))));

        var presets = (AutomationElement text, string heading) =>
            text.Name == heading ? Array.Empty<string>() : text.Name.Substring(heading.Length + 2).Split(", ");
        var names = files.Select(Path.GetFileNameWithoutExtension).OrderBy(n => n).ToArray();
        Assert.Equal(names, presets(imported!, Imported).Concat(presets(skipped!, Skipped)).OrderBy(n => n).ToArray());

        // The first list with presets has the focus, so it is read when the window opens; Tab reads the other
        var first = presets(imported!, Imported).Length > 0 ? imported! : skipped!;
        Assert.Equal(first.Name, app_.Focused().Name);
        if (first == imported && presets(skipped!, Skipped).Length > 0)
        {
            Assert.Equal(skipped!.Name, app_.Tab().Name);
        }

        FxSoundApp.FindButton(result, "OK").Patterns.Invoke.Pattern.Invoke();
        FxSoundApp.Settle();
    }

    [SkippableFact]
    public void ImportDialog_EscapeClosesDialog()
    {
        OpenImportDialog();

        FxSoundApp.PressKey(VirtualKeyShort.ESCAPE);

        Assert.Null(app_.FindTopLevelWindow(ImportWindowName));
    }
}
