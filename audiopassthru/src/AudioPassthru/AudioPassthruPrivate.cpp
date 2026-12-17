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

//#include "stdafx.h"
#include "u_AudioPassthru.h"
#include "sndDevices.h"

#define DFXG_SND_SERVER_KILL_THREAD_TIMEOUT_MSECS		  3000
#define DFXG_SND_SERVER_KILL_THREAD_WAIT_PER_LOOP_MSECS   50
#define DFXG_TRUNCATED_DRIVER_TEXT_LENGTH			      50

// See https://stackoverflow.com/questions/6472948/converting-member-function-pointer-to-timerproc
//std::map<UINT_PTR, AudioPassthru*> AudioPassthru::m_AudioPassthruClassMap;  //definition

// According to Paul's note, sndDevice handle must be declared statically.
// He didn't explain fully why (something to do with device event callbacks) 
// but without doing this I was getting access violiation excpeiotn in MMDevApi.dll so 
// there is some truth to it.
sndDevicesHdlType AudioPassthruPrivate::s_sndDevices_;
AudioPassthruCallback* AudioPassthruPrivate::s_callback_ = nullptr;

// ---------------------------------------------------------------------------------------------
// Diagnostics log helpers.
// These turn the sndDevices status codes, the last failed Windows audio call and the current
// devices and formats into text for the application log, so a report of "FxSound is unable to
// play processed audio" can say which call failed and with which HRESULT.
// They run on the processTimer() thread only, never on the real-time processing thread.
// ---------------------------------------------------------------------------------------------
namespace
{
	const wchar_t* hresultName(HRESULT hr)
	{
		switch (hr)
		{
		case S_OK: return L"S_OK";
		case S_FALSE: return L"S_FALSE";
		case E_FAIL: return L"E_FAIL";
		case E_INVALIDARG: return L"E_INVALIDARG";
		case E_POINTER: return L"E_POINTER";
		case E_OUTOFMEMORY: return L"E_OUTOFMEMORY";
		case E_NOINTERFACE: return L"E_NOINTERFACE";
		case E_ACCESSDENIED: return L"E_ACCESSDENIED";
		case E_NOTIMPL: return L"E_NOTIMPL";
		case E_UNEXPECTED: return L"E_UNEXPECTED";
		case CO_E_NOTINITIALIZED: return L"CO_E_NOTINITIALIZED";
		case REGDB_E_CLASSNOTREG: return L"REGDB_E_CLASSNOTREG";
		case (HRESULT)0x80070490L: return L"HRESULT_FROM_WIN32(ERROR_NOT_FOUND)";
		case AUDCLNT_E_NOT_INITIALIZED: return L"AUDCLNT_E_NOT_INITIALIZED";
		case AUDCLNT_E_ALREADY_INITIALIZED: return L"AUDCLNT_E_ALREADY_INITIALIZED";
		case AUDCLNT_E_WRONG_ENDPOINT_TYPE: return L"AUDCLNT_E_WRONG_ENDPOINT_TYPE";
		case AUDCLNT_E_DEVICE_INVALIDATED: return L"AUDCLNT_E_DEVICE_INVALIDATED";
		case AUDCLNT_E_NOT_STOPPED: return L"AUDCLNT_E_NOT_STOPPED";
		case AUDCLNT_E_BUFFER_TOO_LARGE: return L"AUDCLNT_E_BUFFER_TOO_LARGE";
		case AUDCLNT_E_OUT_OF_ORDER: return L"AUDCLNT_E_OUT_OF_ORDER";
		case AUDCLNT_E_UNSUPPORTED_FORMAT: return L"AUDCLNT_E_UNSUPPORTED_FORMAT";
		case AUDCLNT_E_INVALID_SIZE: return L"AUDCLNT_E_INVALID_SIZE";
		case AUDCLNT_E_DEVICE_IN_USE: return L"AUDCLNT_E_DEVICE_IN_USE";
		case AUDCLNT_E_BUFFER_OPERATION_PENDING: return L"AUDCLNT_E_BUFFER_OPERATION_PENDING";
		case AUDCLNT_E_THREAD_NOT_REGISTERED: return L"AUDCLNT_E_THREAD_NOT_REGISTERED";
		case AUDCLNT_E_EXCLUSIVE_MODE_NOT_ALLOWED: return L"AUDCLNT_E_EXCLUSIVE_MODE_NOT_ALLOWED";
		case AUDCLNT_E_ENDPOINT_CREATE_FAILED: return L"AUDCLNT_E_ENDPOINT_CREATE_FAILED";
		case AUDCLNT_E_SERVICE_NOT_RUNNING: return L"AUDCLNT_E_SERVICE_NOT_RUNNING";
		case AUDCLNT_E_EVENTHANDLE_NOT_EXPECTED: return L"AUDCLNT_E_EVENTHANDLE_NOT_EXPECTED";
		case AUDCLNT_E_EXCLUSIVE_MODE_ONLY: return L"AUDCLNT_E_EXCLUSIVE_MODE_ONLY";
		case AUDCLNT_E_BUFDURATION_PERIOD_NOT_EQUAL: return L"AUDCLNT_E_BUFDURATION_PERIOD_NOT_EQUAL";
		case AUDCLNT_E_EVENTHANDLE_NOT_SET: return L"AUDCLNT_E_EVENTHANDLE_NOT_SET";
		case AUDCLNT_E_INCORRECT_BUFFER_SIZE: return L"AUDCLNT_E_INCORRECT_BUFFER_SIZE";
		case AUDCLNT_E_BUFFER_SIZE_ERROR: return L"AUDCLNT_E_BUFFER_SIZE_ERROR";
		case AUDCLNT_E_CPUUSAGE_EXCEEDED: return L"AUDCLNT_E_CPUUSAGE_EXCEEDED";
		case AUDCLNT_E_BUFFER_ERROR: return L"AUDCLNT_E_BUFFER_ERROR";
		case AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED: return L"AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED";
		case AUDCLNT_E_INVALID_DEVICE_PERIOD: return L"AUDCLNT_E_INVALID_DEVICE_PERIOD";
		case AUDCLNT_S_BUFFER_EMPTY: return L"AUDCLNT_S_BUFFER_EMPTY";
		case AUDCLNT_S_THREAD_ALREADY_REGISTERED: return L"AUDCLNT_S_THREAD_ALREADY_REGISTERED";
		case AUDCLNT_S_POSITION_STALLED: return L"AUDCLNT_S_POSITION_STALLED";
		default: return nullptr;
		}
	}

