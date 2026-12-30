# FxSound UI accessibility tests

These are UI Automation (UIA3) tests written with [FlaUI](https://github.com/FlaUI/FlaUI) and xUnit. They see FxSound the way a screen reader such as Narrator, NVDA or JAWS does. They check:

- keyboard focus order (Tab, Shift+Tab, arrow keys);
- accessible names and control types;
- toggle and value state;
- which control has focus when a dialog opens.

They cover the issues reported in fxsound2/fxsound-app#17:

| File | Area | Covers |
|---|---|---|
| `MainWindowTests.cs` | `Main` | Title bar buttons: names, Tab order, power toggle state; slider names |
| `FocusAndNotificationTests.cs` | `Main` | Focus ring around the focused button; notifications read by screen readers |
| `MiniModeTests.cs` | `MiniMode` | The compact view: title bar Tab order and names, preset and playback device lists, focus ring |
| `SettingsDialogTests.cs` | `Settings` | Settings categories, Tab into the General/Audio/Help panes, hotkey fields, output device row Tab order |
| `ImportDialogTests.cs` | `Import` | Import Presets dialog: initial focus, folder names in the list, focus follows the selected folder, named controls, no folder selected on entry or Tab (so Import uses the folder shown or typed) |
| `ExportDialogTests.cs` | `Export` | Export Presets dialog: initial focus, preset names in the list, focus follows the selected preset |

## Requirements

- An unlocked, interactive Windows desktop. The tests send real key presses, so don't use the keyboard or mouse while they run.
- The FxSound virtual audio driver, installed by the normal FxSound installer.
- The FxSound UI language set to **English**.
- A Release|x64 build. The tests use `fxsound\Project\x64\Release\App\FxSound.exe`, or `bin\x64\FxSound.exe` if that doesn't exist. To test a different build, set `FXSOUND_EXE` to its path.

The fixture attaches to FxSound if it's already running from the tested path, and otherwise starts it. If FxSound is running from a **different** path (for example, a Debug build), the tests stop and ask you to exit it, so that an old build isn't tested by mistake.

The tests never kill FxSound, because a killed instance can leave the default playback device on the FxSound driver with no audio. When the tests finish, FxSound is left running.

The Import and Export tests are skipped when *Import Presets* or *Export Presets* is disabled. That happens when FxSound is off or the current preset has unsaved changes.

## Run

All tests:

```powershell
dotnet test tests\FxSound.UITests
```

Only the tests for the areas you changed (`Main`, `MiniMode`, `Settings`, `Import`, `Export`, or `All`):

```powershell
.\tests\FxSound.UITests\run-tests.ps1 Settings,Export
```

```powershell
dotnet test tests\FxSound.UITests --filter "Area=Settings|Area=Export"
```

The `MiniMode` tests switch FxSound to the compact view and back to the full view. The other tests switch to
the full view if FxSound is in the compact view. The view is saved in FxSound's settings, so FxSound opens in
the full view after the tests.

```powershell
$env:FXSOUND_EXE = "C:\path\to\FxSound.exe"; dotnet test tests\FxSound.UITests
```
