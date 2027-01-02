# CLAUDE.md

Guidance for Claude when working in this repository.

## Project overview

FxSound is a digital audio enhancement application for Windows. It acts as a
system-wide virtual soundcard, providing clean audio passthrough plus DSP-based
effects for volume, timbre, and equalization.

## Architecture

The core application has three components, each with a different risk profile:

1. **FxSound GUI** (`fxsound/`) — the JUCE-based application UI. Most
   contributions land here. Bugs are usually cosmetic, UX-related, or
   preset/settings handling.
2. **Audiopassthru** (`audiopassthru/`) — interfaces with the FxSound Audio
   Enhancer virtual audio driver. **Treat changes here with extra scrutiny** —
   bugs can affect system audio for all users, not just this app, and issues
   here are harder for users to self-diagnose or roll back.
3. **DfxDsp** (`dsp/`) — the DSP engine that processes audio in real time.
   Changes here affect audio quality and performance directly; watch for
   real-time-safety issues (allocations, locks, or blocking calls in the audio
   callback path) and numerical correctness in filter/effect code.

Other parts of the repository:

- `fxdiag/` — command-line diagnostics tool (audio devices and sessions, JSON
  output); copied to `bin/<platform>/` after build.
- `fxmcp/` — Go MCP server that exposes `fxdiag` and FxSound's command-line
  options to AI assistants. Built with `fxmcp/build.ps1`. See `docs/MCP_SERVER.md`.
- `Resources/` — git submodule of `fxsound2/Resources` (translation strings,
  presets). Change strings in that repository, then update the submodule here;
  don't edit the submodule contents directly.
- `Installer/` — Advanced Installer projects (`fxsound.aip`, `fxsound.arm64.aip`,
  update variants). `Installer/Output` and `*-cache` are build output.
- `release/` — `changelog.txt` and `updates.txt` (updater feed: version, size,
  SHA256, MD5 per architecture). Keep these consistent with the shipped installers.
- `docs/` — user-facing docs (`COMMAND_LINE_OPTIONS.md`, `MCP_SERVER.md`).
- The FxSound Audio Enhancer driver is in a separate repository
  (`fxsound2/fxsound-driver`) and is not built here.

## Build environment

- Visual Studio 2026 (toolset v145), Windows SDK.
- Main build: latest JUCE, `fxsound/FxSound.jucer` → `fxsound/Project/FxSound.sln`,
  platforms x64, Win32 (x86) and ARM64.
- Windows 7 build: JUCE 6.1.6 and Projucer 6.1.6, `fxsound-win7/FxSoundWin7.jucer` →
  `fxsound-win7/ProjectWin7/FxSound.sln`. It uses the Source, Images and Fonts
  files from `fxsound/`. Code shared with the main build must still
  compile against JUCE 6.1.6, so new JUCE APIs need a fallback or a guard.
- Each project has its own `JuceLibraryCode`: `fxsound/JuceLibraryCode` (latest
  JUCE) and `fxsound-win7/JuceLibraryCode` (JUCE 6.1.6). Don't mix them. Include
  the header as `<JuceHeader.h>`, never by relative path, so that each build gets
  its own copy.