	// "0x88890004 AUDCLNT_E_DEVICE_INVALIDATED", plus the Windows message text when Windows has one.
	std::wstring describeHresult(HRESULT hr)
	{
		wchar_t text[64];
		swprintf(text, 64, L"0x%08X", (unsigned int)hr);
		std::wstring description(text);

		const wchar_t* name = hresultName(hr);
		if (name != nullptr)
		{
			description += L" ";
			description += name;
		}

		wchar_t* system_text = nullptr;
		DWORD length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
			NULL, (DWORD)hr, 0, (LPWSTR)&system_text, 0, NULL);
		if (length > 0 && system_text != nullptr)
		{
			std::wstring message(system_text, length);
			while (!message.empty() && (message.back() == L'\r' || message.back() == L'\n' || message.back() == L' ' || message.back() == L'.'))
				message.pop_back();
			if (!message.empty())
				description += L" (" + message + L")";
		}
		if (system_text != nullptr)
			LocalFree(system_text);

		return description;
	}

	const wchar_t* statusName(int status)
	{
		switch (status)
		{
		case SND_DEVICES_DEVICE_OPERATION_COMPLETED: return L"DEVICE_OPERATION_COMPLETED";
		case SND_DEVICES_GENERIC_FAILURE: return L"GENERIC_FAILURE";
		case SND_DEVICES_DEVICE_NOT_PRESENT: return L"DEVICE_NOT_PRESENT";
		case SND_DEVICES_PROPERTY_SET_FAILED: return L"PROPERTY_SET_FAILED";
		case SND_DEVICES_RULES_NOT_POSSIBLE: return L"RULES_NOT_POSSIBLE";
		case SND_DEVICES_INSTANCE_CREATE_FAILED: return L"INSTANCE_CREATE_FAILED";
		case SND_DEVICES_ENUMERATE_FAILED: return L"ENUMERATE_FAILED";
		case SND_DEVICES_REGISTER_FAILED: return L"REGISTER_FAILED";
		case SND_DEVICES_GETCOUNT_FAILED: return L"GETCOUNT_FAILED";
		case SND_DEVICES_GETID_FAILED: return L"GETID_FAILED";
		case SND_DEVICES_GET_PADDING_FAILED: return L"GET_PADDING_FAILED";
		case SND_DEVICES_GET_BUFFER_FAILED: return L"GET_BUFFER_FAILED";
		case SND_DEVICES_RELEASE_BUFFER_FAILED: return L"RELEASE_BUFFER_FAILED";
		case SND_DEVICES_NULL_CAPTURE_CLIENT: return L"NULL_CAPTURE_CLIENT";
		case SND_DEVICES_NULL_PLAYBACK_CLIENT: return L"NULL_PLAYBACK_CLIENT";
		case SND_DEVICES_NULL_LOOPBACK_CLIENT: return L"NULL_LOOPBACK_CLIENT";
		case SND_DEVICES_PLAYBACK_RENDER_FAILED: return L"PLAYBACK_RENDER_FAILED";
		case SND_DEVICES_DEVICE_ACTIVATION_FAILED: return L"DEVICE_ACTIVATION_FAILED";
		case SND_DEVICES_DEVICE_GET_FORMAT_FAILED: return L"DEVICE_GET_FORMAT_FAILED";
		case SND_DEVICES_DEVICE_SET_FORMAT_FAILED: return L"DEVICE_SET_FORMAT_FAILED";
		case SND_DEVICES_DEVICE_INIT_PROP_FAILED: return L"DEVICE_INIT_PROP_FAILED";
		case SND_DEVICES_CAPTURE_DEVICE_IS_NULL: return L"CAPTURE_DEVICE_IS_NULL";
		case SND_DEVICES_SET_MASTER_VOLUME_FAILED: return L"SET_MASTER_VOLUME_FAILED";
		case SND_DEVICES_GET_MASTER_VOLUME_FAILED: return L"GET_MASTER_VOLUME_FAILED";
		case SND_DEVICES_NULL_VOLUME_ENDPOINT: return L"NULL_VOLUME_ENDPOINT";
		case SND_DEVICES_SET_MUTE_FAILED: return L"SET_MUTE_FAILED";
		case SND_DEVICES_NULL_CAPTURE_DEVICE: return L"NULL_CAPTURE_DEVICE";
		case SND_DEVICES_NULL_PLAYBACK_DEVICE: return L"NULL_PLAYBACK_DEVICE";
		case SND_DEVICES_GET_SERVICE_FAILED: return L"GET_SERVICE_FAILED";
		case SND_DEVICES_AUDIO_CLIENT_INIT_FAILED: return L"AUDIO_CLIENT_INIT_FAILED";
		case SND_DEVICES_NO_VALID_PLAYBACK_DEVICE: return L"NO_VALID_PLAYBACK_DEVICE";
		case SND_DEVICES_ASK_USER_SELECT_PLAYBACK_DEVICE: return L"ASK_USER_SELECT_PLAYBACK_DEVICE";
		case SND_DEVICES_CAPTURE_ERROR: return L"CAPTURE_ERROR";
		case SND_DEVICES_PLAYBACK_ERROR: return L"PLAYBACK_ERROR";
		case SND_DEVICES_CAPTURE_FORCED_EXIT: return L"CAPTURE_FORCED_EXIT";
		default: return L"see sndDevices.h";
		}
	}

	std::wstring describeStatus(int status)
	{
		wchar_t text[96];
		swprintf(text, 96, L"%d %s", status, statusName(status));
		return text;
	}

	// The part of a stream format that matters here. Only the WAVEFORMATEX part is kept by sndDevices,
	// so an extensible format shows as tag 0xFFFE without its subformat.
	std::wstring describeFormat(const WAVEFORMATEX& wfx)
	{
		if (wfx.nSamplesPerSec == 0)
			return L"not read";

		wchar_t text[128];
		swprintf(text, 128, L"%u Hz, %u ch, %u bit, tag 0x%04X", (unsigned int)wfx.nSamplesPerSec, (unsigned int)wfx.nChannels,
			(unsigned int)wfx.wBitsPerSample, (unsigned int)wfx.wFormatTag);
		return text;
	}

	std::wstring describeDevice(const sndDevicesHdlType& sndDevices, int device_num)
	{
		if (device_num < 0 || device_num >= SND_DEVICES_MAX_NUM_DEVICES || device_num >= sndDevices.totalNumDevices)
			return L"none";

		wchar_t text[32];
		swprintf(text, 32, L" (device %d)", device_num);
		return L"\"" + std::wstring(sndDevices.deviceFriendlyName[device_num]) + L"\"" + text;
	}

	std::wstring timestamp()
	{
		SYSTEMTIME time;
		GetLocalTime(&time);

		wchar_t text[64];
		swprintf(text, 64, L"%04u-%02u-%02u %02u:%02u:%02u.%03u", time.wYear, time.wMonth, time.wDay,
			time.wHour, time.wMinute, time.wSecond, time.wMilliseconds);
		return text;
	}
}

