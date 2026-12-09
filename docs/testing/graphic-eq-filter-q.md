# Graphic EQ Filter Q regression check

Regression coverage for upstream issue [#724](https://github.com/fxsound2/fxsound-app/issues/724).

## Reproduction / expected result

1. Build RGSound on Windows and start audio at 48 kHz with the 31-band graphic EQ enabled.
2. Set a few bands to non-zero gain so the filter curve is observable.
3. Change Filter Q successively to `1.0x`, `1.5x`, `2.0x`, and `2.5x`.
4. Inspect the EQ response after each change (or compare the output of a fixed test signal).

Each response must correspond to the value just selected. In particular, the sequence must not show `1.0x` after selecting `1.5x`, then `1.5x` after selecting `2.0x`.

`GraphicEqReSetAllBandFreqs()` sets each band's frequency before deriving the new Q, so those frequency updates initially make coefficients from the old Q. It now recalculates all band coefficients immediately after updating Q. Verify this on Windows against the native DSP build before release; the Linux workspace cannot run the Windows audio driver or Visual Studio project.
