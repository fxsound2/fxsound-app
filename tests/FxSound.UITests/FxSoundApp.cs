using System.Diagnostics;
using FlaUI.Core;
using FlaUI.Core.AutomationElements;
using FlaUI.Core.Definitions;
using FlaUI.Core.Input;
using FlaUI.Core.Tools;
using FlaUI.Core.WindowsAPI;
using FlaUI.UIA3;
using Xunit;

namespace FxSound.UITests;

/// <summary>
/// Starts FxSound (or attaches to the running instance) and gives the tests UI Automation helpers.
///
/// FxSound is a single-instance tray application that routes system audio through its virtual
/// driver, so the fixture never kills it: killing it could leave the default playback device on the
/// FxSound driver with no passthrough. If FxSound is not running it is started and left running.
///
/// Environment variables:
///   FXSOUND_EXE  Path of the FxSound.exe to test. Defaults to bin\x64\FxSound.exe in the repository.
///                If another FxSound instance is running from a different path the tests stop and ask
///                you to exit it, so an old build is never tested by mistake.
///
/// The tests expect the English UI and need an unlocked, interactive desktop session.
/// </summary>
public sealed class FxSoundApp : IDisposable
{
    private static readonly TimeSpan WindowTimeout = TimeSpan.FromSeconds(20);
    private static readonly TimeSpan StartupTimeout = TimeSpan.FromSeconds(60);

    public UIA3Automation Automation { get; } = new();
    public Application App { get; }
    public string ExePath { get; }

    public FxSoundApp()
    {
        ExePath = ResolveExePath();

        var running = Process.GetProcessesByName("FxSound");
        if (running.Length > 0)
        {
            var process = running[0];
            var running_path = TryGetPath(process);
            if (running_path != null && !SamePath(running_path, ExePath))
            {
                throw new InvalidOperationException(
                    $"FxSound is already running from '{running_path}', but the tests target '{ExePath}'. " +
                    "Exit the running instance (tray icon > Exit) or set FXSOUND_EXE to its path.");
            }
            App = Application.Attach(process);
        }
        else
        {
            if (!File.Exists(ExePath))
            {
                throw new FileNotFoundException($"FxSound.exe not found at '{ExePath}'. Build Release|x64 or set FXSOUND_EXE.", ExePath);
            }
            // UseShellExecute so FxSound does not inherit the test runner's console handles: it keeps
            // running after the tests, and inherited handles would keep the runner's output pipe open.
            App = Application.Launch(new ProcessStartInfo(ExePath)
            {
                WorkingDirectory = Path.GetDirectoryName(ExePath)!,
                UseShellExecute = true,
            });
        }

        // A second launch forwards its arguments to the running instance: show the full view, which
        // also brings the main window up if FxSound was running in the tray.
        ShowMainWindow(mini: false);
    }

    // The resize button's name says which view it switches to
    private const string FullViewResizeName = "Switch to compact view";
    private const string MiniViewResizeName = "Switch to full view";

    /// <summary>
    /// Shows the main window in the full view (mini: false) or the compact "Lite" view (mini: true) by
    /// forwarding "--view=2" or "--view=1" to the running instance. The view is saved in FxSound's settings.
    /// </summary>
    private void ShowMainWindow(bool mini)
    {
        using var forward = Process.Start(new ProcessStartInfo(ExePath, mini ? "--view=1" : "--view=2")
        {
            WorkingDirectory = Path.GetDirectoryName(ExePath)!,
            UseShellExecute = true,
        });
        forward?.WaitForExit(10000);
    }

    public void Dispose()
    {
        CloseExtraWindows();
        App.Dispose();
        Automation.Dispose();
    }

    // ---------------------------------------------------------------- windows

    /// <summary>The main FxSound window, brought to the foreground.</summary>
    /// <summary>The main window in the full view.</summary>
    public Window MainWindow() => MainWindow(mini: false);

    /// <summary>The main window in the compact (mini, "Lite") view.</summary>
    public Window MiniWindow() => MainWindow(mini: true);

    private Window MainWindow(bool mini)
    {
        var resize_name = mini ? MiniViewResizeName : FullViewResizeName;
        bool InView(AutomationElement window) =>
            window.FindFirstDescendant(cf => cf.ByControlType(ControlType.Button).And(cf.ByName(resize_name))) != null;

        // A test may have closed the main window to the tray, or left it in the other view: bring it back
        var existing = FindTopLevelWindow("FxSound");
        if (existing == null || existing.IsOffscreen || !InView(existing))
        {
            ShowMainWindow(mini);
        }

        // A freshly started (or view-switched) window is named before its controls are built. On a
        // cold start the "--view" request can also arrive before FxSound handles it and be lost,
        // leaving the window in the tray, so send it again while waiting.
        var deadline = DateTime.UtcNow + StartupTimeout;
        var next_show = DateTime.UtcNow + TimeSpan.FromSeconds(10);
        while (true)
        {
            // Check every top-level window with the name: FxSound can briefly have more than one while starting
            var candidate = Automation.GetDesktop()
                .FindAllChildren(cf => cf.ByProcessId(App.ProcessId).And(cf.ByName("FxSound")))
                .FirstOrDefault(w => !w.IsOffscreen
                    && w.FindFirstDescendant(cf => cf.ByControlType(ControlType.Button).And(cf.ByName("Menu"))) != null
                    && InView(w));
            if (candidate != null)
            {
                var window = candidate.AsWindow();
                window.SetForeground();
                Wait.UntilInputIsProcessed();
                return window;
            }
            Assert.True(DateTime.UtcNow < deadline, "The main window controls did not appear");
            if (DateTime.UtcNow > next_show)
            {
                ShowMainWindow(mini);
                next_show = DateTime.UtcNow + TimeSpan.FromSeconds(10);
            }
            Thread.Sleep(250);
        }
    }