AudioPassthruPrivate::AudioPassthruPrivate()
{
	hp_sndDevices_ = (PT_HANDLE *)&(s_sndDevices_);
	//hp_sndDevices_ = hp_sndDevices;
	hProcessingThread_ = NULL;
	ProcessingThreadID_ = (DWORD)0;
	i_kill_processing_thread_ = IS_FALSE;
	swprintf(wcp_playback_device_guid_, PT_MAX_GENERIC_STRLEN, L"");
	b_no_valid_snd_device_dialog_shown_ = false;
	debug_ = IS_TRUE;
	thread_exit_result_ = SND_DEVICES_CAPTURE_PLAYBACK_SUCCESS;
}

AudioPassthruPrivate::~AudioPassthruPrivate()
{
	int i_result_flag;
	int i_timed_out;

	if (hp_sndDevices_ == NULL)
		return;

	/* If the processing thread is running, kill it */
	if (killProcessingThread(&i_timed_out) != OKAY)
		return;

	/* If the killing of processing attempt timed out, then we can't do anything else */
	if (i_timed_out)
		return;

	/* Disable volume callbacks before switching devices to prevent the DFX driver's
	   volume state reset from propagating to the real speakers during shutdown. */
	s_sndDevices_.ignoreVolumeCallbacks = TRUE;

	/* Change the default soundcard to not be the DFX virtual one but instead the proper real one */
	if (sndDevicesRestoreDefaultDevice(hp_sndDevices_, &i_result_flag) != OKAY)
		return;

	/*
	* Disable the virtual soundcard
	* NOTE: FOR NOW WE DON'T DO THE DISABLE BECAUSE THIS CAN CAUSE PROBLEMS
	*/
	/*
	if (sndDevicesSetDeviceEnabledStatus(cast_handle->snd_server.hp_sndDevices,
	SND_DEVICES_VIRTUAL_PLAYBACK_DFX, FALSE,  &i_result_flag) != OKAY)
	return(NOT_OKAY);
	*/

	/* Free the data allocated inside the sndDevices_hdl (NOTE: Does not free up structure) */
	if (sndDevicesFree(hp_sndDevices_) != OKAY)
		return;

	hp_sndDevices_ = NULL;
}

int AudioPassthruPrivate::init()
{
	int status_flag;
	
	/* Initialize the handle */
	if (sndDevicesInit(this->hp_sndDevices_, NULL, SND_DEVICES_INIT_FOR_PROCESSING, debug_, &status_flag) != OKAY)
		return(NOT_OKAY);

	s_sndDevices_.deviceChangeCallback = onDeviceChange;

	if (status_flag != SND_DEVICES_DEVICE_OPERATION_COMPLETED)
	{
		// Its possible that the audio system was in transition and returned a not ready status that caused us to arrive here.
		// The timer will force a call to sndDevicesReInit on first play attempt so there is no need to call it here, this section should only deal with fatal errors.
		if (debug_)
		{
			//swprintf(cast_handle->wcp_msg1, 2048, L"dfxg_SndServerInit(): sndDevicesInit failed, status_flag = %d", status_flag);
			//(cast_handle->slout1)->Message_Wide(FIRST_LINE, cast_handle->wcp_msg1);
		}

		// Fatal errors.
		if (status_flag == SND_DEVICES_MP3_DLL_LOAD_FAILED)
		{
			// We were unable to load the MP3 decoding dll (only applies to MR), in addition to putting trace statement here we may want to add message box to user here.
		}
	}

	/* Initialize code for fixing the case of HDMI monitors being plugged in */
	//if (dfxg_SndServerHdmiFixInit(hp_dfxg) != OKAY)
		//return(NOT_OKAY);

	//pDspProcessingModule_->init();

	return(OKAY);
}

