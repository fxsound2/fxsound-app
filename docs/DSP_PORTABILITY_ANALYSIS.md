# DfxDsp portability analysis

Goal: make the DSP module (`dsp/`, the `DfxDsp` static library) platform independent, so it can run on
Windows, Linux, macOS, Android, iOS and embedded targets with a small footprint.

This document covers three things:

1. Where and how the DSP module is tied to Windows (section 2).
2. A high-level list of interfaces the DSP should expose once it is portable (section 3).
3. How the DSP modules depend on each other, and which ones can be lifted out on their own for a
   small-footprint port (sections 4 and 5).

Section 6 is a suggested order of work.

All file references are relative to the repository root. Line counts and memory figures were measured on the
current `main` tree.

---

## 1. Summary

* **The DSP math itself is portable.** The effect kernels in `dsp/ptechDsp/` and the filter, EQ, spectrum and
  binaural code in `dsp/ptutil/` call no Windows API at all. A Linux compile probe (section 2.10) built 38 of the
  45 pure-DSP source files with gcc once a single macro in `codedefs.h` was neutralised. The other 7 fail on two
  small, local issues.
* **The coupling is in the layers around the math.**
  * The headers: `codedefs.h` and `pt_defs.h` include `<windows.h>` unconditionally, and the error macro
    `NOT_OKAY` calls `MessageBox`.
  * The control layer (`dfxp`, `DfxDsp*.cpp`) stores settings in the Windows registry. It reads the registry
    from inside `processAudio()`.
  * The DSP borrows its logging, registry, file and string utilities from `audiopassthru/`. The two modules even
    include each other's public headers.
  * The public API uses `std::wstring`, and the preset/VALS code uses MSVC-only wide-char CRT calls.
* **There is one hidden blocker for 64-bit Unix-like targets.** The kernels' parameter blocks are `float` arrays
  overlaid with structs that mix `long` and `float`. This only works where `sizeof(long) == 4`: Windows (LLP64)
  and 32-bit embedded (ILP32). On Linux, macOS, Android and iOS 64-bit (LP64), `long` is 8 bytes, so every
  parameter after the first `long` is read from the wrong offset. Nothing reports an error; the audio is simply
  wrong. This was confirmed by measurement (section 2.8).
* **Footprint.** A stereo desktop instance uses about **5.4 MB** of RAM today, almost all of it in fixed-size
  buffers sized for 192 kHz, 8 channels and 16 384-frame blocks. 512 KB of that is an array that is never used.
  The core effect chain needs only tens of KB when it is sized for its target. The exception is the Ambience
  reverb, which needs about 300 KB at 48 kHz (section 5.3).

---

## 2. Windows coupling analysis

### 2.1 Current layering and call path

```mermaid
flowchart TD
  GUI["fxsound GUI (FxController)"] -->|"DfxDsp API<br/>(control thread)"| DfxDsp
  AP["audiopassthru<br/>(WASAPI capture/render)"] -->|"processAudio / setSignalFormat<br/>(audio thread)"| DfxDsp
  DfxDsp["DfxDsp / DfxDspPrivate<br/>dsp/DfxDsp*.cpp"] --> dfxp
  DfxDsp --> VALS & PRELST & QNT & GraphicEq
  dfxp["dfxp orchestrator<br/>dsp/ptutil/dfxp"] --> COM["COM<br/>dsp/ptutil/COM"]
  dfxp --> GraphicEq["GraphicEq"] --> SOS["SOS biquads"]
  dfxp --> spectrum & BinauralSyn & QNT & realSample & dfxSharedUtil
  QNT --> FILT --> SOS
  COM --> comSftwr["comSftwr<br/>dsp/ptComSftDfx"] --> Play["Play32 kernel"]
  Play --> Aural["Aural32 (Fidelity)"] & Lex["Lex32 (Ambience)"] & Wide["Wide32 (Surround)"] & Dly["Dly8_32 (headphone)"] & Maxi["Maxi32 (Dynamic Boost)"]
  DfxDsp -.->|"reg*, file*, pstr*, mth*, CSlout<br/>link-time"| APU["audiopassthru/src/{reg,FILE,pstr,MTH,SLOUT}"]
  dfxp -.-> APU
  VALS -.-> APU
```

The per-buffer audio path is: `DfxDsp::processAudio` → `DfxDspPrivate::processTimer` (registry, see 2.4) →
`dfxpUniversalModifySamples` → `dfxpModifyRealtypeSamples`. From there it calls `GraphicEqProcess` (EQ), then
`BinauralSynProcess*` (only when binaural headphone mode is on), then `comProcessWaveBuffer` → `comSftwr` →
`dspsPlayProcess32`, which runs Aural → Lex → Wide → (Dly8) → Maximizer, and finally `spectrumProcess`.

### 2.2 Build system

| Issue | Where | Effect on porting |
|---|---|---|
| The only build description is an MSBuild project | `dsp/DfxDsp.vcxproj` | No CMake or Makefile. All defines (`DSPSOFT_TARGET`, `PT_DSP_BUILD=PT_DSP_DFX`, `PT_NON_MFC`, `WIN32`, `UNICODE`) live in the vcxproj. |
| The include path reaches into another module | `$(ProjectDir)..\audiopassthru\include` in the vcxproj | DSP headers silently resolve against audiopassthru headers. `codedefs.h`, `pt_defs.h`, `slout.h`, `mry.h`, `File.h`, `reg.h`, `pstr.h`, `mth.h` and `dfxpdefs.h` exist in **both** `dsp/ptutil/include` and `audiopassthru/include`. Which copy wins depends on include order. |
| Case-insensitive includes | e.g. `"prelst.h"` (file is `Prelst.h`), `"file.h"` (`File.h`), `"C_dsps.h"`, `"Pt_defs.h"`, `"KerNoise.h"`, `"u_vals.h"` (`U_vals.h`), and about 20 more | These fail on case-sensitive file systems (Linux, and macOS when it is configured case-sensitive). |
| Backslash in an include path | `DfxDspPrivate.cpp`: `#include "ptutil\dfxp\u_dfxp.h"` | Not portable. |
| MSVC CRT switches | `_CRT_SECURE_NO_DEPRECATE`, `_CRT_NON_CONFORMING_SWPRINTFS` in `codedefs.h` | The code relies on the **non-conforming** two-argument `swprintf(buf, fmt, ...)`. There are 66 such calls in `dsp/`, and none of them compile against a conforming C library. |
| A legacy Win32 test harness sits in the tree | `dsp/Win32Main/` | Not part of the library, but it is the only "test" that exists. |

