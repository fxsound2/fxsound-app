# Enhanced Voice Clarity toggle check

1. Start RGSound with audio processing enabled and open the effects controls.
2. Toggle **Voice+** on. If Clarity was at zero, the toggle sets a moderate starting level; if it already had a non-zero value, that level is preserved.
3. Listen to speech, then toggle **Voice+** off and on. Off must bypass the Clarity DSP stage without resetting its level; on must restore the effect immediately.
4. Change the preset, save a user preset with the toggle on, and reload it. Verify the Clarity bypass state follows the preset.
5. With Voice+ off, verify the Clarity slider is disabled. With it on, verify the slider can adjust the effect.

This uses the DSP engine's existing Fidelity/Clarity bypass control; it does not add a separate speech-recognition or noise-cancellation stage. Complete this check on Windows with the signed virtual driver before distributing a build.
