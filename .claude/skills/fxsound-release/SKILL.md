---
name: fxsound-release
description: Build and release FxSound for Windows from this machine. Merges develop/windows into release/windows, checks the version, builds all binaries and the MCP server, drafts the changelog, then after the signed installers are built commits the artifacts, moves the tags and creates the draft beta release on GitHub. Use when asked to build, prepare, continue or publish an FxSound release, or to move the latest tag to a released version.
argument-hint: <version, e.g. 1.2.19.0> [--latest <released version>]
---

# FxSound release

Input: `$ARGUMENTS`

- The release version has four parts (`1.2.19.0`). If it is missing, ask for it.
- `--latest <version>` also moves the `latest` tag to that already released
  version. Without it, never move `latest`: every installed copy of FxSound
  reads its updates from that tag.

The release has two halves with a manual step in between. To see where an
unfinished release stands, run the checks below: they change nothing.

Run the scripts from the repository root:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .claude\skills\fxsound-release\scripts\<script>.ps1 <version>
```

Each prints `ok`, `WARN` or `FAIL` lines and exits with 1 on any failure. On a
failure, stop and report it. Don't work around a check.

## Part 1: build

### 1. Merge

Needs a checkout with no modified tracked files. If there are any, show them
and ask; don't stash, reset or discard them.

```powershell
git fetch origin
git checkout release/windows
git merge --ff-only origin/release/windows
git merge origin/develop/windows
git submodule update --init
```

`git fetch --tags` may reject `beta` and `latest` because they move. That is
harmless; the scripts read those tags from the remote.

On a merge conflict, stop and show it.

### 2. Check

Run `Test-Ready.ps1`, then `Test-Version.ps1 <version> -Scope Project`.

- **Wrong version:** list the files and ask before changing them. Edit the
  values in place. Don't re-export from Projucer just for the version: an export
  drops the `audiopassthru` and `DfxDsp` project references. Each project has its
  own `JuceLibraryCode\JuceHeader.h` with the version the app reports.
  Commit as `chore: set version to <version>`.
- **`DfxInstall.dll` older than its source:** the installer would ship without
  those source changes. Tell the user, and with their agreement add
  `-DfxInstall` to the build. It installs and removes the audio driver, so ask
  them to test install, upgrade and uninstall on x64 and ARM64. If they choose
  not to rebuild it, continue; this is the one failure they may accept.
- **`fxdiag.exe` older than its source:** rebuild `fxdiag\fxdiag.sln`, Release,
  for x64, x86 and ARM64. It copies itself to `bin`.

### 3. Build

Run `Build-Release.ps1` in the background; it takes about 10 minutes. It builds:

| Output | Built from |
|---|---|
| `bin\x64`, `bin\arm64` | `fxsound\Project\FxSound.sln` |
| `bin\x64\Win7`, `bin\x86\Win7` | `fxsound-win7\ProjectWin7\FxSound.sln` (x64, Win32) |
| `bin\x64\fxmcp.exe`, `bin\arm64\fxmcp.exe`, `bin\fxmcp.mcpb` | `fxmcp\build.ps1` |

The Win32 release is the Windows 7 project: the main solution doesn't build the
app for Win32. To retry a part, pass `-Targets` (`x64`, `arm64`, `win7-x64`,
`win7-x86`, `mcp`), but finish with one full build so that every binary comes
from the same commit.

Then run `Test-Build.ps1`. It checks version, architecture, that each PDB
belongs to its EXE, file sizes, and that the sources haven't changed since.

### 4. Changelog

Add the new version at the top of `release\changelog.txt` in the existing
format. Work from `git log v<previous>..HEAD --no-merges` and the linked issues.
Write what users will notice, in plain words, with issue numbers; leave out CI,
docs, tests and refactoring. Keep the file's CRLF line endings.

### 5. Hand over, then stop

Show the changelog entry and ask the user to review it and build the signed
installers on the machine that has the FxSound code signing certificate:

1. Set the version in `Installer\fxsound_update.aip` and
   `Installer\fxsound_update.arm64.aip` (`ProductVersion` and `Version` in each).
   Offer to make this edit.
2. Open `Installer\fxsound.aip` and `Installer\fxsound.arm64.aip` in Advanced
   Installer. The product version follows `FxSound.exe`; accept a new product
   code. Build both. Don't use `AdvancedInstaller.com /SetVersion`: it removes
   the link to the version of `FxSound.exe`.
3. Test the installers.

The update projects don't need building, because part 2 writes both feeds. If
the installers are built on another machine, they must contain the binaries
from this build, and the changed `.aip` files must be brought back here.

## Part 2: publish

Continue only when the user says the changelog is approved and the signed
installers are ready.

### 6. Import the installers

Run `Import-Installers.ps1` (`-X64 <path> -Arm64 <path>` if they aren't in
`Installer\Output`). It checks versions and signatures, copies the installers to
`release\` and writes both `updates.txt` files. Then run
`Test-Version.ps1 <version> -Scope Installer` and `Test-Build.ps1`.

### 7. Commit

```powershell
git add -u -- release/changelog.txt release/fxsound_setup.exe release/updates.txt release/arm64/fxsound_setup.arm64.exe release/arm64/updates.txt
git add -u -- bin/x64/FxSound.pdb bin/x64/Win7/FxSound.pdb bin/arm64/FxSound.pdb bin/x86/Win7/FxSound.pdb
git add -u -- Installer/fxsound.aip Installer/fxsound.arm64.aip Installer/fxsound_update.aip Installer/fxsound_update.arm64.aip
```

Keep the `-u`: `bin` and `release` are in `.gitignore`, so a plain `git add` exits
with an error there, even for tracked files. With `-u`, a path that isn't tracked
is an error too. If a release adds a new file in those folders, confirm with the
user that it belongs in the commit, then add only that file with `git add -f <path>`.

Also add `Installer/Apps/Version14/DfxInstall.dll` and
`Installer/Apps/arm64/DfxInstall.dll` if they were rebuilt, and
`fxmcp/internal/mcpserver/docsdata/command_line_options.md` if the MCP build
refreshed it. Explain anything else that is modified instead of adding it.

Before committing, run `git diff --cached --name-status`. It must list all 13 files
above, plus any of the optional ones that changed. A file that is missing from the
list hasn't changed since the last release: stop and find out why.

Commit as `chore: v<version> release build`. Show `git show --stat HEAD`, then
ask before pushing `release/windows`.

### 8. Tags and draft release

Run `Publish-Beta.ps1 <version>` (add `-Latest <version>` only if it was asked
for). Without `-Execute` it only prints the plan. Show the plan and
`bin\logs\release-notes.md`, and ask for a go-ahead. Then run the same command
with `-Execute`. If it fails midway, fix the cause and run it again; finished
steps are skipped.

It tags the commit, moves `beta`, moves `latest` if asked, and creates the draft
pre-release `Version <version> (Beta)` with both installers. A published release
is attached to a tag by name, so before a tag moves, the release on it is
re-attached to its own `v<version>` tag.

Never publish the draft. Give the user its link.

### 9. Finish

After the user publishes the draft, offer to open the pull request that brings
`release/windows` back to `develop/windows`, and then the one from
`develop/windows` to `main`. Don't merge them.