### 2.3 Header pollution: `<windows.h>` everywhere

* `dsp/ptutil/include/codedefs.h` includes `<crtdbg.h>` and `<windows.h>` whenever `__ANDROID__` is not defined.
  `dsp/ptutil/include/pt_defs.h` does the same. **Every** DSP translation unit includes `codedefs.h`, the pure-C
  kernels included. An earlier Android port added the `__ANDROID__` guards, which shows the intent was there, but
  the guards are the wrong way round: they should be `#ifdef _WIN32`.
* `dsp/u_DfxDsp.h` includes `AudioPassthru.h`, which pulls in `<Windows.h>` and `<Mmdeviceapi.h>` (WASAPI/COM).
  Meanwhile `AudioPassthru.h` includes `DfxDsp.h`. This **circular header dependency** between the DSP and the
  driver interface has no functional reason: `DfxDspPrivate` uses nothing from `AudioPassthru.h`.
* About 25 more `.cpp` files in `ptutil/dfxp`, `ptutil/PWAV`, `ptutil/COM`, `ptutil/DspUtil/spectrum` and
  `ptComSftDfx` include `<windows.h>`, `<conio.h>`, `<direct.h>`, `<malloc.h>`, `<shlobj.h>` or `<mmsystem.h>`
  directly. `dfxpInit.cpp` and `dfxpRegistryStandard.cpp` include `<shlobj.h>`.

### 2.4 Persistence: Windows registry inside the engine

Registry calls (`regReadKey_Wide`, `regCreateKey_Wide`) appear in `dsp/DfxDspEq.cpp`, `dsp/DfxDspRegistry.cpp`,
`dsp/ptutil/dfxp/dfxpEq.cpp`, `dfxpSession.cpp`, `dfxpRegistryStandard.cpp` and `ptutil/dfxSharedUtil`. They use
`HKCU\SOFTWARE\DFX\<ver>\<vendor>\…` and HKLM keys. The **implementation** lives in
`audiopassthru/src/reg/regWithoutKeyname.cpp`, so the DSP library cannot even link without audiopassthru.

Two consequences matter beyond portability:

* **Registry I/O on the audio thread.** `DfxDspPrivate::processAudio()` calls `processTimer()`, which calls
  `eqUpdateFromRegistry()` the first time through. That reads the EQ on/off state and every band's boost/cut from
  the registry while running on the real-time thread.
* **Registry writes on every UI change.** `DfxDspPrivate::setEqBandBoostCut()` and `eqOn()` use
  `DFXP_STORAGE_TYPE_ALL`, so every slider movement also writes to HKCU.

A portable engine must not own persistence. Settings should come in through the control API (or a state blob),
and the host decides where to store them.

### 2.5 Error handling and UI from inside the engine

* `NOT_OKAY`, the return value used by hundreds of functions, is a macro. In `UNICODE` builds it expands to a
  function that calls **`MessageBoxW`** in Release and `DebugBreak()`/`MessageBox` in Debug
  (`codedefs.h`, lines 105–135). Any failure path therefore pops a modal dialog, including failures on the audio
  thread. `audiopassthru/src/AudioPassthru/AudioPassthruPrivate.cpp:531` has a comment acknowledging this happens
  on start-up.
* `DfxDspPrivate::DfxDspPrivate()` calls `MessageBox(NULL, L"TTEST", L"TEST", MB_OK)` if `dfxpInit` fails.
* `ptComSftDfx/Comsftwr.c` and `ComsftwrCPP.cpp` contain `MessageBoxA` calls behind `COMSFTWR_MESSAGE_BOXES` and
  demo-mode flags.
* `DfxDspPreset.cpp` still declares `dfxg_DlgPresetInit(PT_HANDLE*, HWND)`, left over from the old dialog code.

### 2.6 Logging: `CSlout` borrowed from audiopassthru

All modules take a `CSlout *` logger. The class is declared in `slout.h` (two copies) and implemented in
`audiopassthru/src/SLOUT/Slout.cpp`. `Message_Wide`, `Error_Wide` and `Warning_Wide` are **only declared under
`#if defined(WIN32)`**, yet 101 call sites in 14 files use them unconditionally. That makes the
code non-compilable off Windows even with tracing disabled. `CSlout` is also a C++ class with virtual methods
passed into C-style code, which makes a pure-C embedded build impossible.

### 2.7 Strings, files and Windows types

| Area | Details |
|---|---|
| Public API | `DfxDsp.h` uses `std::wstring` for all preset paths and names, and the `DfxPreset` struct holds `std::wstring`. `wchar_t` is 2 bytes (UTF-16) on Windows and 4 bytes (UTF-32) elsewhere, and many embedded toolchains have poor `wchar_t` support. |
| Preset files (VALS, PRELST) | `_wfopen_s` (via audiopassthru `fileOpen_Wide`), `fgetws`/`fwprintf` text I/O, `_wtoi`, `<conio.h>`, `<direct.h>`, `\\` path separators, and `localtime()` for save timestamps. |
| Wave I/O (PWAV) | `mmio*`, `WAVEFORMATEX`, `HANDLE`, `GlobalAlloc` (`ptutil/PWAV/Pwav.cpp`, `PwavIO.cpp`, `U_pwav.h` → `<mmsystem.h>`). Only two PWAV functions are used by the audio path (`pwav24BitToFloat`, `pwavFloatTo24Bit`). |
| Win32 typedefs in DSP code | `BYTE`, `BOOL`, `TRUE`/`FALSE`, `DWORD` in `dfxpUniversal.cpp` and `dfxpProcessReal.cpp`; `__int64` in `comSftwr*`, `File.h`, `hrdwr.h`; `WPARAM`/`LPARAM` in the **public** `spectrum.h` (`spectrum*MessageValues*`, which packs band values into window-message parameters); `HWND` in `codedefs.h` and `DfxDspPreset.cpp`. |
| Windows-specific semantics | `BinauralSynProcessSurroundFormatWindowsOrdering()` assumes the `WAVEFORMATEXTENSIBLE` channel order. `dfxp_UniversalIsBufferAllSilence()` has a heuristic for Windows audio-engine "silence" buffers (1e-20 offset). `dfxSharedUtil` was a shared-memory DLL (`dfxShared64.dll`); it is now mostly `#if 0`. Product, vendor and registry identity (`"DFX"`, vendor code 23, version 13.028) is hard-coded in the engine. |

