/*
FxSound
Copyright (C) 2025  FxSound LLC

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Affero General Public License for more details.

You should have received a copy of the GNU Affero General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/
/*
*  Public defines for the AudioPassthru class
*/

#ifndef _AUDIOPASSTHRU_H_
#define _AUDIOPASSTHRU_H_ 

#if defined(_WIN32)
#include <Windows.h>
#include <Mmdeviceapi.h>
#else
// Linux/PipeWire backend: no COM objects. Keep the same struct layout so the GUI is unchanged.
typedef void IMMDevice;
typedef wchar_t WCHAR;
#endif
#include <string>
#include <vector> 
#include <string>
#include "DfxDsp.h"

struct SoundDevice {
	IMMDevice *pAllDevices = NULL; // Object pointers for each device.
	bool isCaptureDevice = false;
	bool isPlaybackDevice = false;
	bool isTargetedRealPlaybackDevice = false;
	bool isRealDevice = false;
	bool isDFXDevice = false;
	bool isUserSelectedPlaybackDevice = false;
	bool isDefaultDevice = false;
    bool isActive = false;

	std::wstring pwszID; // For the GUID ID strings for each device, all devices combined.
	std::wstring pwszIDRealDevices; // For the GUID ID strings for each real playback device.
	WCHAR pwszIDPreviousRealDevices[512]; // To detect when a new devices is added.

	std::wstring deviceFriendlyName;  // Friendly name, ie "DFX Audio Enhancer 10.5", all devices.
	std::wstring deviceDescription;  // Descriptive name, ie "Speakers", all devices.
	std::wstring deviceFriendlyNameRealDevices;  // Friendly names, just the real devices.
	std::wstring deviceDescriptionRealDevices;  // Descriptive names, just the real devices.
	std::wstring deviceFormFactor;  // Form factor type string, eg "HDMI", "Speakers", etc.
	int deviceNumChannel; // Number of channels for all devices.
};

class AudioPassthruCallback
{
public:
	// processing is true when called from AudioPassthru::processTimer(), on the thread that calls it.
	// It is false for a Windows device notification, on a Windows thread: do not call AudioPassthru from
	// there or wait for another thread, only pass the notification on to the thread that uses AudioPassthru.
	virtual void onSoundDeviceChange(bool processing) = 0;

	// Diagnostics about starting and stopping audio processing (which device setup call failed, its
	// HRESULT, the devices and stream formats in use), meant for the application log file.
	// Called on the thread that calls AudioPassthru::processTimer(). Optional: does nothing by default.
	virtual void onLogMessage(const std::wstring& message) { (void)message; }
};

class AudioPassthruPrivate;
// Not thread safe: call all methods from the same thread.
class AudioPassthru
{
public:
	AudioPassthru();
	~AudioPassthru();
	int init();
	void mute(bool mute);
	std::vector<SoundDevice> getSoundDevices(bool active_devices = true);
	int setBufferLength(int i_buffer_length_msecs);
	int processTimer();
	void setDspProcessingModule(DfxDsp* pDspProcessingModule);
	void setAsPlaybackDevice(const SoundDevice sound_device);
	void registerCallback(AudioPassthruCallback *callback);
    bool isPlaybackDeviceAvailable();
	bool checkDeviceChanges();
	void restoreDefaultPlaybackDevice();

private:
	AudioPassthruPrivate *data_;
};

#endif
