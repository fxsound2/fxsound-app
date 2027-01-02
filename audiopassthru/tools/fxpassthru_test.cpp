/*
 * fxpassthru_test: exercises the Linux AudioPassthru without the GUI or DfxDsp.
 *
 *   fxpassthru_test list                  list playback devices as the GUI would see them
 *   fxpassthru_test run [seconds] [dev]   create the FxSound sink, make it the default, pass audio
 *                                         through (optionally to node name <dev>) for N seconds
 *                                         (default 20), then restore the previous default
 *
 * DfxDsp is not linked: audio is passed through unprocessed. The stub definitions below only
 * satisfy the linker and are never called because no DSP module is registered.
 */
#include "AudioPassthru.h"
#include "DfxDsp.h"

#include <chrono>
#include <clocale>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

int DfxDsp::setSignalFormat(int, int, int, int) { std::abort(); }
int DfxDsp::processAudio(short int*, short int*, int, int) { std::abort(); }

namespace
{
	volatile std::sig_atomic_t g_stop = 0;
	void onSignal(int) { g_stop = 1; }

	std::string narrow(const std::wstring& w)
	{
		std::string s;
		for (wchar_t c : w)
			s.push_back(c < 0x80 ? static_cast<char>(c) : '?');
		return s;
	}

	void printDevices(AudioPassthru& ap)
	{
		for (const auto& d : ap.getSoundDevices(false))
		{
			std::printf("%-3s %-3s %-3s %-3s  %-11s %dch  %-45ls  %s\n",
				d.isRealDevice ? "R" : "-",
				d.isDFXDevice ? "FX" : "-",
				d.isDefaultDevice ? "DEF" : "-",
				d.isTargetedRealPlaybackDevice ? "TGT" : "-",
				narrow(d.deviceFormFactor).c_str(), d.deviceNumChannel,
				d.deviceFriendlyName.c_str(), narrow(d.pwszID).c_str());
		}
	}

	struct PrintCallback : AudioPassthruCallback
	{
		void onSoundDeviceChange(bool processing) override
		{
			std::printf("[callback] onSoundDeviceChange(processing=%s)\n", processing ? "true" : "false");
		}
	};
}

int main(int argc, char** argv)
{
	std::setlocale(LC_ALL, ""); // print UTF-8 device names correctly
	const char* cmd = argc > 1 ? argv[1] : "list";

	AudioPassthru ap;
	if (ap.init() != 0)
	{
		std::fprintf(stderr, "init() failed: is PipeWire running?\n");
		return 1;
	}

	if (std::strcmp(cmd, "list") == 0)
	{
		std::printf("R=real FX=FxSound sink DEF=default TGT=target\n");
		printDevices(ap);
		return 0;
	}

	if (std::strcmp(cmd, "run") != 0)
	{
		std::fprintf(stderr, "usage: %s list | run [seconds] [device-node-name]\n", argv[0]);
		return 2;
	}

	int seconds = argc > 2 ? std::atoi(argv[2]) : 20;
	PrintCallback cb;
	ap.registerCallback(&cb);

	if (argc > 3)
	{
		for (const auto& d : ap.getSoundDevices())
		{
			if (narrow(d.pwszID) == argv[3])
				ap.setAsPlaybackDevice(d);
		}
	}

	std::signal(SIGINT, onSignal);
	std::signal(SIGTERM, onSignal);

	auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
	int ticks = 0;
	while (!g_stop && std::chrono::steady_clock::now() < end)
	{
		int r = ap.processTimer(); // the GUI calls this every 100 ms while FxSound is on
		if (ticks % 50 == 0)
		{
			std::printf("--- t=%ds processTimer=%d available=%d\n", ticks / 10, r, ap.isPlaybackDeviceAvailable());
			printDevices(ap);
		}
		if (ap.checkDeviceChanges())
			std::printf("[poll] device list changed\n");
		++ticks;
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}

	std::printf("restoring default playback device\n");
	ap.restoreDefaultPlaybackDevice();
	return 0;
}