### 2.8 Data-model assumption: `sizeof(long) == sizeof(float)` (critical for LP64)

The kernels inherited a "DSP card" memory model. Parameters live in a flat `float dsp_params[]` array, and each
kernel overlays a struct on it (for example `struct dspPlayStructType` in `ptutil/include/c_play.h`). Those
structs mix `long` and `realtype` (float) members and must match fixed 4-byte word offsets
(`DSP_STEREO_IN_FLAG = 4`, `DRY_GAIN = 10`, …, from `boardrv1.h`). In addition:

* `comSftwrWriteParam(…, long l_offset, long l_val)` type-puns a `long` into a `float` through
  `*(float *)&l_val`. This is undefined behaviour under strict aliasing, and on LP64 big-endian it reads the wrong
  half of the value.
* Audio buffers are passed as `long *lp_data` (`(long *)rp_buf` in `dfxpProcessReal.cpp`).
* The I/O macros read flags with `*(volatile long *)(DSP_STEREO_IN_FLAG)`.

**Measured** with gcc on x86-64 Linux:

```
sizeof(long)=8 sizeof(float)=4
offsetof(dspPlayStructType, dry_gain)=80        (DSP param index 10 expects 40)
offsetof(dspPlayStructType, stereo_in_flag)=32  (index 4 expects 16)
```

So on Linux, macOS, Android-64 and iOS the code compiles (after the fixes above) but runs with **silently wrong
parameters**. Windows x64/ARM64 (LLP64) and 32-bit MCUs/DSPs (ILP32) are not affected, which is why this has
never shown up. The fix is to replace `long` with `int32_t` in every parameter/state struct and in the `com*`
parameter API. Add `static_assert`s on the struct offsets, and replace the type-punning with `memcpy` or a union.

### 2.9 Real-time safety and reentrancy (matters on every platform, more so on embedded)

* **Allocation on the audio thread.** `DfxDsp::setSignalFormat()` is called per buffer from the audio thread. On
  a format change it runs `dfxpBeginProcess` → `comSoftDspLoadAndRun*` → `comSftwrAllocDspMemCPP` (`malloc`/
  `realloc` of about 1.6 MB per channel pair).
* **Registry I/O on the audio thread** (see 2.4).
* **No synchronisation between the control API and `processAudio`.** Setters such as `setEqBandBoostCut` and
  `setEffectValue` recompute biquad coefficients and write kernel parameters directly while the audio thread may
  be reading them. This works in practice on x86 because the writes are 4-byte aligned stores, but it is a data
  race, and a portable engine needs a defined threading contract.
* **Mutable statics in kernels.** `Play32.c` keeps vocal-reduction filter state in file-scope `static` arrays
  (`xv_bs1`, `yv_bs1`, …). These are shared by every `com` handle (front, rear and so on) and by every engine
  instance. The path is currently disabled (vocal reduction is forced off), but it prevents multiple instances.
  The binaural coefficient tables in `BinauralSynProcess.cpp` are non-`const` globals, so they land in RAM rather
  than flash.

### 2.10 Compile probe (evidence)

The pure-DSP sources were compiled with gcc/g++ on Linux x86-64, using `-DDSPSOFT_TARGET
-DPT_DSP_BUILD=PT_DSP_DFX` and an empty `windows.h` stub. The source set was: all `*32` kernels plus `peq8p32`,
`SOS`, `Filt`, `GraphicEq`, `spectrum`, `BinauralSync`, `SurroundSyn`, `realSample` and `Qnt`.

| Step | Result |
|---|---|
| Stub `windows.h` only | **0 / 45** compile. Every file fails in `codedefs.h` on `MessageBoxA`/`MB_OK` (the `NOT_OKAY` macro). |
| Also neutralise `NOT_OKAY`'s MessageBox | **38 / 45** compile. |
| Remaining failures | `spectrum/*.cpp` (6 files): `WPARAM`/`LPARAM` in `spectrum.h`. `GraphicEqInit.cpp`: non-conforming `swprintf` and `CSlout::Message_Wide` in a trace block. |

So the DSP algorithms are one header fix and two small cleanups away from building on Linux. The orchestration
layer (`dfxp`, `COM`, `VALS`, `PRELST`, `PWAV`, `DfxDsp*.cpp`) needs the real work.

### 2.11 Coupling summary by severity