void AudioPassthruPrivate::setDspProcessingModule(DfxDsp* p_dfx_dsp)
{
	p_dfx_dsp_ = p_dfx_dsp;
}


std::vector<SoundDevice> AudioPassthruPrivate::getSoundDevices(bool active_devices)
{
	if (checkDeviceChanges())
	{
		sndDevices_GetAll(hp_sndDevices_, &(s_sndDevices_.totalNumDevices));
	}

	sndDeviceHandleToSoundDevices(active_devices);
	return sound_devices_;
}

int AudioPassthruPrivate::sndDeviceHandleToSoundDevices(bool active_devices)
{
	int i_resultFlag;
	wchar_t wcp_user_seleted_playback_device_guid[PT_MAX_GENERIC_STRLEN];
	wchar_t wcp_targeted_real_playback_device_guid[PT_MAX_GENERIC_STRLEN];
	wchar_t wcp_capture_device_guid[PT_MAX_GENERIC_STRLEN];
	wchar_t wcp_dfx_device_guid[PT_MAX_GENERIC_STRLEN];
	wchar_t wcp_default_device_guid[PT_MAX_GENERIC_STRLEN];

	// Cast the handle so we can access its data.
	struct sndDevicesHdlType *cast_handle;
	cast_handle = (struct sndDevicesHdlType *)hp_sndDevices_;

	// Clear SoundDevices
	sound_devices_.clear();

	// Get the guid of the currently selected real playback device
	if (sndDevicesGetID(hp_sndDevices_, SND_DEVICES_TARGETED_REAL_PLAYBACK, wcp_targeted_real_playback_device_guid, &i_resultFlag) != OKAY ||
		sndDevicesGetID(hp_sndDevices_, SND_DEVICES_CAPTURE, wcp_capture_device_guid, &i_resultFlag) != OKAY ||
		sndDevicesGetID(hp_sndDevices_, SND_DEVICES_VIRTUAL_PLAYBACK_DFX, wcp_dfx_device_guid, &i_resultFlag) != OKAY ||
		sndDevicesGetID(hp_sndDevices_, SND_DEVICES_DEFAULT, wcp_default_device_guid, &i_resultFlag) != OKAY)
	{
		return(NOT_OKAY);
	}

	for (int index = 0; index < cast_handle->totalNumDevices; index++) 
	{
		if (cast_handle->pwszID[index][0] == L'\0' || cast_handle->deviceFriendlyName[index] == NULL)
		{
			continue;
		}

		if (active_devices && cast_handle->deviceState[index] != DEVICE_STATE_ACTIVE)
		{
			continue;
		}

		SoundDevice sound_device;
		sound_device.pwszID = std::wstring(cast_handle->pwszID[index]);
		sound_device.deviceFriendlyName = std::wstring(cast_handle->deviceFriendlyName[index]);
		sound_device.deviceDescription = std::wstring(cast_handle->deviceDescription[index] != NULL ? cast_handle->deviceDescription[index] : L"");
		sound_device.deviceNumChannel = cast_handle->deviceNumChannel[index];
		sound_device.deviceFormFactor = std::wstring(cast_handle->deviceFormFactor[index]);
		if (cast_handle->deviceState[index] == DEVICE_STATE_ACTIVE)
		{
			sound_device.isActive = true;
		}
		else
		{
			sound_device.isActive = false;
        }

		// Skip mono devices if SND_DEVICES_MONO_BUG_SKIP_MONO_DEVICES is IS_TRUE
		if (SND_DEVICES_MONO_BUG_SKIP_MONO_DEVICES && sound_device.deviceNumChannel == 1)
		{
			continue;
		}

		// Figure out if this is a real device or not
		sound_device.isRealDevice = false;
		for (int index2 = 0; index2 < cast_handle->numRealDevices; index2++) 
		{
			if (sound_device.pwszID == cast_handle->pwszIDRealDevices[index2]) 
			{
				sound_device.isRealDevice = true;
			}
		}

		if (sound_device.pwszID == wcp_user_seleted_playback_device_guid)
		{
			sound_device.isUserSelectedPlaybackDevice = true;
		}
		if (sound_device.pwszID == wcp_targeted_real_playback_device_guid &&
			sound_device.pwszID != wcp_dfx_device_guid)
		{
			sound_device.isTargetedRealPlaybackDevice = true;
		}
		if (sound_device.pwszID == wcp_capture_device_guid)
		{
			sound_device.isCaptureDevice = true;
		}
		if (sound_device.pwszID == wcp_dfx_device_guid)
		{
			sound_device.isDFXDevice = true;
		}
		if (sound_device.pwszID == wcp_default_device_guid)
		{
			sound_device.isDefaultDevice = true;
		}

		sound_devices_.push_back(sound_device);
	}	

	return(OKAY);
}

void AudioPassthruPrivate::onDeviceChange()
{
	// Clear the unavailability flag so processTimer() can retry after this device change.
	s_sndDevices_.playbackDeviceIsUnavailable = FALSE;

	if (s_callback_ != nullptr)
	{
		s_callback_->onSoundDeviceChange(false);
	}
}