- `fxsound/Project/Directory.Build.targets` turns off whole-program
  optimization (`/GL-`) for `Main.cpp`, which prevents a startup crash on CPUs
  without AVX (#700). It is there so that a Projucer export can't remove it. Keep it.
- After a fresh Projucer export, `audiopassthru` and `DfxDsp` project references
  must be re-added manually — a known Projucer quirk, not a code defect, if you
  see it in a PR. Set the debugging working directory to
  `$(SolutionDir)..\..\bin\$(PlatformTarget)` so presets load.
- Running the app locally requires FxSound's virtual audio driver to already be
  installed (via the normal FxSound installer).

## Contribution conventions

- Follow CONTRIBUTING.md.
- Commits: conventional commits, all lowercase, one line, with the issue number,
  e.g. `fix: [#17] focus rings for preset list`. Details go in the PR description.
- Branches: `bugfix/…`, `feature/…`, `hotfix/…`, `docs/…`, branched from
  `develop/windows`, and PRs target `develop/windows`. `main` is
  updated by release PRs from `develop/windows` and sometimes by hotfix, docs or
  workflow changes, so it can hold fixes that aren't released yet.
- C++ in the GUI follows the Google C++ Style Guide; elsewhere match the module.

## Releases

- Releases are built from `release/windows`: `develop/windows` is merged into it,
  and the release commit there holds the changelog, signed installers,
  `updates.txt` feeds, PDBs and `Installer/*.aip` version changes. Afterwards
  `release/windows` is merged back into `develop/windows` by PR, and
  `develop/windows` into `main`.
- Each release commit gets a `v1.2.x.0` tag. `beta` moves to the newest release;
  `latest` moves only when a version is promoted to stable, because installed
  copies of FxSound read their updates from it.
- Use the `fxsound-release` skill (`.claude/skills/fxsound-release/`) for these
  steps. Don't move tags or edit GitHub releases by hand: a published release is
  attached to `beta` or `latest` by name and must be re-attached to its version
  tag first.

## PR review priorities

When reviewing pull requests:
- State whether the PR links an issue and whether that issue is in the current
  milestone. End the review with a verdict: **release** (fits the current
  milestone), **defer** (fine, but for a later release) or **needs changes**.
- Flag any change to `audiopassthru/` or `dsp/` explicitly as higher-risk,
  even if the diff looks small.
- In `dsp/`, check for anything that could block or allocate on the real-time
  audio thread.
- In `audiopassthru/`, check for driver-interface assumptions that might not
  hold across Windows versions.
- Check that GUI changes still build for the Windows 7 / JUCE 6.1.6 project and
  don't commit regenerated `JuceLibraryCode` or Projucer reference changes.
- UI changes: check new controls have accessible names and keyboard access, and
  new user-visible strings are added through the `Resources` repository.
- Standard C++ concerns apply otherwise: resource leaks, undefined behavior,
  thread safety, off-by-one errors.
- Don't flag pure formatting/style differences unless they violate patterns
  already established nearby in the same file.

## Issue triage

When triaging an issue, report (don't apply labels unless explicitly asked to
in a separate `@claude apply labels` step):
- **Type**: bug, feature request, question, or build/installation issue.
- **Priority**: Urgent/High/Medium/Low, based on severity and how many users
  are likely affected — but note this is set in the organization's
  Priority issue field, not a label, so state your suggestion in the comment rather
  than assuming it can be applied automatically. To read the current value:
  `gh api repos/fxsound2/fxsound-app/issues/<n> --jq '.issue_field_values'`.
- **Related/duplicate issues**: search both open and closed issues.
- **Fixed status**: check recent commits on `develop/windows` and `main`, and closed
  issues/PRs. A fix is released only if a release tag contains it (`v1.2.x.0`,
  `latest`, or `beta` for a beta); being on `main` isn't enough. Say whether it is
  released, only in a beta, or fixed but not yet released.
- **Component**: GUI, audiopassthru, DSP, driver (belongs in `fxsound-driver`),
  installer, or translation (belongs in `Resources`).

## Labels

Only apply labels that already exist in the repository. Don't create new
labels. If no suitable label exists for something you'd normally tag, say so
in your comment instead of guessing.

## What not to do

- Don't merge, close, or assign issues/PRs yourself.
- Don't modify the Priority issue field unless a workflow has been
  explicitly given permission and instruction to do so.
- Don't make changes to `audiopassthru/` or `dsp/` in an automated fix without
  flagging it clearly for human review before merge.
- Don't commit build output (`bin/`, `lib/`, `Installer/Output`, installer
  caches) or edit `release/updates.txt` except as part of a release.