| # | Coupling | Severity for porting | Fix |
|---|---|---|---|
| C1 | `codedefs.h`/`pt_defs.h` include `<windows.h>`; `NOT_OKAY` → `MessageBox` | Blocker (all files) | Make the Windows include `#ifdef _WIN32`; make `NOT_OKAY` a plain constant and route diagnostics through an error-callback hook. |
| C2 | `long`-based parameter/struct ABI | Blocker on LP64; silent corruption | `int32_t` everywhere in the kernel ABI, plus `static_assert` offsets. |
| C3 | Registry persistence in dfxp/DfxDsp (and on the audio thread) | Blocker | Remove it from the engine. Expose state get/set; the host persists it. |
| C4 | Link dependency on audiopassthru (`reg`, `file`, `pstr`, `mth`, `CSlout`) and circular headers | Blocker | Move the few needed `mth`/`pstr` helpers into dsp; replace `CSlout` with a C log callback; delete the `AudioPassthru.h` include. |
| C5 | `std::wstring`/`wchar_t` API, MSVC wide CRT (`_wfopen_s`, 2-arg `swprintf`, `_wtoi`) | Blocker | UTF-8 `char` strings at the boundary, and parse presets from memory buffers. |
| C6 | Win32 typedefs (`BYTE`, `BOOL`, `DWORD`, `WPARAM`, `__int64`, `HWND`) | Easy | `<stdint.h>` types; drop the message-value spectrum helpers. |
| C7 | MSBuild-only build, case-insensitive and backslash includes, duplicate headers | Easy/Medium | CMake with a single include dir, fixed file-name casing, and the duplicate headers deleted. |
| C8 | Windows channel ordering and Windows-silence heuristic | Medium | Pass an explicit channel layout in the format descriptor; make the silence threshold a config value. |
| C9 | Real-time safety and threading contract | Medium | Preallocate in `prepare()`, lock-free parameter hand-off, no I/O in `process()`. |

---

## 3. Proposed interfaces exposed by the DSP

### 3.1 Target layering

```mermaid
flowchart TB
  subgraph Host["Host / platform adapter (per platform, outside the DSP library)"]
    WIN["Windows: DfxDsp C++ wrapper,<br/>registry persistence, WASAPI (audiopassthru)"]
    OTH["Linux/macOS/Android/iOS/MCU:<br/>ALSA, CoreAudio, AAudio, I2S, …"]
  end
  subgraph Engine["fx_engine (portable C99, no OS calls)"]
    API["Engine API: lifecycle, process, params, state, metering"]
    ORCH["Orchestrator (today's dfxp, cleaned)"]
    PRESET["Preset codec (parse/serialise from buffers, UTF-8)"]
  end
  subgraph Core["fx_core (portable C99, header-only deps on libm)"]
    EQ["GraphicEq + SOS + FILT"]
    FX["Aural · Lex · Wide · Dly · Maximizer · Play chain"]
    AN["Spectrum · Binaural"]
    MAP["QNT value mapping"]
  end
  PAL["Platform services (callbacks supplied by host):<br/>log · error · allocator · (optional) clock"]
  Host --> API
  API --> ORCH --> Core
  API --> PRESET
  Engine -.uses.-> PAL
  Core -.uses.-> PAL
```

Rules for the portable layers:

* **C99 ABI** at the boundary (callable from C++, Rust, Swift, JNI and firmware). C++ wrappers stay optional.
* **No OS calls**: no files, registry, threads, clocks or UI. Everything that touches the OS comes through the
  platform-services struct, or is the host's job.
* **The host can own memory**: a "query size, then give me a buffer" pattern, so MCUs can use static arenas.
* **`process()` is real-time safe**: no allocation, no locks, no I/O.

### 3.2 High-level interface list

| # | Interface | Purpose | Replaces / maps from today |
|---|---|---|---|
| I-1 | **Platform services** (`fx_platform_t`) | Host-supplied callbacks: `log(level, msg)`, `on_error(code, file, line)`, optional `alloc/free`, optional `now_ms()` | `CSlout`, `NOT_OKAY`→`MessageBox`, `calloc/realloc` in modules, `time()` |
| I-2 | **Capabilities and memory query** | `fx_engine_query(const fx_config_t*, fx_mem_req_t*)` reports RAM needs for a config (max channels, max sample rate, max block size, enabled-feature mask) | Fixed `DAW_MAX_*`, `DSPS_SOFT_MEM_*` and `SPECTRUM_MAX_*` compile-time sizes |
| I-3 | **Lifecycle** | `fx_engine_create(cfg, platform, mem)`, `fx_engine_destroy`, `fx_engine_reset` (clear delay lines and state) | `DfxDsp()` / `~DfxDsp()`, `dfxpInit`, `dfxpQuit`, `dfxp_ClearBuffersIfSongStart` |
| I-4 | **Stream format / prepare** | `fx_engine_prepare(eng, const fx_format_t*)`: sample rate, channel count, **channel layout**, sample type. Done off the audio thread; all allocation happens here | `setSignalFormat(bps, nch, srate, valid_bits)` (currently called per buffer on the audio thread) |
| I-5 | **Audio processing** | `fx_engine_process(eng, const void* in, void* out, frames)` for interleaved data, plus a planar `float**` variant. Formats: f32, s16, s24-packed, s32. In-place allowed | `processAudio(short*, short*, n, check_dup)` (`short*` used for every format) |
| I-6 | **Parameter control** | `fx_engine_set_param(eng, fx_param_id, float)` and `get_param`, with an enumerated ID space: Power, EQ on, Fidelity, Ambience, Surround, DynamicBoost, Bass, MasterGain, Balance, Normalization, VolumeLeveling, FilterQ, Headphone, Binaural. Thread-safe from one control thread (lock-free hand-off to audio) | `setEffectValue`, `powerOn`, `eqOn`, `setMasterGain`, `setBalance`, … |
| I-7 | **Equalizer control** | `fx_eq_set_num_bands`, `fx_eq_set_band(idx, freq_hz, gain_db)`, `fx_eq_get_band`, `fx_eq_get_band_range`, `fx_eq_get_default_freq` | `setNumBands`, `set/getEqBandFrequency`, `set/getEqBandBoostCut`, `getEqBandFrequencyRange`, `getDefaultEqBandFrequency` |
| I-8 | **State (persistence-agnostic)** | `fx_engine_get_state(eng, buf, size)` / `fx_engine_set_state(…)`: a versioned binary or key-value blob holding all parameters. The host stores it wherever it likes (registry, file, NVS flash) | Registry reads and writes in `dfxpEq`, `dfxpSession` and `DfxDspEq`; `update_from_registry_` |
| I-9 | **Preset codec** | `fx_preset_parse(const char* utf8, size_t, fx_preset_t*)`, `fx_preset_serialize(…)`, `fx_engine_apply_preset`. Buffer-based; the host does file I/O | `loadPreset/savePreset/exportPreset/getPresetInfo(std::wstring path)`, VALS, PRELST |
| I-10 | **Metering and analysis** | `fx_engine_get_spectrum(eng, float* bands, n)` (lock-free snapshot), `fx_engine_get_processed_ms()` | `getSpectrumBandValues`, `getTotalAudioProcessedTime`, `dfxSharedUtil` |
| I-11 | **Version and info** | `fx_version()`, `fx_build_features()` | Hard-coded `product_specific_` |
| I-12 | **Per-module core APIs** (`fx_core`) | Usable on their own without the engine: `fx_geq_*` (graphic EQ), `fx_sos_*`/`fx_filt_*` (biquad design and run), `fx_aural_*`, `fx_reverb_*` (Lex), `fx_wide_*`, `fx_maxi_*` (limiter/maximizer), `fx_delay_*`, `fx_spectrum_*`, `fx_binaural_*`. Each one has `query_mem / init(mem) / set_param / process / reset` | Today's `dsps*Init/dsps*Process32`, `GraphicEq*`, `sos*`, `filt*`, `spectrum*`, `BinauralSyn*` |
| I-13 | **Windows compatibility wrapper** (outside the core) | Keeps today's `class DfxDsp` signature so the GUI and audiopassthru keep working unchanged. It implements registry persistence and wide-string paths on top of I-1…I-10 | `dsp/DfxDsp*.cpp`, `dfxpRegistryStandard.cpp` |