/*
* FUNCTION: logMessage()
* DESCRIPTION:
*
*  Sends a diagnostics message to the registered callback for the application log.
*  A message already logged in the last minute is counted instead of logged again, so a failure
*  that repeats on every retry does not flood the log.
*/
void AudioPassthruPrivate::logMessage(const std::wstring& message)
{
	const DWORD repeat_interval_msecs = 60000;
	const size_t max_recent_messages = 32;

	if (s_callback_ == nullptr)
		return;

	DWORD now = GetTickCount();
	int repeats = 0;

	auto record = recent_log_messages_.find(message);
	if (record != recent_log_messages_.end())
	{
		if (now - record->second.last_logged_tick < repeat_interval_msecs)
		{
			record->second.repeats++;
			return;
		}
		repeats = record->second.repeats;
	}
	else if (recent_log_messages_.size() >= max_recent_messages)
	{
		recent_log_messages_.clear();
	}

	recent_log_messages_[message] = { now, 0 };

	std::wstring text = L"[" + timestamp() + L"] " + message;
	if (repeats > 0)
	{
		wchar_t repeats_text[96];
		swprintf(repeats_text, 96, L"\r\n  (repeated %d times since it was last logged)", repeats);
		text += repeats_text;
	}

	s_callback_->onLogMessage(text);
}

/*
* FUNCTION: describeDevicesAndFailure()
* DESCRIPTION:
*
*  The last failed Windows audio call, the devices and the stream formats, for the diagnostics log.
*  processing_started: processing is running, so a recorded failure was not fatal, and none is not news.
*  Only called while the processing thread is not running.
*/
std::wstring AudioPassthruPrivate::describeDevicesAndFailure(bool processing_started)
{
	std::wstring text;
	wchar_t buffer[160];

	if (s_sndDevices_.lastFailedCall != NULL)
	{
		text += L"\r\n  Failed call: " + std::wstring(s_sndDevices_.lastFailedCall) + L" returned " + describeHresult(s_sndDevices_.lastFailedCallHr);
		if (processing_started)
			text += L" (did not stop processing)";
	}
	else if (!processing_started)
	{
		text += L"\r\n  Failed call: none recorded";
	}

	text += L"\r\n  Output device: " + describeDevice(s_sndDevices_, s_sndDevices_.playbackDeviceNum) + L", format " + describeFormat(s_sndDevices_.wfxPlayback);
	text += L"\r\n  FxSound device: " + describeDevice(s_sndDevices_, s_sndDevices_.dfxDeviceNum) + L", capture format " + describeFormat(s_sndDevices_.wfxCapture);

	swprintf(buffer, 160, L"\r\n  Devices: %d total, %d real; buffer %d ms; upsample ratio %u",
		s_sndDevices_.totalNumDevices, s_sndDevices_.numRealDevices, s_sndDevices_.bufferSizeMilliSecs, (unsigned int)s_sndDevices_.upsampleRatio);
	text += buffer;

	return text;
}

/*
* FUNCTION: logReInitResult()
* DESCRIPTION:
*
*  Logs the outcome of sndDevicesReInit(): why processing could not start, or the devices it started with.
*/
void AudioPassthruPrivate::logReInitResult(int reinit_return, int num_real_devices, int dfx_device_enabled, int status)
{
	std::wstring message;

	if (reinit_return != OKAY)
	{
		message = L"Audio processing could not start: sndDevicesReInit() returned an internal error";
	}
	else if (num_real_devices <= 0)
	{
		message = L"Audio processing could not start: no output device was found";
	}
	else if (status != SND_DEVICES_DEVICE_OPERATION_COMPLETED)
	{
		message = L"Audio processing could not start: device setup failed with status " + describeStatus(status);
	}
	else if (dfx_device_enabled != IS_TRUE)
	{
		message = L"Audio processing could not start: the FxSound audio device was not found or is disabled";
	}
	else
	{
		message = L"Audio processing started";
		message += describeDevicesAndFailure(true);
		logMessage(message);
		return;
	}

	message += L"\r\n  Module status: " + describeStatus(s_sndDevices_.function_status);
	message += describeDevicesAndFailure(false);
	logMessage(message);
}

/*
* FUNCTION: logProcessingStopped()
* DESCRIPTION:
*
*  Logs why the processing thread ended on its own (it was not stopped by killProcessingThread()).
*/
void AudioPassthruPrivate::logProcessingStopped(DWORD thread_exit_code)
{
	std::wstring message;

	if (thread_exit_code != OKAY)
	{
		wchar_t text[96];
		swprintf(text, 96, L"Audio processing stopped after an internal error (thread exit code %u)", (unsigned int)thread_exit_code);
		message = text;
	}
	else if (thread_exit_result_ == SND_DEVICES_CAPTURE_FORCED_EXIT)
	{
		message = L"Audio processing stopped for a device change, restarting";
	}
	else
	{
		message = L"Audio processing stopped: the capture/playback loop ended with " + describeStatus(thread_exit_result_) + L", restarting";
	}

	message += describeDevicesAndFailure(false);
	logMessage(message);
}

