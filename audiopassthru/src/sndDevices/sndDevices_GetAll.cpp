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
#include "codedefs.h"

#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <stdio.h>
#include <math.h>
#include <string>
#include <vector>

#include <mmreg.h>
#include <initguid.h>
#include <Mmdeviceapi.h>
#include <Audioclient.h>
#include <Functiondiscoverykeys_devpkey.h>
#include <endpointvolume.h>

#include "slout.h"
#include "mry.h"
#include "u_sndDevices.h"
#include "sndDevices.h"
#include "pstr.h"

//extern CsndDevicesMMNotificationClient g_DeviceEvents;	// This is for registering the device callbacks.

// Gets an array of objects for all audio devices and stores indexes to the default device and DFX device if installed.
int PT_DECLSPEC sndDevices_GetAll(PT_HANDLE* hp_sndDevices, int* ip_num_devices)
{
	HRESULT hr;
	IMMDevicePtr pDefaultDevice = NULL;
	IMMDeviceEnumeratorPtr pEnumerator = NULL;
	IMMDeviceCollectionPtr pCollectionAllDevices;
	UINT  deviceCount;
	IPropertyStorePtr pProps = NULL;
	LPWSTR pwszIDdefault = NULL;
	PROPVARIANT FriendlyName;
	PROPVARIANT DeviceDesc;
	ULONG i;
	WAVEFORMATEX wfx;
	int k;
	int i_found_start_location;
	int i_found_dfx_string;
	int resultFlag;
	int dfxDeviceNum = SND_DEVICES_DEVICE_NOT_PRESENT;
	unsigned int defaultChangeCount;

	EDataFlow flow = eRender;
	ERole role = eMultimedia;

	struct sndDevicesHdlType* cast_handle;

	cast_handle = (struct sndDevicesHdlType*)hp_sndDevices;

	if (cast_handle == NULL)
		return(NOT_OKAY);

	// Release any IMMDevice handles left over from a previous enumeration before they are
	// overwritten below. sndDevices_GetAll can be called repeatedly (the reinit loop calls
	// it up to 20 times per sndDevicesReInit, and the GUI calls it on device changes), so
	// every stale handle would otherwise be leaked. pCaptureDevice/pPlaybackDevice alias
	// pAllDevices[] entries (no separate reference) and are only used during setup on the
	// GUI thread - never by the audio processing thread - so NULL them here too.
	for (i = 0; i < SND_DEVICES_MAX_NUM_DEVICES; i++)
	{
		if (cast_handle->pAllDevices[i] != NULL)
		{
			cast_handle->pAllDevices[i]->Release();
			cast_handle->pAllDevices[i] = NULL;
		}
	}
	cast_handle->pCaptureDevice = NULL;
	cast_handle->pPlaybackDevice = NULL;

	// Copy current devices to previous devices to allow new device detection
	if ((cast_handle->numRealDevices > 0) && (cast_handle->numRealDevices != cast_handle->numPreviousRealDevices))
	{
		for (k = 0; k < cast_handle->numRealDevices; k++)
		{
			if (cast_handle->pwszIDRealDevices[k] != NULL)
			{
				wcscpy(cast_handle->pwszIDPreviousRealDevices[k], cast_handle->pwszIDRealDevices[k]);
			}
		}

		cast_handle->numPreviousRealDevices = cast_handle->numRealDevices;
	}
	cast_handle->numRealDevices = 0;

	hr = CoCreateInstance(cast_handle->CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, cast_handle->IID_IMMDeviceEnumerator, (void**)&pEnumerator);
	if (FAILED(hr)) SND_DEVICES_SET_STATUS_AND_RETURN_OK(SND_DEVICES_INSTANCE_CREATE_FAILED)

		// Enumerate all playback audio devices, "eRender" means look only for playback devices.
		hr = pEnumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE | DEVICE_STATE_UNPLUGGED, &pCollectionAllDevices);
	if (FAILED(hr)) SND_DEVICES_SET_STATUS_AND_RETURN_OK(SND_DEVICES_ENUMERATE_FAILED)

		// Now get total number of playback devices
		hr = pCollectionAllDevices->GetCount(&deviceCount);
	if (FAILED(hr)) SND_DEVICES_SET_STATUS_AND_RETURN_OK(SND_DEVICES_GETCOUNT_FAILED)

	{
		std::lock_guard<std::mutex> list_lock(cast_handle->deviceListLock);
		// A notification can still see the new count with the old IDs. It also changes defaultDeviceChangeCount,
		// so the default device is read again before the new IDs are stored below.
		cast_handle->totalNumDevices = deviceCount;
		*ip_num_devices = deviceCount;	// Callers pass &totalNumDevices here.
		defaultChangeCount = cast_handle->defaultDeviceChangeCount;
	}

	// There are no active sound devices and thus also no default device.
	if (cast_handle->totalNumDevices <= 0)
	{
		std::lock_guard<std::mutex> list_lock(cast_handle->deviceListLock);
		cast_handle->numRealDevices = 0;
		cast_handle->dfxDeviceNum = SND_DEVICES_DEVICE_NOT_PRESENT;
		cast_handle->defaultDeviceNum = SND_DEVICES_DEVICE_NOT_PRESENT;
		return(OKAY);
	}

	// First get the ID string for the current default playback device.
	hr = pEnumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &pDefaultDevice);
	if (FAILED(hr)) SND_DEVICES_SET_STATUS_AND_RETURN_OK(SND_DEVICES_GET_AUDIOENDPOINT_FAILED);

	if (pDefaultDevice != NULL)
	{
		pDefaultDevice->GetId(&pwszIDdefault);
		if (FAILED(hr)) SND_DEVICES_SET_STATUS_AND_RETURN_OK(SND_DEVICES_GETID_FAILED);
	}

	// -------------------------------------------------------------------------
	// Pass 1: Retrieve all device handles and IDs, then store the IDs and the default
	//         device index in one step, so that a device notification arriving during
	//         the rebuild sees either the old list or the new one.
	// -------------------------------------------------------------------------
	std::vector<std::wstring> deviceIDs(deviceCount);
	int idStatus = SND_DEVICES_DEVICE_OPERATION_COMPLETED;

	for (i = 0; i < deviceCount; i++)
	{
		hr = pCollectionAllDevices->Item(i, &(cast_handle->pAllDevices[i]));
		if (FAILED(hr))
		{
			idStatus = SND_DEVICES_GET_INDEXED_DEVICE_FAILED;
			break;
		}

		LPWSTR pID = NULL;
		hr = cast_handle->pAllDevices[i]->GetId(&pID);
		if (FAILED(hr))
		{
			idStatus = SND_DEVICES_GETID_FAILED;
			break;
		}
		deviceIDs[i] = pID;
		CoTaskMemFree(pID);
	}

	for (int attempt = 0; ; attempt++)
	{
		{
			std::lock_guard<std::mutex> list_lock(cast_handle->deviceListLock);

			// If the default device changed since it was read above, read it again. Otherwise the older one
			// would replace the one set by the notification. Limited in case notifications keep coming.
			if ((cast_handle->defaultDeviceChangeCount == defaultChangeCount) || (attempt >= 5))
			{
				// OnDefaultDeviceChanged() ignores notifications while there is no DFX device, so keep it
				// known by its ID until its name has been checked below.
				std::wstring dfxDeviceID;
				if (cast_handle->dfxDeviceNum != SND_DEVICES_DEVICE_NOT_PRESENT)
					dfxDeviceID = cast_handle->pwszID[cast_handle->dfxDeviceNum];

				cast_handle->dfxDeviceNum = SND_DEVICES_DEVICE_NOT_PRESENT;
				cast_handle->defaultDeviceNum = SND_DEVICES_DEVICE_NOT_PRESENT;

				// After a failure above, the IDs that were not read are empty.
				for (i = 0; i < deviceCount; i++)
				{
					wcscpy_s(cast_handle->pwszID[i], PT_MAX_GENERIC_STRLEN, deviceIDs[i].c_str());
					cast_handle->isActiveDisplayOutput[i] = false;	// Not known until pass 3.
					if (deviceIDs[i].empty())
						continue;
					if (pwszIDdefault != NULL && deviceIDs[i] == pwszIDdefault)
						cast_handle->defaultDeviceNum = i;
					if (deviceIDs[i] == dfxDeviceID)
						cast_handle->dfxDeviceNum = i;
				}
				break;
			}
			defaultChangeCount = cast_handle->defaultDeviceChangeCount;
		}

		IMMDevicePtr pNewDefaultDevice = NULL;
		LPWSTR pNewID = NULL;
		if (SUCCEEDED(pEnumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &pNewDefaultDevice)) &&
			SUCCEEDED(pNewDefaultDevice->GetId(&pNewID)))
		{
			CoTaskMemFree(pwszIDdefault);
			pwszIDdefault = pNewID;
		}
	}

	if (idStatus != SND_DEVICES_DEVICE_OPERATION_COMPLETED)
	{
		CoTaskMemFree(pwszIDdefault);
		SND_DEVICES_SET_STATUS_AND_RETURN_OK(idStatus);
	}

	// -------------------------------------------------------------------------
	// Pass 2: Retrieve all names and formats, and identify the DFX device index
	//         before classifying any device as "real".
	// -------------------------------------------------------------------------
	for (i = 0; i < deviceCount; i++)
	{
		// Access the registry properties for this device.
		hr = cast_handle->pAllDevices[i]->OpenPropertyStore(STGM_READ, &pProps);
		if (FAILED(hr))
		{
			CoTaskMemFree(pwszIDdefault);
			SND_DEVICES_SET_STATUS_AND_RETURN_OK(SND_DEVICES_INSTANCE_CREATE_FAILED);
		}

		PropVariantInit(&FriendlyName);
		hr = pProps->GetValue(PKEY_Device_FriendlyName, &FriendlyName);
		if (FAILED(hr))
		{
			hr = cast_handle->pAllDevices[i]->GetState(&cast_handle->deviceState[i]);
			cast_handle->deviceNumChannel[i] = 1;
			PropVariantClear(&FriendlyName);
			continue;
		}

		PropVariantInit(&DeviceDesc);
		hr = pProps->GetValue(PKEY_Device_DeviceDesc, &DeviceDesc);
		if (FAILED(hr))
		{
			PropVariantClear(&FriendlyName);
			PropVariantClear(&DeviceDesc);
			continue;
		}

		if (FriendlyName.pwszVal != NULL && DeviceDesc.pwszVal != NULL)
		{
			wcscpy(cast_handle->deviceFriendlyName[i], FriendlyName.pwszVal);
			wcscpy(cast_handle->deviceDescription[i], DeviceDesc.pwszVal);

			// Read the endpoint form factor and map it to a type string.
			PROPVARIANT FormFactor;
			PropVariantInit(&FormFactor);
			if (SUCCEEDED(pProps->GetValue(PKEY_AudioEndpoint_FormFactor, &FormFactor)) && FormFactor.vt == VT_UI4)
			{
				const wchar_t* formFactorStr = L"Unknown";
				switch (FormFactor.uintVal)
				{
				case RemoteNetworkDevice:       formFactorStr = L"NetworkDevice"; break;
				case Speakers:                  formFactorStr = L"Speakers"; break;
				case LineLevel:                 formFactorStr = L"LineLevel"; break;
				case Headphones:                formFactorStr = L"Headphones"; break;
				case Microphone:                formFactorStr = L"Microphone"; break;
				case Headset:                   formFactorStr = L"Headset"; break;
				case Handset:                   formFactorStr = L"Handset"; break;
				case UnknownDigitalPassthrough: formFactorStr = L"DigitalPassthrough"; break;
				case SPDIF:                     formFactorStr = L"SPDIF"; break;
				case DigitalAudioDisplayDevice: formFactorStr = L"HDMI"; break;
				default:                        formFactorStr = L"Unknown"; break;
				}
				wcscpy(cast_handle->deviceFormFactor[i], formFactorStr);
			}
			else
			{
				wcscpy(cast_handle->deviceFormFactor[i], L"Unknown");
			}
			PropVariantClear(&FormFactor);

			// Get device number of channels.
			if (sndDevicesGetFormatFromID(hp_sndDevices, cast_handle->pwszID[i], &wfx, &resultFlag) != OKAY)
			{
				CoTaskMemFree(pwszIDdefault);
				PropVariantClear(&FriendlyName);
				PropVariantClear(&DeviceDesc);
				return(NOT_OKAY);
			}
			if (resultFlag == SND_DEVICES_DEVICE_OPERATION_COMPLETED)
				cast_handle->deviceNumChannel[i] = wfx.nChannels;
			else
				cast_handle->deviceNumChannel[i] = 0;

			// Check friendly name to see if this is the DFX device.
			// NOTE: We check if the DFX name is a substring rather than an exact match because
			//       Windows can prepend the device name with e.g. "2-", yielding "2- DFX Audio Enhancer 11.1".
			if (pstrCalcLocationOfStrInStr_Wide(cast_handle->deviceFriendlyName[i], SND_DEVICES_DFX_DEVICE_STRING,
				0, &i_found_start_location, &i_found_dfx_string) != OKAY)
			{
				CoTaskMemFree(pwszIDdefault);
				PropVariantClear(&FriendlyName);
				PropVariantClear(&DeviceDesc);
				SND_DEVICES_SET_STATUS_AND_RETURN_OK(SND_DEVICES_INSTANCE_CREATE_FAILED);
			}
			if (i_found_dfx_string)
				dfxDeviceNum = i;

			hr = cast_handle->pAllDevices[i]->GetState(&cast_handle->deviceState[i]);
			if (FAILED(hr))
			{
				CoTaskMemFree(pwszIDdefault);
				PropVariantClear(&FriendlyName);
				PropVariantClear(&DeviceDesc);
				return(NOT_OKAY);
			}
		}
		else
		{
			wcscpy(cast_handle->deviceFriendlyName[i], L"Unknown");
			wcscpy(cast_handle->deviceDescription[i], L"Unknown");
			cast_handle->deviceNumChannel[i] = 1;
		}

		PropVariantClear(&FriendlyName);
		PropVariantClear(&DeviceDesc);
	}

	// -------------------------------------------------------------------------
	// Pass 3: Now that dfxDeviceNum is fully resolved, classify all non-DFX
	//         devices as real playback devices.
	// -------------------------------------------------------------------------
	{
		std::lock_guard<std::mutex> list_lock(cast_handle->deviceListLock);
		cast_handle->dfxDeviceNum = dfxDeviceNum;

		for (i = 0; i < deviceCount; i++)
			cast_handle->isActiveDisplayOutput[i] = (cast_handle->deviceState[i] == DEVICE_STATE_ACTIVE) &&
				(wcscmp(cast_handle->deviceFormFactor[i], L"HDMI") == 0);
	}

	for (i = 0; i < deviceCount; i++)
	{
		if ((int)i != cast_handle->dfxDeviceNum)
		{
			cast_handle->pwszIDRealDevices[cast_handle->numRealDevices] = cast_handle->pwszID[i];
			cast_handle->deviceFriendlyNameRealDevices[cast_handle->numRealDevices] = cast_handle->deviceFriendlyName[i];
			cast_handle->deviceDescriptionRealDevices[cast_handle->numRealDevices] = cast_handle->deviceDescription[i];
			cast_handle->numRealDevices += 1;
		}
	}

	CoTaskMemFree(pwszIDdefault);

	return(OKAY);
}