### 3.3 Sketch of the engine header

```c
/* fx_engine.h — portable, C99, no OS includes */
#include <stdint.h>
#include <stddef.h>

typedef struct fx_engine fx_engine_t;

typedef struct {
    void  (*log)(void* user, int level, const char* msg);          /* optional */
    void  (*on_error)(void* user, int code, const char* where);    /* optional */
    void* (*alloc)(void* user, size_t bytes, size_t align);        /* optional if mem supplied */
    void  (*free)(void* user, void* p);
    void*  user;
} fx_platform_t;

typedef enum { FX_FEAT_EQ = 1u<<0, FX_FEAT_FIDELITY = 1u<<1, FX_FEAT_AMBIENCE = 1u<<2,
               FX_FEAT_SURROUND = 1u<<3, FX_FEAT_BASS = 1u<<4, FX_FEAT_DYNBOOST = 1u<<5,
               FX_FEAT_HEADPHONE = 1u<<6, FX_FEAT_BINAURAL = 1u<<7, FX_FEAT_SPECTRUM = 1u<<8 } fx_feature_t;

typedef struct {
    uint32_t max_sample_rate;   /* e.g. 48000 on MCU, 192000 on desktop */
    uint16_t max_channels;      /* 2 on MCU, 8 on desktop */
    uint16_t max_block_frames;  /* e.g. 256 */
    uint32_t features;          /* fx_feature_t mask */
    uint16_t eq_bands;          /* <= 20 */
} fx_config_t;

typedef enum { FX_FMT_F32, FX_FMT_S16, FX_FMT_S24P, FX_FMT_S32 } fx_sample_fmt_t;
typedef struct { uint32_t sample_rate; uint16_t channels; uint32_t channel_mask; fx_sample_fmt_t fmt; } fx_format_t;

typedef enum { FX_P_POWER, FX_P_EQ_ON, FX_P_FIDELITY, FX_P_AMBIENCE, FX_P_SURROUND, FX_P_DYNBOOST,
               FX_P_BASS, FX_P_MASTER_GAIN_DB, FX_P_BALANCE_DB, FX_P_NORMALIZATION_DB,
               FX_P_VOLUME_LEVELING_DB, FX_P_FILTER_Q, FX_P_HEADPHONE, FX_P_BINAURAL, FX_P_COUNT } fx_param_t;

int  fx_engine_query   (const fx_config_t*, size_t* bytes_required);
int  fx_engine_create  (const fx_config_t*, const fx_platform_t*, void* mem, size_t mem_bytes, fx_engine_t**);
void fx_engine_destroy (fx_engine_t*);
int  fx_engine_prepare (fx_engine_t*, const fx_format_t*);              /* non-RT thread */
int  fx_engine_process (fx_engine_t*, const void* in, void* out, uint32_t frames); /* RT-safe */
void fx_engine_reset   (fx_engine_t*);
int  fx_engine_set_param(fx_engine_t*, fx_param_t, float);              /* control thread */
float fx_engine_get_param(const fx_engine_t*, fx_param_t);
int  fx_eq_set_band    (fx_engine_t*, int band, float freq_hz, float gain_db);
int  fx_eq_get_band    (const fx_engine_t*, int band, float* freq_hz, float* gain_db);
int  fx_engine_get_state(const fx_engine_t*, void* buf, size_t* size);
int  fx_engine_set_state(fx_engine_t*, const void* buf, size_t size);
int  fx_engine_get_spectrum(const fx_engine_t*, float* bands, int n);
```

---

## 4. Coupling between the DSP modules

### 4.1 Module inventory (compiled into `DfxDsp.lib` today)