/*
* FUNCTION: killProcessingThread()
* DESCRIPTION:
*
*  If the processing thread is running, kill it.
*  This function does not return until the thread has been killed or it times out
*  trying to kill the thread.
*
*/
int AudioPassthruPrivate::killProcessingThread(int *ip_timed_out)
{
	BOOL b_need_to_kill_thread;
	BOOL bReturn;
	DWORD d_ExitCode;
	int i_thread_has_died;
	long l_total_msecs_waited;

	*ip_timed_out = IS_FALSE;

	/* Check if we should kill the processing thread */
	b_need_to_kill_thread = FALSE;

	if (hProcessingThread_ != NULL && hProcessingThread_ != INVALID_HANDLE_VALUE)
	{
		bReturn = GetExitCodeThread(hProcessingThread_, &d_ExitCode);
		if (d_ExitCode == STILL_ACTIVE)
		{
			b_need_to_kill_thread = TRUE;
		}
	}
	else if (hProcessingThread_ == INVALID_HANDLE_VALUE)
	{
		hProcessingThread_ = NULL;  // clear sentinel — no thread is running
	}

	/* Kill the thread */
	if (b_need_to_kill_thread)
	{
		// Stop capture.  This will cause sndDevicesDoCapture() to exit and then the thread will die.
		if (sndDevicesStartStopCapture(hp_sndDevices_, SND_DEVICES_STOP_CAPTURE) != OKAY)
			return(NOT_OKAY);

		i_kill_processing_thread_ = IS_TRUE;

		/* Wait until thread has died or we have timed out */
		i_thread_has_died = IS_FALSE;
		l_total_msecs_waited = 0L;

		while ((!i_thread_has_died) && (!(*ip_timed_out)))
		{
			bReturn = GetExitCodeThread(hProcessingThread_, &d_ExitCode);
			if (d_ExitCode != STILL_ACTIVE)
			{
				i_thread_has_died = IS_TRUE;
				CloseHandle(hProcessingThread_);
				hProcessingThread_ = NULL;
			}
			else
			{
				Sleep(DFXG_SND_SERVER_KILL_THREAD_WAIT_PER_LOOP_MSECS);
				l_total_msecs_waited = l_total_msecs_waited + DFXG_SND_SERVER_KILL_THREAD_WAIT_PER_LOOP_MSECS;
				if (l_total_msecs_waited >= DFXG_SND_SERVER_KILL_THREAD_TIMEOUT_MSECS)
					*ip_timed_out = IS_TRUE;
			}
		}
	}

	return(OKAY);
}

/*
* FUNCTION: setBufferLength()
* DESCRIPTION:
*
*  Sets the buffer length.
*
*/
int AudioPassthruPrivate::setBufferLength(int i_buffer_length_msecs)
{
	int i_timed_out;

	/*
	* Set the new buffer setting.
	* This just sets registry value which will be picked up during reinit.
	*/
	if (sndDevicesSetBufferSizeMilliSecs(hp_sndDevices_, i_buffer_length_msecs) != OKAY)
		return(NOT_OKAY);

	/* Kill the processing thread, so that the timer will then restart it with the new buffer setting */
	if (killProcessingThread(&i_timed_out) != OKAY)
		return(NOT_OKAY);

	/* If the killing of processing attempt timed out, then we can't do anything else */
	if (i_timed_out)
		return(OKAY);

	return(OKAY);
}