    /// <summary>Waits for a top-level window of the FxSound process with the given UIA name.</summary>
    public Window WaitForWindow(string name, TimeSpan? timeout = null)
    {
        var result = Retry.WhileNull(() => FindTopLevelWindow(name), timeout ?? WindowTimeout, TimeSpan.FromMilliseconds(200));
        Assert.True(result.Result != null, $"Window '{name}' did not appear");
        return result.Result!.AsWindow();
    }

    public AutomationElement? FindTopLevelWindow(string name)
    {
        return Automation.GetDesktop().FindFirstChild(cf => cf.ByProcessId(App.ProcessId).And(cf.ByName(name)));
    }

    /// <summary>Closes any FxSound dialog left open by a failed test (everything but the main window).</summary>
    public void CloseExtraWindows()
    {
        for (var attempt = 0; attempt < 5; attempt++)
        {
            var dialogs = Automation.GetDesktop()
                .FindAllChildren(cf => cf.ByProcessId(App.ProcessId))
                .Where(w => w.Name != "FxSound" && !w.IsOffscreen)
                .ToArray();
            if (dialogs.Length == 0)
            {
                return;
            }
            foreach (var dialog in dialogs)
            {
                try
                {
                    dialog.Focus();
                    PressKey(VirtualKeyShort.ESCAPE);
                }
                catch (Exception)
                {
                    // The window may already be gone
                }
            }
        }
    }

    // ---------------------------------------------------------------- menu

    /// <summary>Opens the main menu with the keyboard and invokes the item with the given name.</summary>
    public void InvokeMainMenuItem(string item_name)
    {
        var item = OpenMainMenu(item_name);
        Assert.True(item.IsEnabled, $"Menu item '{item_name}' is disabled");
        if (item.Patterns.Invoke.IsSupported)
        {
            item.Patterns.Invoke.Pattern.Invoke();
        }
        else
        {
            item.Click();
        }
        Wait.UntilInputIsProcessed();
    }

    /// <summary>Opens the main menu and returns the menu item with the given name (menu left open).</summary>
    public AutomationElement OpenMainMenu(string item_name)
    {
        var item = TryOpenMainMenu(item_name);
        Assert.True(item != null, $"Menu item '{item_name}' not found");
        return item!;
    }

    /// <summary>
    /// As OpenMainMenu, but returns null if the item is not there. A disabled submenu item (e.g. Save New
    /// Preset with no preset changes) is not exposed to UI Automation. The menu is closed in that case.
    /// </summary>
    public AutomationElement? TryOpenMainMenu(string item_name, TimeSpan? timeout = null)
    {
        var main = MainWindow();
        var menu_button = FindButton(main, "Menu");

        // Invoke through UIA rather than focusing the button and pressing Enter: if the focus change
        // did not take, Enter would activate whichever button still has focus (e.g. Close).
        Assert.True(menu_button.Patterns.Invoke.IsSupported, "Menu button should support the Invoke pattern");
        menu_button.Patterns.Invoke.Pattern.Invoke();
        Settle();

        var item = Retry.WhileNull(() =>
                Automation.GetDesktop()
                    .FindAllChildren(cf => cf.ByProcessId(App.ProcessId))
                    .Select(w => w.FindFirstDescendant(cf => cf.ByControlType(ControlType.MenuItem).And(cf.ByName(item_name))))
                    .FirstOrDefault(e => e != null),
            timeout ?? WindowTimeout, TimeSpan.FromMilliseconds(200)).Result;
        if (item == null)
        {
            PressKey(VirtualKeyShort.ESCAPE);
        }
        return item;
    }

    // ---------------------------------------------------------------- elements

    public static AutomationElement FindButton(AutomationElement parent, string name)
    {
        var button = parent.FindFirstDescendant(cf => cf.ByControlType(ControlType.Button).And(cf.ByName(name)));
        Assert.True(button != null, $"Button named '{name}' not found");
        return button!;
    }

    public AutomationElement Focused()
    {
        var focused = Automation.FocusedElement();
        Assert.NotNull(focused);
        return focused;
    }