| Module | Path | Files / LOC | Role | Windows-free? |
|---|---|---|---|---|
| DfxDsp | `dsp/DfxDsp*.cpp`, `dsp/u_DfxDsp.h` | 5 / 1 886 | C++ facade, presets, EQ glue, registry | No (registry, `MessageBox`, `std::wstring`, `AudioPassthru.h`) |
| dfxp | `dsp/ptutil/dfxp` | 15 / 6 439 | Orchestrator: format handling, routing, multichannel split, knob mapping, session/registry | No |
| COM | `dsp/ptutil/COM` | 8 / 2 358 | "DSP card" abstraction over the software DSP. Only 7 functions are used (`comInit`, `comFreeUp`, `comSoftDspLoadAndRunNonShared`, `comLongIntWrite`, `comRealWrite`, `comProcessWaveBuffer`, `comMemReInitialize`); EEPROM, password, serial and meter code is legacy | No (`windows.h`, `Sleep`, `conio.h`) |
| comSftwr | `dsp/ptComSftDfx` | 2 / 2 142 | Kernel function table, parameter/state/memory blocks | Almost (`windows.h`, `MessageBoxA` in disabled blocks, `__int64`) |
| Kernels | `dsp/ptechDsp/*` | 14 / 8 614 | Aural, Lex reverb, Wide, Dly8, Maximizer, Peq, Play chain (×2: int16-I/O and float-I/O builds) | **Yes** (only `codedefs.h`) |
| GraphicEq | `dsp/ptutil/DspUtil/GraphicEq` | 6 / 1 146 | N-band graphic EQ, master gain, balance, normalisation, volume leveling | Yes, except the trace `swprintf` |
| SOS | `dsp/ptutil/SOS` | 4 / 1 704 | Cascaded biquad (second-order section) runtime | Yes |
| FILT | `dsp/ptutil/Filt` | 6 / 1 015 | Filter design (biquad, Butterworth, parametric, response) | Yes |
| QNT | `dsp/ptutil/Qnt` | 9 / 2 271 | Value quantisation/mapping tables (UI ↔ DSP parameter curves) | Yes |
| spectrum | `dsp/ptutil/DspUtil/spectrum` | 6 / 1 344 | 10-band analyser for the UI | Yes, except `WPARAM`/`LPARAM` helpers |
| BinauralSyn | `dsp/ptutil/DspUtil/BinauralSync` | 4 / 698 (+ coefficient tables) | HRTF binaural virtualisation (≤ 48 kHz) | Yes |
| SurroundSyn | `dsp/ptutil/DspUtil/SurroundSyn` | 2 / 242 | Allocated in `dfxpInit` but **never processed**: dead | Yes |
| realSample | `dsp/ptutil/realSample` | 1 / 60 | NaN/denormal/clip sanitising | Yes |
| VALS | `dsp/ptutil/VALS` | 6 / 3 556 | Preset file format (read/write) | No (wide file I/O, `conio.h`) |
| PRELST | `dsp/ptutil/PRELST` | 1 / 447 | Preset list (directory scan) | No (`direct.h`, `conio.h`) |
| PWAV | `dsp/ptutil/PWAV` | 4 / 1 762 | WAV file I/O plus 24-bit↔float conversion. Only the 2 conversion functions are used | No (`mmsystem.h`, `HANDLE`) |
| dfxSharedUtil | `dsp/ptutil/dfxSharedUtil` | 1 / 304 | Legacy shared-memory DLL bridge (mostly `#if 0`); stores spectrum and processed time | No |
| *(external)* audiopassthru utils | `audiopassthru/src/{reg,FILE,pstr,MTH,SLOUT}` | — | Registry, files, strings, math helpers, logger | No |

### 4.2 Dependency matrix

These are call-site counts from each module (row) into each provider (column), excluding comments. `AP:` marks
functions implemented in `audiopassthru/`. The source of truth is the `#include` and call graph in the files above.

| From ↓ / To → | dfxp | COM | comSftwr | kernels | GraphicEq | SOS | FILT | QNT | spectrum | Binaural | realSample | VALS | PRELST | PWAV | sharedUtil | AP:reg | AP:slout | AP:pstr | AP:mth | AP:file |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **DfxDsp** | 50 | 5 | | | 21 | | | 38 | 1 | 1 | | 39 | 1 | | 1 | 3 | | | 1 | |
| **dfxp** | — | 197 | | | 9 | | 2 | 81 | 7 | 5 | 2 | | | | 5 | 14 | 42 | 10 | 8 | |
| **COM** | | — | 16 | | | | | | | | | | | 1 | | | 10 | | | |
| **comSftwr** | | | — | fn-table | | | | | | | | | | | | | | | | |
| **kernels** | | | | — (Play → Aural, Lex, Wide, Dly8, Maxi) | | | | | | | | | | | | | | | | |
| **GraphicEq** | | | | | — | 18 | 1 | | | | | | | | | | 2 | | | |
| **SOS** | | | | | | — | | | | | | | | | | | 7 | | | |
| **FILT** | | | | | | 3 | — | | | | | | | | | | | | | |
| **QNT** | | | | | | | 10 | — | | | | | | | | | 25 | | 5 | |
| **spectrum** | | | | | | | | | — | | | | | | | | 2 | | | |
| **Binaural** | | | | | | | | | | — | | | | | | | | | | |
| **realSample** | | | | | | | | | | | — | | | | | | | | | |
| **VALS** | | | | | 18 | | | 8 | | | | — | | | | | 34 | 2 | | 6 |
| **PRELST** | | | | | | | | | | | | 1 | — | | | | 3 | | | |
| **PWAV** | | | | | | | | | | | | | | — | | | 51 | | | |
| **sharedUtil** | | | | | | | | | | | | | | | — | 1 | 1 | | | |

`AP:slout` is the `CSlout` logger. Almost every use is inside `if (trace_mode)` blocks, so it disappears once a
log callback replaces it.

Every DSP module also has a **header-level** dependency on `codedefs.h` and `pt_defs.h` (and through them on
`<windows.h>`). The kernels additionally depend on `boardrv1.h`, `c_dsps.h`, `dutio.h`, `dutcom.h`, `dutinit.h`,
`kerdma.h`, `kerdelay.h` and the per-effect `c_*.h` parameter-layout headers.

### 4.3 Dependency graph