/*
* FUNCTION: processTimer()
* DESCRIPTION:
*
*  Process the snd server timer.
*/
int AudioPassthruPrivate::processTimer()
{
	BOOL bReturn;
	BOOL b_need_to_start_thread;
	DWORD d_ExitCode;
	int numRealDevices = 0;
	int DfxDeviceEnabledFlag = IS_FALSE;
	int statusFlag = SND_DEVICES_DEVICE_OPERATION_COMPLETED;

	b_need_to_start_thread = FALSE;

	/*
	* Check if we need to start the thread for the first time or restart it.
	* Keep in mind that the main thread will kill itself if anything changes in terms of active soundcards.
	* This is kind of a brute force way of reinitializing and taking care of changes.
	*/
	if (hProcessingThread_ == NULL)
		b_need_to_start_thread = TRUE;
	else if (hProcessingThread_ == INVALID_HANDLE_VALUE)
	{
		// Playback device was unavailable on the last attempt. Wait for onDeviceChange() to
		// clear playbackDeviceIsUnavailable before retrying, to avoid hammering sndDevicesReInit.
		if (!s_sndDevices_.playbackDeviceIsUnavailable)
			hProcessingThread_ = NULL;  // flag cleared — allow retry on next tick
	}
	else
	{
		bReturn = GetExitCodeThread(hProcessingThread_, &d_ExitCode);
		if (d_ExitCode != STILL_ACTIVE)
		{
			logProcessingStopped(d_ExitCode);
			b_need_to_start_thread = TRUE;
			CloseHandle(hProcessingThread_);
			hProcessingThread_ = NULL;
		}
	}

	if (b_need_to_start_thread)
	{
		/* Initialize flag which can be set by the outside telling thread to end */
		i_kill_processing_thread_ = IS_FALSE;

		/* Reinit the sndDevices module */
		if (sndDevicesReInit(hp_sndDevices_, SND_DEVICES_INIT_FOR_PROCESSING, &numRealDevices, &DfxDeviceEnabledFlag, &statusFlag) != OKAY)
		{
			logReInitResult(NOT_OKAY_NO_BREAK, numRealDevices, DfxDeviceEnabledFlag, statusFlag);
			return(NOT_OKAY);
		}

		logReInitResult(OKAY, numRealDevices, DfxDeviceEnabledFlag, statusFlag);

		if (statusFlag != SND_DEVICES_DEVICE_OPERATION_COMPLETED)
		{
			/*
			if (cast_handle->trace.mode)
			{
				swprintf(cast_handle->wcp_msg1, 2048, L"dfxg_ProcessSndServerTimer(): sndDevicesReInit failed, statusFlag = %d", statusFlag);
				(cast_handle->slout1)->Message_Wide(FIRST_LINE, cast_handle->wcp_msg1);
			}

			if (statusFlag == SND_DEVICES_NO_VALID_PLAYBACK_DEVICE)
			{
				if (dfxg_GetTranslatedString(hp_dfxg, IDS_DFX_MSG_ASK_EXIT_DFX_TO_HEAR_SOUNDS,
					cast_handle->wcp_translated_string) != OKAY)
					return(NOT_OKAY);
			}

			if (statusFlag == SND_DEVICES_ASK_USER_SELECT_PLAYBACK_DEVICE)
			{
				if (dfxg_GetTranslatedString(hp_dfxg, IDS_DFX_MSG_SELECT_AUDIO_PLAYBACK_FROM_MENU,
					cast_handle->wcp_translated_string) != OKAY)
					return(NOT_OKAY);
			}

			if (cast_handle->snd_server.b_no_valid_snd_device_dialog_shown == false)
			{
				cast_handle->snd_server.b_no_valid_snd_device_dialog_shown = true;
				if (dfxg_BringUpMsgModelessDlg(hp_dfxg, cast_handle->wcp_translated_string, IS_FALSE, NULL, IS_FALSE, 0) != OKAY)
					return(NOT_OKAY);
			}
			*/
		}
		else
		{
			b_no_valid_snd_device_dialog_shown_ = false;
		}

		/* PTNOTE - added check on DfxDeviceEnabledFlag status, may need to take additional steps if no DFX device is preset. */
		if ((numRealDevices > 0) && (DfxDeviceEnabledFlag == IS_TRUE))
		{
			thread_exit_result_ = SND_DEVICES_CAPTURE_PLAYBACK_SUCCESS;
			hProcessingThread_ = CreateThread(NULL, 0, processingThread, (LPVOID)this, 0L, &ProcessingThreadID_);
		}
		else
		{
			// No usable playback path right now:
			//  - No real (physical) playback device is present (numRealDevices == 0), or
			//  - The DFX virtual device is not enabled/found, or
			//  - The playback device is unavailable (e.g. AUDCLNT_E_UNSUPPORTED_FORMAT /
			//    AUDCLNT_E_DEVICE_IN_USE, signaled by playbackDeviceIsUnavailable).
			// In every case there is nothing to be gained from re-running sndDevicesReInit
			// every 100ms, which would both burn CPU and leak COM objects on every retry
			// (each reinit re-enumerates all devices and re-activates the audio clients).
			// Use INVALID_HANDLE_VALUE as a sentinel to pause retries; onDeviceChange()
			// clears playbackDeviceIsUnavailable when the device situation changes, which
			// then allows a retry.
			if ((numRealDevices <= 0) || (DfxDeviceEnabledFlag != IS_TRUE))
				s_sndDevices_.playbackDeviceIsUnavailable = TRUE;
			hProcessingThread_ = INVALID_HANDLE_VALUE;
		}

		if (s_callback_ != nullptr)
			s_callback_->onSoundDeviceChange(true);

		/* Check if a new playback device has been selected */
		/*
		if (dfxg_SndServerHdmiFixCheckForNewPlaybackDevice(hp_dfxg) != OKAY)
			return(NOT_OKAY);
		*/
	}

	return(OKAY);
}

