# RGSound

RGSound is a Windows system-wide audio enhancement application based on the open-source FxSound project. It provides virtual-device audio passthrough with DSP effects for volume, tone, and equalization.

This repository is an independent community fork. It retains the upstream DSP and driver integration; the existing FxSound Audio Enhancer virtual driver is still required to run the application built from source. RGSound is not affiliated with or endorsed by FxSound LLC.

## Project links

- Source code: <https://github.com/rg-1094/RGSound>
- Issue tracker: <https://github.com/rg-1094/RGSound/issues>
- Upstream project and attribution: <https://github.com/fxsound2/fxsound-app>
- [Command-line options](docs/COMMAND_LINE_OPTIONS.md)
- [DSP tutorial](web/dsp-tutorial/)

## Build instructions

### Prerequisites

- Windows and Visual Studio with the C++ desktop workload and Windows SDK
- JUCE 9.0.6 modules for the main app (the Windows installer workflow pins this version; see `rgsound/RGSound.jucer`)
- The FxSound Audio Enhancer driver installed for runtime audio processing

### Visual Studio

Open `rgsound/Project/RGSound.sln`, select the desired configuration/platform, and build. The source tree includes the GUI, audio passthrough, and DSP components. When re-exporting a solution from Projucer, ensure the `audiopassthru` and `DfxDsp` projects/references are present, and set the GUI project's working directory to `$(SolutionDir)..\..\bin\$(PlatformTarget)` when running from Visual Studio so it can find the presets.

The Windows 7 compatibility project uses JUCE 6.1.6. See `rgsound/RGSoundWin7.jucer` and `rgsound/ProjectWin7/` before regenerating it; Projucer exports shared generated JUCE files.

The Advanced Installer projects, release binaries, MCP extension, and some inherited artwork/driver identifiers still contain upstream FxSound packaging metadata. They have not been converted to a distributable RGSound installer; do not publish an installer or updater from this checkout until product codes, signing, update feeds, and bundled assets are independently configured.

## Development status

This fork is being rebranded and stabilized incrementally. The upstream issue tracker currently contains a large number of reports across hardware, driver, and Windows-version combinations; those are not all reproducible or safely fixable from this checkout. Please report reproducible RGSound-specific issues in this repository, including Windows build, audio endpoint, sample rate, and steps to reproduce.

One confirmed upstream defect fixed here is [issue #724](https://github.com/fxsound2/fxsound-app/issues/724): changing the graphic EQ filter Q now recalculates the filter coefficients immediately rather than applying the prior Q value for one update.

### Candidate improvements

- Add an expert parametric-EQ editor with editable frequency, gain, and Q values alongside the existing graphic EQ.
- Improve diagnostics for WASAPI initialization and endpoint changes, with an exportable support bundle.
- Add an optional minimize-to-tray setting and clearer startup/default-output routing controls.
- Add DSP regression tests for EQ filter coefficients and automated checks for endpoint reconnect behavior.

These are planned ideas, not currently implemented features. Prioritize each against reproducible reports and preserve real-time audio-thread safety.

## Windows Subsystem for Linux (WSL) test helper

The separate [`linux-subsystem-windows`](https://github.com/acceleration3/linux-subsystem-windows) project is cloned under `test-support/` for optional WSL interoperability experiments. It is not a dependency or a build/test requirement for RGSound; the project targets Windows audio APIs and should be built and tested on Windows.

## Attribution and license

RGSound is based on [FxSound](https://github.com/fxsound2/fxsound-app). Upstream copyright and third-party notices are retained in their respective source files. The project is licensed under the [GNU Affero General Public License v3.0](LICENSE); JUCE is also licensed under AGPL v3.0. Review the licenses and notices before redistributing builds.