```mermaid
flowchart BT
  subgraph L0["Tier 0 — independent leaf modules (no module deps)"]
    SOS[SOS]
    BIN[BinauralSyn]
    RS[realSample]
    SPEC[spectrum]
    AUR[Aural32]
    LEX[Lex32]
    WID[Wide32]
    DLY[Dly8_32]
    MAX[Maxi32]
    PEQ[Peq32 – unused by DFX]
    SUR[SurroundSyn – dead]
  end
  subgraph L1["Tier 1 — DSP utilities"]
    FILT[FILT] --> SOS
    GEQ[GraphicEq] --> SOS
    GEQ --> FILT
    QNT[QNT] --> FILT
    PLAY[Play32 chain] --> AUR & LEX & WID & DLY & MAX
  end
  subgraph L2["Tier 2 — engine glue"]
    CSW[comSftwr] --> PLAY
    COM[COM] --> CSW
    COM -.->|2 fns| PWAV[PWAV]
  end
  subgraph L3["Tier 3 — orchestration / host"]
    DFXP[dfxp] --> COM & GEQ & QNT & SPEC & BIN & RS & FILT
    DFXP --> SU[dfxSharedUtil]
    VALS[VALS] --> GEQ & QNT
    PRELST[PRELST] --> VALS
    DFXDSP[DfxDsp] --> DFXP & VALS & PRELST & QNT & GEQ
  end
  DFXP -.-> AP[(audiopassthru utils:<br/>reg, file, pstr, mth, CSlout)]
  VALS -.-> AP
  DFXDSP -.-> AP
```

### 4.4 Which modules can work independently

| Module | Independent? | Needs | Notes for a standalone build |
|---|---|---|---|
| **SOS** (biquad runtime) | Yes (Tier 0) | libm | Remove `CSlout` trace calls. |
| **FILT** (filter design) | Yes, with SOS | SOS | Pure math. |
| **GraphicEq** | Yes, with SOS and FILT | SOS, FILT | **The smallest useful product**: EQ, master gain, balance, normalisation and volume leveling in about 4 000 LOC. |
| **Aural32** (Fidelity/Clarity) | Yes | kernel headers | 0 bytes of delay memory. |
| **Maxi32** (Dynamic Boost / limiter) | Yes | kernel headers | 0 bytes of delay memory. Also the safety limiter, so keep it in every profile. |
| **Wide32** (Surround) | Yes | kernel headers | Three 25 ms delay lines. |
| **Lex32** (Ambience reverb) | Yes | kernel headers | The largest RAM user (section 5.3). |
| **Dly8_32** (headphone ambience) | Yes | kernel headers | 1 MB fixed buffer today; only used when headphone mode is on. |
| **Play32** chain | Yes, with the five kernels above | Aural, Lex, Wide, Dly8, Maxi | Also contains the Bass Boost and vocal-reduction filters. `PT_DMX_BUILD` already exists as a reduced build (Aural + Maximizer only). |
| **spectrum** | Yes | — | Remove the `WPARAM`/`LPARAM` helpers. Optional for headless or embedded builds. |
| **BinauralSyn** | Yes | — | Make the coefficient tables `const`. Optional. |
| **realSample** | Yes | — | Trivial. |
| **QNT** | Yes, with FILT | FILT | Builds UI→DSP mapping tables at init (`calloc`). On MCUs these can be generated offline as `const` tables. |
| **comSftwr** | Conditionally | kernels | Needed only as the function table and memory manager. Can shrink to "Play32 only" (the DFX build only ever loads `"ply0"` at 32-bit). |
| **COM** | Only with comSftwr | comSftwr, PWAV(2 fns) | Mostly legacy hardware abstraction. Candidate for removal, with dfxp calling the Play chain directly. |
| **dfxp** | **No** | everything, plus audiopassthru | Must be split: (a) the portable orchestrator (format, routing, knob mapping, chain order) and (b) host concerns (registry, session, shared memory, trial timing). |
| **VALS / PRELST** | **No** (file system, wide CRT) | GraphicEq, QNT, files | Replace with a buffer-based preset codec (I-9). File I/O moves to the host. |
| **PWAV** | **No** (except 2 converters) | Win32 mmio | Keep `pwav24BitToFloat`/`pwavFloatTo24Bit` in the engine's format converter; drop the rest. |
| **dfxSharedUtil** | **No** | registry | Delete. Metering and processed time become engine queries (I-10). |
| **SurroundSyn**, **Peq kernels**, **16-bit kernel variants** | Dead for DFX | — | `SurroundSyn` is never processed. Peq kernels are only referenced from the function table. The `*16` kernels (Aural0, Lex16, Maxi16, Wide16, Dly8, Play16, peq8p) differ from the `*32` ones only by `DSPSOFT_32_BIT` (int16 vs float I/O). DFX always selects the 32-bit variant (`DFXP_DSP_INTERNAL_BIT_WIDTH 32`). Excluding them saves about 4 900 LOC. |

---

## 5. Small-footprint port

### 5.1 Build profiles

| Profile | Modules | Approx. LOC | Effects |
|---|---|---|---|
| **P0 — EQ only** | SOS, FILT, GraphicEq, realSample, engine shim | about 4 100 | 1–20 band EQ, master gain, balance, normalisation, volume leveling |
| **P1 — FxSound core (embedded)** | P0 + Aural32, Wide32, Maxi32, Play32 (bass + chain) + slim comSftwr or direct calls + QNT (or offline `const` tables) | about 10 000–12 000 | EQ + Fidelity + Surround + Bass + Dynamic Boost |
| **P2 — FxSound full (mobile)** | P1 + Lex32 (Ambience) + spectrum | about 13 000 | Adds Ambience and the UI spectrum |
| **P3 — Desktop** | P2 + Dly8_32 (headphone), BinauralSyn, multichannel routing, preset codec | about 16 000 | Today's feature set, minus the Windows host code |

Kernel profiles can be selected by compile-time feature flags (`FX_FEAT_*`) and at run time by the
`features` mask in `fx_config_t`. The existing `PT_DMX_BUILD` switch in `c_dsps.h` shows the original design
already anticipated a reduced kernel set.

### 5.2 Current RAM use (stereo, desktop), measured from the source