    /// <summary>The running FxSound's --status output (%APPDATA%\FxSound\status.json).</summary>
    public System.Text.Json.JsonDocument ReadStatus()
    {
        var status_file = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "FxSound", "status.json");
        var before = File.Exists(status_file) ? File.GetLastWriteTimeUtc(status_file) : DateTime.MinValue;
        Process.Start(ExePath, "--status")?.WaitForExit(10000);
        var written = Retry.WhileFalse(() => File.Exists(status_file) && File.GetLastWriteTimeUtc(status_file) > before,
            TimeSpan.FromSeconds(10), TimeSpan.FromMilliseconds(200)).Result;
        Assert.True(written, "FxSound did not write its status");
        return System.Text.Json.JsonDocument.Parse(File.ReadAllText(status_file));
    }

    /// <summary>
    /// Skips the test if FxSound has Import Presets and Export Presets disabled: it is off, or the selected
    /// preset has unsaved changes. Checked through the status because a disabled menu item is not exposed to
    /// UI Automation, so it cannot be told apart from a missing one.
    /// </summary>
    public void SkipIfImportAndExportAreDisabled()
    {
        using var status = ReadStatus();
        var root = status.RootElement;
        Skip.If(!root.GetProperty("power").GetBoolean(), "Import and Export Presets are disabled: FxSound is off");

        var selected = root.GetProperty("selected_preset").GetString();
        var presets = root.GetProperty("presets");
        var modified = presets.GetProperty("user_defined").EnumerateArray()
            .Concat(presets.GetProperty("built_in").EnumerateArray())
            .Any(p => p.GetProperty("name").GetString() == selected && p.GetProperty("modified").GetBoolean());
        Skip.If(modified, $"Import and Export Presets are disabled: preset '{selected}' has unsaved changes");
    }

    /// <summary>Name and control type of an element, e.g. "Power (Button)".</summary>
    public static string Describe(AutomationElement? element)
    {
        if (element == null)
        {
            return "<none>";
        }
        string name;
        ControlType type;
        try { name = element.Name; } catch (Exception) { name = "<no name>"; }
        try { type = element.ControlType; } catch (Exception) { type = ControlType.Unknown; }
        return $"{name} ({type})";
    }

    // ---------------------------------------------------------------- keyboard

    public static void PressKey(VirtualKeyShort key)
    {
        Keyboard.Type(key);
        Settle();
    }

    public static void PressTab(bool shift = false)
    {
        if (shift)
        {
            // Hold Shift across the Tab key press: a simultaneous press can drop the modifier
            Keyboard.Press(VirtualKeyShort.SHIFT);
            try
            {
                Thread.Sleep(50);
                Keyboard.Type(VirtualKeyShort.TAB);
                Thread.Sleep(50);
            }
            finally
            {
                Keyboard.Release(VirtualKeyShort.SHIFT);
            }
        }
        else
        {
            Keyboard.Type(VirtualKeyShort.TAB);
        }
        Settle();
    }

    /// <summary>Presses Tab and returns the newly focused element.</summary>
    public AutomationElement Tab(bool shift = false)
    {
        PressTab(shift);
        return Focused();
    }

    /// <summary>Lets JUCE process the input and raise its focus events.</summary>
    public static void Settle()
    {
        Wait.UntilInputIsProcessed();
        Thread.Sleep(150);
    }

    // ---------------------------------------------------------------- helpers

    private static string ResolveExePath()
    {
        var configured = Environment.GetEnvironmentVariable("FXSOUND_EXE");
        if (!string.IsNullOrWhiteSpace(configured))
        {
            return Path.GetFullPath(configured);
        }

        // Walk up from the test output folder to the repository root. Prefer the fresh Release|x64
        // build output over the binary checked in under bin\x64.
        var dir = new DirectoryInfo(AppContext.BaseDirectory);
        while (dir != null)
        {
            foreach (var candidate in new[]
                     {
                         Path.Combine(dir.FullName, "fxsound", "Project", "x64", "Release", "App", "FxSound.exe"),
                         Path.Combine(dir.FullName, "bin", "x64", "FxSound.exe"),
                     })
            {
                if (File.Exists(candidate))
                {
                    return candidate;
                }
            }
            dir = dir.Parent;
        }
        return Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "FxSound.exe"));
    }

    private static string? TryGetPath(Process process)
    {
        try
        {
            return process.MainModule?.FileName;
        }
        catch (Exception)
        {
            return null;
        }
    }

    private static bool SamePath(string a, string b) =>
        string.Equals(Path.GetFullPath(a), Path.GetFullPath(b), StringComparison.OrdinalIgnoreCase);
}

[CollectionDefinition(Name)]
public sealed class FxSoundCollection : ICollectionFixture<FxSoundApp>
{
    public const string Name = "FxSound UI";
}

/// <summary>
/// Test areas, to run only the tests for the part of FxSound that changed:
/// <c>dotnet test --filter Area=Settings</c>, or <c>.\run-tests.ps1 Settings,Export</c>. No filter runs all.
/// </summary>
public static class TestArea
{
    public const string Name = "Area";

    /// <summary>The main window in the full view: title bar, sliders, presets, focus ring, notifications.</summary>
    public const string Main = "Main";
    /// <summary>The main window in the compact (mini, "Lite") view.</summary>
    public const string MiniMode = "MiniMode";
    public const string Settings = "Settings";
    public const string Import = "Import";
    public const string Export = "Export";
}
