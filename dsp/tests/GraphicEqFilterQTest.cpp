// From the repository root in an x64 Native Tools prompt after building both Release libraries
// cl /EHsc /MT /I dsp\ptutil\include dsp\tests\GraphicEqFilterQTest.cpp ^
//    lib\Release-x64\DfxDsp.lib lib\Release-x64\audiopassthru.lib user32.lib advapi32.lib shell32.lib
// GraphicEqFilterQTest.exe
#include "filt.h"
#include "../ptutil/DspUtil/GraphicEq/u_GraphicEq.h"
#include <cstdio>

static bool checkFilterQ(PT_HANDLE* eq, int band, float base_q, float gain)
{
	const auto* handle = reinterpret_cast<const GraphicEqHdlType*>(eq);
	if (GraphicEqSetBandBoostCut(eq, band, gain) != OKAY)
		return false;

	const float multipliers[] = { 1.5f, 2.0f, 2.5f, 1.0f };
	for (float multiplier : multipliers)
	{
		GraphicEqSetFilterQ(eq, multiplier);

		// Inspect the active section before a sample rate change can refresh it.
		float b0, b1, b2, a1, a2, old_a1, old_a2;
		int type, active;
		if (sosGetSection(handle->sos_hdl, band - 1, &b0, &b1, &b2, &a1, &a2,
			&old_a1, &old_a2, &type, &active) != OKAY)
			return false;

		filt2ndOrderBoostCutShelfFilterType expected = {};
		expected.r_samp_freq = handle->sampling_freq;
		expected.r_center_freq = 1000.0f;
		expected.boost = gain;
		expected.Q = base_q * multiplier;
		if (filtCalcParametric(&expected) != OKAY || !active ||
			b0 != expected.b0 || b1 != expected.b1 || b2 != expected.b2 ||
			a1 != expected.a1 || a2 != expected.a2)
		{
			std::fprintf(stderr, "Incorrect coefficients for %d bands at %.1fx Q, %+.1f dB\n",
				handle->num_bands, multiplier, gain);
			return false;
		}
	}
	return true;
}

static bool checkLayout(int bands, int band, float base_q)
{
	PT_HANDLE* eq = nullptr;
	if (GraphicEqNew(&eq, bands, 0, nullptr) != OKAY)
		return false;

	const bool passed = checkFilterQ(eq, band, base_q, 6.0f) && checkFilterQ(eq, band, base_q, -6.0f);
	return GraphicEqFreeUp(&eq) == OKAY && passed;
}

int main()
{
	// The 1 kHz band and nominal Q for each layout in GraphicEqReSetAllBandFreqs.
	return checkLayout(31, 18, 4.33336544f) && checkLayout(15, 9, 2.14757848f) ? 0 : 1;
}