| Item | Where | Size | Notes |
|---|---|---|---|
| `dfxp_universal_type::f_samples[16384*8]` | `ptutil/dfxp/u_dfxp.h:187` | 512 KB | **Never referenced**: dead memory. |
| `dfxpHdlType::r_samples[]` + `r_samples_reordered[]` | `u_dfxp.h:231-232` | 2 × 512 KB | Sized for 16 384 frames × 8 channels. |
| `comSftwrHdlType::dsp_params[] + dsp_state[]` | `ptComSftDfx/u_comSftwr.h` | 80 KB × **5 handles** = 400 KB | All five `com` handles (front, rear, side, center, sub) are created even for stereo, each sized for 64 processors × 128 params. |
| Play chain delay memory | `DSPS_SOFT_MEM_PLAY_LENGTH` in `c_dsps.h` | about 1.56 MB per loaded handle; stereo loads front **and** rear, so about 3.1 MB | Lex sized for 96 kHz (about 548 KB), Wide (about 28 KB), and **Dly8 fixed at 1 MB** (headphone only). |
| Spectrum band delay buffers | `u_spectrum.h:81` | 300 KB | Sized for 5 s of delay at 192 kHz. |
| Binaural tables + history | `BinauralSynProcess.cpp`, `u_BinauralSyn.h` | about 18 KB | Tables are non-`const`, so they sit in RAM. |
| **Total** | | **about 5.4 MB** | |

### 5.3 Estimated RAM for an embedded P1/P2 build (48 kHz, stereo, 256-frame blocks)

These are estimates derived from the same size formulas, scaled to the configured maximums rather than the
compile-time maximums:

| Item | Size |
|---|---|
| I/O work buffers (256 × 2 × float, ×2) | about 4 KB |
| Play chain params/state (6 sub-kernels × (256 params + 64 state) floats) | about 8 KB |
| Wide delay (25.1 ms × 3 lines @ 48 kHz) | about 14 KB |
| GraphicEq / SOS state (≤ 20 bands × 2 ch) | < 2 KB |
| QNT tables (if kept in RAM; 0 if `const` in flash) | a few KB |
| **P1 total** | **about 30 KB** |
| + Lex reverb (Ambience) at 48 kHz: 2·8193 + 1.5·0.86·48000 floats | + about 306 KB |
| + Dly8 headphone, if sized to the delay actually needed instead of the fixed 262 144 floats | + tens of KB (to be measured) |

Ambience is the only effect that does not fit a small MCU. Options are a reduced room size, 16-bit delay storage,
or excluding it from the embedded profile.

### 5.4 CPU / numeric considerations for embedded

* All processing is single-precision `float` (`realtype`). The `*16` kernels are **not** fixed-point; they only
  change the I/O sample format. So the target needs an FPU (Cortex-M4F/M7/M33F, Cortex-A, Hexagon, SHARC, …).
  A no-FPU target would need a fixed-point rewrite.
* Some per-sample code calls `fabs`, `log10` and `sqrt` and uses `double` (`Maxi32.c`, `SosProcess.cpp`). On a
  single-precision FPU, double math is emulated in software. Audit the inner loops and use the `f`-suffixed
  functions (`fabsf`, `log10f`).
* Denormal protection uses additive bias constants (`DSP_DENORM_BIAS` in `boardrv1.h`). Keep this, or use FTZ/DAZ
  where the platform supports it.
* `processAudio` splits blocks larger than `DAW_MAX_BUFFER_SIZE` (16 384). With a configurable `max_block_frames`
  that constant, and the buffers sized from it, become runtime values.

---

## 6. Suggested order of work

1. **Header and build hygiene** (C1, C6, C7). Guard `<windows.h>` with `_WIN32`, make `NOT_OKAY` a constant,
   switch to `<stdint.h>` types, fix include casing and backslashes, delete the duplicate headers in
   `audiopassthru/include` vs `dsp/ptutil/include`, and add a CMake build for the Tier 0/1 modules. Add a Linux CI
   job that compiles them. *(Low risk; per the section 2.10 probe, this alone gets 38/45 core files building.)*
2. **Fix the kernel ABI for LP64** (C2). Use `int32_t` in the `c_*.h` parameter structs and the `com*` APIs, add
   `static_assert` offsets, and replace type-punning with `memcpy`. Verify bit-exact output against the current
   Windows build with a WAV-in/WAV-out regression harness. A host-side harness exists conceptually in
   `docs/DSP_TUTORIAL.md`.
3. **Platform-services struct** (I-1). Replace `CSlout` with a C log callback and route `NOT_OKAY` diagnostics
   through `on_error`. This removes the audiopassthru link dependency for logging.
4. **Pull persistence out of the engine** (C3). Drop registry calls from `dfxp*`/`DfxDsp*`, add
   `get_state/set_state` (I-8), and move the registry code into the Windows wrapper (I-13). This also removes the
   registry read from `processAudio`.
5. **Split dfxp.** Keep format handling, routing and the chain in the portable engine; move session, trial time,
   shared memory, vendor/product identity and the Windows silence heuristic to the host.
6. **New C API** (I-2 … I-10) with the existing `DfxDsp` class reimplemented on top of it. Remove the
   `AudioPassthru.h` include from `u_DfxDsp.h` to break the circular dependency.
7. **Preset codec** from buffers, in UTF-8 (I-9), replacing the VALS/PRELST file and wide-CRT code.
8. **Real-time hardening** (C9). Allocate in `prepare`, use a lock-free parameter queue, and remove the statics
   in `Play32.c`.
9. **Footprint work.** Remove `f_samples`, size buffers from `fx_config_t`, create only the `com` handles needed,
   size Dly8 to the delay it actually uses, make tables `const`, and drop the dead modules (SurroundSyn, Peq,
   `*16` kernels, most of COM, PWAV, dfxSharedUtil).

Per `CLAUDE.md`, every change under `dsp/` is higher-risk: audio quality and real-time behaviour change directly.
Each step above should land with an output-equivalence test against the current build (null test on a fixed set
of input files for every preset), and should be flagged for human review before merge.