/*
* FUNCTION: threadWorker()
* DESCRIPTION:
*/
DWORD AudioPassthruPrivate::threadWorker(void)
{
	float *fp_buffer;
	int numSampleSets;
	WAVEFORMATEX *pwfx;
	int i_check_for_duplicate_buffers;
	int i_valid_bits;
	int resultFlag = SND_DEVICES_CAPTURE_PLAYBACK_SUCCESS;
	DWORD setReturn;

	// Raise the priority of this tread to improve performance. GetCurrentThread() is a call that
	// returns the current thread ID from within the thread itself.
	// A return of 0 means set failed. Not sure what option to use, MS doc is confusing, THREAD_PRIORITY_HIGHEST is another option.
	setReturn = SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

	// Start capture.
	if (sndDevicesStartStopCapture(hp_sndDevices_, SND_DEVICES_START_CAPTURE) != OKAY)
		return(NOT_OKAY);

	/*
	* Keep looping until a goto statement is reached to kill the thread
	* Also, constantly check to see the kill_thread flag has been set from the outside.
	*/
	while (1)
	{
		/* Check if thread has been signaled to end */
		if (i_kill_processing_thread_)
			goto KillProcessingThread;

		// Does the data capture and returns a pointer to the data and signal info to be used for in place audio processing.
		// NOT_OKAY is only returned for catastrophic errors but if resultFlag != SND_DEVICES_CAPTURE_PLAYBACK_SUCCESS
		// then typically a change in a device property has caused the capture or playback operation to fail, in this
		// case we need to exit this thread so a reinitialization can be done.
		if (sndDevicesDoCapture(hp_sndDevices_, &fp_buffer, &numSampleSets, &pwfx, &resultFlag) != OKAY)
			return(NOT_OKAY);

		// A non-successful flag will typically be due to a change in the playback devices properties.
		if (resultFlag != SND_DEVICES_CAPTURE_PLAYBACK_SUCCESS)
			goto KillProcessingThread;

		/* Check if thread has been signaled to end */
		if (i_kill_processing_thread_)
			goto KillProcessingThread;

		if (numSampleSets > 0)
		{
			/* Set additional processing settings */
			i_valid_bits = pwfx->wBitsPerSample;
			i_check_for_duplicate_buffers = IS_FALSE;

			/* Make sure processing module has the current format settings */
			//if (dfxpUniversalSetSignalFormat(cast_handle->dfxp_hdl, pwfx->wBitsPerSample, pwfx->nChannels, pwfx->nSamplesPerSec, i_valid_bits) != OKAY)
				//return(NOT_OKAY);
			if (p_dfx_dsp_->setSignalFormat(pwfx->wBitsPerSample, pwfx->nChannels, pwfx->nSamplesPerSec, i_valid_bits) != OKAY)
			{
				// In Release build, initially setSignalFormat() will return NOT OKAY so execution will hit here and throws up message box due to return NOT_OAKY.
				// However, it doesn't happen in Debug build. Workaround is just comment out return(NOT_OKAY) so it won't throw up message boxes in Release build
				// and eventually it will start to return OKAY.
				//return(NOT_OKAY);
			}
				
			

			// 2016-08-25: Workaround for crashing when playback device has only one channel (mono). For example, a Bleutooth headset is mono. When such
			// device is selected as the playback device, we do not apply DFX/DSP processing to the buffer for now. Otherwise it will crash.
			// NOTE: There will also be no sound with a mono playback device until we add code to fill mono playback buffer in sndDevicesDoCapture.cpp, line 279.
			if (pwfx->nChannels != 1 || (pwfx->nChannels == 1 && !SND_DEVICES_MONO_BUG_DO_NOT_PROCESS))
			{
				// Apply DFX processing here using data and format vars above. Format will always be 32 bit floating point.
			//	if (dfxpUniversalModifySamples(cast_handle->dfxp_hdl, (short int *)fp_buffer, (short int *)fp_buffer, numSampleSets, i_check_for_duplicate_buffers) != OKAY)
				//	return(NOT_OKAY);
				p_dfx_dsp_->processAudio((short int *)fp_buffer, (short int *)fp_buffer, numSampleSets, i_check_for_duplicate_buffers);
			}

			/* Check if thread has been signaled to end */
			if (i_kill_processing_thread_)
				goto KillProcessingThread;

			/* A non-successful flag will typically be due to a change in the playback devices properties. */
			if (resultFlag != SND_DEVICES_CAPTURE_PLAYBACK_SUCCESS)
				goto KillProcessingThread;
		}

		/*
		* Plays processed buffer.
		* NOTE: This needs to outside of the if block so that unplayed buffers can still be played.
		*       It is okay to call this even when all buffers have already been played.
		*/
		if (!mute_)
		{
			if (sndDevicesDoPlayback(hp_sndDevices_, &resultFlag) != OKAY)
				return(NOT_OKAY);
		}
		

		/* Make sure the playback succeeded */
		if (resultFlag != SND_DEVICES_CAPTURE_PLAYBACK_SUCCESS)
			goto KillProcessingThread;
	}

KillProcessingThread:

	// Tell processTimer() why this thread ended, for the diagnostics log.
	thread_exit_result_ = resultFlag;

	// Stop capture.
	if (sndDevicesStartStopCapture(hp_sndDevices_, SND_DEVICES_STOP_CAPTURE) != OKAY)
		return(NOT_OKAY);

	/* Simply returning from this function stops the thread */
	return(OKAY);
}

/*
* FUNCTION: processingThread()
* DESCRIPTION:
*/
DWORD WINAPI AudioPassthruPrivate::processingThread(LPVOID lpParam)
{
	// Make sure COM is initialized
	HRESULT hr;
	hr = CoInitialize(NULL);

	AudioPassthruPrivate * callerClass = (AudioPassthruPrivate*)lpParam;
	auto ret = callerClass->threadWorker();

	CoUninitialize();

	return ret;
}

void AudioPassthruPrivate::mute(bool mute)
{
	mute_ = mute;
}

void AudioPassthruPrivate::registerCallback(AudioPassthruCallback* callback)
{
	s_callback_ = callback;
}

bool AudioPassthruPrivate::isPlaybackDeviceAvailable()
{
    BOOL availability;

    sndDevicesGetPlaybackDeviceAvialblility(hp_sndDevices_, &availability);
    if (availability == TRUE)
        return true;
    else
        return false;
}

bool AudioPassthruPrivate::checkDeviceChanges()
{
    BOOL deviceChanged;

	sndCheckDeviceChanges(hp_sndDevices_, &deviceChanged);
	if (deviceChanged == TRUE)
		return true;
	else
        return false;
}

void AudioPassthruPrivate::restoreDefaultPlaybackDevice()
{
	int i_resultFlag;
	/* Change the default soundcard to not be the DFX virtual one but instead the proper real one */
	if (sndDevicesRestoreDefaultDevice(hp_sndDevices_, &i_resultFlag) != OKAY)
		return;
}

int AudioPassthruPrivate::setTargetedRealPlaybackDevice(const std::wstring sound_device_guid)
{
	int i_resultFlag;
	wchar_t wcp_new_targeted_real_playback_guid[PT_MAX_GENERIC_STRLEN];
	
	/* Set the guid of the newly selected playback device */
	swprintf(wcp_new_targeted_real_playback_guid, PT_MAX_GENERIC_STRLEN, L"%s", sound_device_guid.c_str());

	/* Set the newly targeted playback device as the default.  It will then automatically become the targeted device */
	if (sndDevicesSetDeviceType(hp_sndDevices_, SND_DEVICES_DEFAULT, wcp_new_targeted_real_playback_guid, &i_resultFlag) != OKAY)
		return(NOT_OKAY);

	return(OKAY);
}