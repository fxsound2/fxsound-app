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
 * Linux implementation of AudioPassthru on top of PipeWire.
 *
 * Replaces the Windows stack (FxSound virtual driver + WASAPI loopback + IPolicyConfig)
 * with three PipeWire objects owned by this process:
 *
 *   apps --> [fxsound_sink]  (pw_stream, media.class=Audio/Sink, shown as "FxSound Audio Enhancer")
 *                 |  process(): DfxDsp::processAudio() -> lock-free ring buffer
 *                 v
 *            [fxsound_output] (pw_stream, Stream/Output/Audio, target.object = real device)
 *                 |
 *                 v
 *            real playback device (ALSA, Bluetooth, HDMI...)
 *
 * Both streams share node.group so they are driven by the same driver (the real device) in the
 * same graph cycle, and node.link-group so the session manager never links one into the other.
 * The output stream uses node.dont-fallback / node.dont-reconnect: if the real device disappears it
 * must NOT fall back to the default sink, which would be our own sink (feedback loop).
 *
 * The system default sink is switched through the "default" metadata
 * (default.configured.audio.sink), which is what desktop settings and wpctl use. If this process
 * dies, PipeWire removes the sink and WirePlumber falls back to a real device by itself.
 *
 * Threading:
 *  - PipeWire objects live on a pw_thread_loop; every call from the GUI takes the loop lock.
 *  - process() callbacks run on the PipeWire data (real-time) thread: no locks, no allocation.
 *  - onSoundDeviceChange() is never called from a PipeWire thread: device changes are queued to a
 *    notifier thread (false) or reported from processTimer() on the caller's thread (true).
 */

#include "AudioPassthru.h"
#include "DfxDsp.h"

#include <pipewire/pipewire.h>
#include <pipewire/extensions/metadata.h>
#include <spa/param/audio/format-utils.h>
#include <spa/pod/builder.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace
{
	// Same values as codedefs.h; not included here because its NOT_OKAY pulls in Windows debug helpers.
	constexpr int kOkay = 0;
	constexpr int kNotOkay = 1;

	constexpr const char* kSinkNodeName = "fxsound_sink";
	constexpr const char* kSinkDescription = "FxSound Audio Enhancer"; // FxController looks for this text.
	constexpr const char* kOutputNodeName = "fxsound_output";
	constexpr const char* kOutputDescription = "FxSound Output";
	constexpr const char* kNodeGroup = "fxsound-group";
	constexpr const char* kRoleProp = "fxsound.role";

	constexpr uint32_t kChannels = 2;               // Sink is stereo; PipeWire up/down-mixes as needed.
	constexpr uint32_t kRingSamples = 1u << 15;     // 16384 stereo frames (~340 ms @ 48 kHz), power of 2.
	constexpr uint32_t kScratchFrames = 4096;       // DSP is fed in chunks of at most this many frames.
	constexpr auto kNotifyDebounce = std::chrono::milliseconds(150);
	constexpr auto kReconnectInterval = std::chrono::seconds(2);

	std::wstring utf8ToWide(const char* s)
	{
		std::wstring out;
		if (s == nullptr)
			return out;
		const unsigned char* p = reinterpret_cast<const unsigned char*>(s);
		while (*p)
		{
			uint32_t cp;
			int extra;
			if (*p < 0x80) { cp = *p; extra = 0; }
			else if ((*p >> 5) == 0x6) { cp = *p & 0x1F; extra = 1; }
			else if ((*p >> 4) == 0xE) { cp = *p & 0x0F; extra = 2; }
			else if ((*p >> 3) == 0x1E) { cp = *p & 0x07; extra = 3; }
			else { ++p; out.push_back(L'?'); continue; }
			++p;
			bool valid = true;
			for (int i = 0; i < extra; ++i)
			{
				if ((*p >> 6) != 0x2) { valid = false; break; }
				cp = (cp << 6) | (*p & 0x3F);
				++p;
			}
			out.push_back(valid ? static_cast<wchar_t>(cp) : L'?');
		}
		return out;
	}

	std::string wideToUtf8(const std::wstring& s)
	{
		std::string out;
		for (wchar_t wc : s)
		{
			uint32_t cp = static_cast<uint32_t>(wc);
			if (cp < 0x80) out.push_back(static_cast<char>(cp));
			else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
			else if (cp < 0x10000) { out.push_back(static_cast<char>(0xE0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
			else { out.push_back(static_cast<char>(0xF0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
		}
		return out;
	}

	// Extracts "name" from metadata JSON such as { "name": "alsa_output.pci-0000_00_1f.3.analog-stereo" }.
	std::string jsonName(const char* json)
	{
		if (json == nullptr)
			return {};
		const char* key = std::strstr(json, "\"name\"");
		if (key == nullptr)
			return {};
		const char* p = std::strchr(key + 6, ':');
		if (p == nullptr)
			return {};
		p = std::strchr(p, '"');
		if (p == nullptr)
			return {};
		std::string out;
		for (++p; *p && *p != '"'; ++p)
		{
			if (*p == '\\' && p[1] != '\0')
				++p;
			out.push_back(*p);
		}
		return out;
	}

	std::string jsonEscape(const std::string& s)
	{
		std::string out;
		for (char c : s)
		{
			if (c == '"' || c == '\\')
				out.push_back('\\');
			out.push_back(c);
		}
		return out;
	}

	const char* dictGet(const spa_dict* dict, const char* key)
	{
		return dict != nullptr ? spa_dict_lookup(dict, key) : nullptr;
	}

	bool isTrue(const char* v)
	{
		return v != nullptr && (std::strcmp(v, "true") == 0 || std::strcmp(v, "1") == 0);
	}

	// Single-producer / single-consumer float ring. Producer: sink process(); consumer: output process().
	class SpscRing
	{
	public:
		explicit SpscRing(uint32_t capacity) : buf_(capacity, 0.0f), mask_(capacity - 1) {}

		uint32_t available() const
		{
			return static_cast<uint32_t>(w_.load(std::memory_order_acquire) - r_.load(std::memory_order_relaxed));
		}

		// Writes what fits; returns samples written.
		uint32_t write(const float* src, uint32_t n)
		{
			uint64_t w = w_.load(std::memory_order_relaxed);
			uint64_t r = r_.load(std::memory_order_acquire);
			uint32_t space = static_cast<uint32_t>(buf_.size() - (w - r));
			n = std::min(n, space);
			for (uint32_t i = 0; i < n; ++i)
				buf_[(w + i) & mask_] = src[i];
			w_.store(w + n, std::memory_order_release);
			return n;
		}

		uint32_t read(float* dst, uint32_t n)
		{
			uint64_t r = r_.load(std::memory_order_relaxed);
			uint64_t w = w_.load(std::memory_order_acquire);
			n = std::min(n, static_cast<uint32_t>(w - r));
			for (uint32_t i = 0; i < n; ++i)
				dst[i] = buf_[(r + i) & mask_];
			r_.store(r + n, std::memory_order_release);
			return n;
		}

		void skip(uint32_t n)
		{
			uint64_t r = r_.load(std::memory_order_relaxed);
			uint64_t w = w_.load(std::memory_order_acquire);
			n = std::min(n, static_cast<uint32_t>(w - r));
			r_.store(r + n, std::memory_order_release);
		}

	private:
		std::vector<float> buf_;
		uint32_t mask_;
		std::atomic<uint64_t> w_{0};
		std::atomic<uint64_t> r_{0};
	};

	struct NodeEntry
	{
		uint32_t id = 0;
		std::string name;
		std::string description;
		std::string nick;
		std::string profile;
		std::string form_factor;
		std::string api;
		uint32_t channels = 0;
		bool is_virtual = false;
		bool is_ours = false;
		pw_node* proxy = nullptr;
		spa_hook listener{};
		void* owner = nullptr;
	};
}

class AudioPassthruPrivate
{
public:
	AudioPassthruPrivate();
	~AudioPassthruPrivate();

	int init();
	void mute(bool mute) { mute_.store(mute, std::memory_order_relaxed); }
	std::vector<SoundDevice> getSoundDevices(bool active_devices);
	int setBufferLength(int i_buffer_length_msecs);
	int processTimer();
	void setDspProcessingModule(DfxDsp* p_dfx_dsp) { dsp_.store(p_dfx_dsp, std::memory_order_release); }
	void setAsPlaybackDevice(const SoundDevice& sound_device);
	void registerCallback(AudioPassthruCallback* callback);
	bool isPlaybackDeviceAvailable() const { return playback_available_.load(std::memory_order_relaxed); }
	bool checkDeviceChanges() { return devices_changed_.exchange(false); }
	void restoreDefaultPlaybackDevice();

private:
	// Connection lifecycle (callers hold no loop lock; these take it as needed).
	bool connect();
	void disconnect();
	bool roundtrip();

	// Everything below expects the loop lock to be held.
	bool createSinkStream();
	bool createOutputStream(const std::string& target);
	void destroyOutputStream();
	void setDefaultSink(const std::string& node_name);
	const NodeEntry* findNodeByName(const std::string& name) const;
	bool isRealSink(const NodeEntry& n) const;
	std::string firstRealSink() const;
	static std::string formFactorFor(const NodeEntry& n);

	void queueDeviceNotification();
	void notifierMain();

	// PipeWire callbacks (loop thread).
	static void onCoreDone(void* data, uint32_t id, int seq);
	static void onCoreError(void* data, uint32_t id, int seq, int res, const char* message);
	static void onRegistryGlobal(void* data, uint32_t id, uint32_t permissions, const char* type, uint32_t version, const spa_dict* props);
	static void onRegistryGlobalRemove(void* data, uint32_t id);
	static void onNodeInfo(void* data, const pw_node_info* info);
	static int onMetadataProperty(void* data, uint32_t subject, const char* key, const char* type, const char* value);
	static void onSinkParamChanged(void* data, uint32_t id, const spa_pod* param);
	static void onOutputStateChanged(void* data, pw_stream_state old, pw_stream_state state, const char* error);

	// Real-time callbacks (PipeWire data thread).
	static void onSinkProcess(void* data);
	static void onOutputProcess(void* data);

	// Serializes the public entry points against reconnect (which replaces loop_/core_).
	// Never held while calling back into the GUI. The loop thread never takes it.
	std::mutex api_mutex_;

	pw_thread_loop* loop_ = nullptr;
	pw_context* context_ = nullptr;
	pw_core* core_ = nullptr;
	pw_registry* registry_ = nullptr;
	spa_hook core_listener_{};
	spa_hook registry_listener_{};
	pw_core_events core_events_{};
	pw_registry_events registry_events_{};
	pw_node_events node_events_{};
	pw_metadata_events metadata_events_{};
	pw_stream_events sink_events_{};
	pw_stream_events output_events_{};

	pw_metadata* metadata_ = nullptr;
	uint32_t metadata_id_ = SPA_ID_INVALID;
	spa_hook metadata_listener_{};

	pw_stream* sink_stream_ = nullptr;
	spa_hook sink_listener_{};
	pw_stream* output_stream_ = nullptr;
	spa_hook output_listener_{};
	std::string output_target_;              // target.object of the live output stream
	std::atomic<bool> output_failed_{false};

	std::map<uint32_t, std::unique_ptr<NodeEntry>> nodes_;
	std::string default_sink_;               // effective default (default.audio.sink)
	std::string target_sink_;                // real device FxSound plays to
	int pending_seq_ = -1;
	bool sync_done_ = false;
	std::atomic<bool> core_broken_{false};
	std::chrono::steady_clock::time_point last_reconnect_{};
	bool initialized_ = false;
	int buffer_msecs_ = 0;                   // 0 = let PipeWire choose the quantum

	// Real-time state.
	SpscRing ring_{kRingSamples};
	std::vector<float> scratch_;
	std::vector<float> out_scratch_;
	std::atomic<DfxDsp*> dsp_{nullptr};
	std::atomic<bool> mute_{false};
	std::atomic<bool> ring_reset_{false};
	std::atomic<uint32_t> sink_rate_{0};
	std::atomic<uint32_t> sink_channels_{0};
	uint32_t dsp_rate_ = 0;                  // only touched on the data thread
	uint32_t dsp_channels_ = 0;
	DfxDsp* dsp_configured_for_ = nullptr;

	std::atomic<bool> playback_available_{false};
	std::atomic<bool> devices_changed_{false};

	// Device-change notifier.
	std::thread notifier_;
	std::mutex notify_mutex_;
	std::condition_variable notify_cv_;
	bool notify_pending_ = false;
	bool notify_quit_ = false;
	std::atomic<AudioPassthruCallback*> callback_{nullptr};
};

AudioPassthruPrivate::AudioPassthruPrivate()
	: scratch_(kScratchFrames * kChannels, 0.0f), out_scratch_(kScratchFrames * kChannels, 0.0f)
{
	pw_init(nullptr, nullptr);

	core_events_.version = PW_VERSION_CORE_EVENTS;
	core_events_.done = &AudioPassthruPrivate::onCoreDone;
	core_events_.error = &AudioPassthruPrivate::onCoreError;

	registry_events_.version = PW_VERSION_REGISTRY_EVENTS;
	registry_events_.global = &AudioPassthruPrivate::onRegistryGlobal;
	registry_events_.global_remove = &AudioPassthruPrivate::onRegistryGlobalRemove;

	node_events_.version = PW_VERSION_NODE_EVENTS;
	node_events_.info = &AudioPassthruPrivate::onNodeInfo;

	metadata_events_.version = PW_VERSION_METADATA_EVENTS;
	metadata_events_.property = &AudioPassthruPrivate::onMetadataProperty;

	sink_events_.version = PW_VERSION_STREAM_EVENTS;
	sink_events_.param_changed = &AudioPassthruPrivate::onSinkParamChanged;
	sink_events_.process = &AudioPassthruPrivate::onSinkProcess;

	output_events_.version = PW_VERSION_STREAM_EVENTS;
	output_events_.state_changed = &AudioPassthruPrivate::onOutputStateChanged;
	output_events_.process = &AudioPassthruPrivate::onOutputProcess;
}

AudioPassthruPrivate::~AudioPassthruPrivate()
{
	{
		std::lock_guard<std::mutex> lock(notify_mutex_);
		notify_quit_ = true;
	}
	notify_cv_.notify_all();
	if (notifier_.joinable())
		notifier_.join();

	callback_.store(nullptr);

	std::lock_guard<std::mutex> api_lock(api_mutex_);
	if (loop_ != nullptr && core_ != nullptr && !core_broken_.load())
	{
		// Hand the system default back to the real device and make sure the server has
		// processed it before we disconnect.
		pw_thread_loop_lock(loop_);
		std::string target = target_sink_;
		if (findNodeByName(target) == nullptr || !isRealSink(*findNodeByName(target)))
			target = firstRealSink();
		if (!target.empty() && default_sink_ == kSinkNodeName)
			setDefaultSink(target);
		pw_thread_loop_unlock(loop_);
		roundtrip();
	}

	disconnect();
	pw_deinit();
}

int AudioPassthruPrivate::init()
{
	std::lock_guard<std::mutex> api_lock(api_mutex_);
	if (initialized_)
		return kOkay;

	if (!connect())
		return kNotOkay;

	// The initial enumeration is not a device change: don't report it to the GUI.
	devices_changed_.store(false);
	notify_pending_ = false;

	notifier_ = std::thread(&AudioPassthruPrivate::notifierMain, this);
	initialized_ = true;
	return kOkay;
}

bool AudioPassthruPrivate::connect()
{
	loop_ = pw_thread_loop_new("fxsound-pw", nullptr);
	if (loop_ == nullptr)
		return false;

	context_ = pw_context_new(pw_thread_loop_get_loop(loop_), nullptr, 0);
	if (context_ == nullptr)
	{
		disconnect();
		return false;
	}

	if (pw_thread_loop_start(loop_) < 0)
	{
		disconnect();
		return false;
	}

	pw_thread_loop_lock(loop_);
	core_ = pw_context_connect(context_, nullptr, 0);
	if (core_ == nullptr)
	{
		pw_thread_loop_unlock(loop_);
		std::fprintf(stderr, "FxSound: cannot connect to PipeWire\n");
		disconnect();
		return false;
	}
	core_broken_.store(false);
	pw_core_add_listener(core_, &core_listener_, &core_events_, this);

	registry_ = pw_core_get_registry(core_, PW_VERSION_REGISTRY, 0);
	pw_registry_add_listener(registry_, &registry_listener_, &registry_events_, this);

	bool sink_ok = createSinkStream();
	pw_thread_loop_unlock(loop_);

	if (!sink_ok)
	{
		disconnect();
		return false;
	}

	// First roundtrip delivers the registry globals, the second the node infos we bound.
	// Then wait (up to ~1 s) until our own sink shows up so getSoundDevices() reports it.
	for (int i = 0; i < 20; ++i)
	{
		if (!roundtrip())
		{
			disconnect();
			return false;
		}
		pw_thread_loop_lock(loop_);
		const NodeEntry* sink = findNodeByName(kSinkNodeName);
		bool ready = sink != nullptr && !sink->description.empty() && metadata_ != nullptr;
		pw_thread_loop_unlock(loop_);
		if (ready && i >= 1)
			break;
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	}

	return true;
}

void AudioPassthruPrivate::disconnect()
{
	if (loop_ != nullptr)
	{
		pw_thread_loop_lock(loop_);

		destroyOutputStream();
		if (sink_stream_ != nullptr)
		{
			spa_hook_remove(&sink_listener_);
			pw_stream_destroy(sink_stream_);
			sink_stream_ = nullptr;
		}

		for (auto& kv : nodes_)
		{
			if (kv.second->proxy != nullptr)
			{
				spa_hook_remove(&kv.second->listener);
				pw_proxy_destroy(reinterpret_cast<pw_proxy*>(kv.second->proxy));
			}
		}
		nodes_.clear();

		if (metadata_ != nullptr)
		{
			spa_hook_remove(&metadata_listener_);
			pw_proxy_destroy(reinterpret_cast<pw_proxy*>(metadata_));
			metadata_ = nullptr;
			metadata_id_ = SPA_ID_INVALID;
		}

		if (registry_ != nullptr)
		{
			spa_hook_remove(&registry_listener_);
			pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry_));
			registry_ = nullptr;
		}

		if (core_ != nullptr)
		{
			spa_hook_remove(&core_listener_);
			pw_core_disconnect(core_);
			core_ = nullptr;
		}

		pw_thread_loop_unlock(loop_);
		pw_thread_loop_stop(loop_);
	}

	if (context_ != nullptr)
	{
		pw_context_destroy(context_);
		context_ = nullptr;
	}
	if (loop_ != nullptr)
	{
		pw_thread_loop_destroy(loop_);
		loop_ = nullptr;
	}

	default_sink_.clear();
	playback_available_.store(false);
}

bool AudioPassthruPrivate::roundtrip()
{
	if (loop_ == nullptr || core_ == nullptr)
		return false;

	pw_thread_loop_lock(loop_);
	sync_done_ = false;
	pending_seq_ = pw_core_sync(core_, PW_ID_CORE, pending_seq_);
	bool ok = true;
	while (!sync_done_ && !core_broken_.load())
	{
		if (pw_thread_loop_timed_wait(loop_, 2) != 0)
		{
			ok = false;
			break;
		}
	}
	pw_thread_loop_unlock(loop_);
	return ok && !core_broken_.load();
}

bool AudioPassthruPrivate::createSinkStream()
{
	pw_properties* props = pw_properties_new(
		PW_KEY_MEDIA_TYPE, "Audio",
		PW_KEY_MEDIA_CATEGORY, "Capture",
		PW_KEY_MEDIA_CLASS, "Audio/Sink",
		PW_KEY_NODE_NAME, kSinkNodeName,
		PW_KEY_NODE_DESCRIPTION, kSinkDescription,
		PW_KEY_NODE_VIRTUAL, "true",
		PW_KEY_NODE_GROUP, kNodeGroup,
		"node.link-group", kNodeGroup,
		PW_KEY_PRIORITY_SESSION, "1", // Never preferred by the session manager on its own.
		"audio.position", "FL,FR",
		"monitor.channel-volumes", "true",
		kRoleProp, "sink",
		nullptr);

	sink_stream_ = pw_stream_new(core_, kSinkDescription, props);
	if (sink_stream_ == nullptr)
		return false;
	pw_stream_add_listener(sink_stream_, &sink_listener_, &sink_events_, this);

	uint8_t buffer[1024];
	spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
	spa_audio_info_raw info;
	std::memset(&info, 0, sizeof(info));
	info.format = SPA_AUDIO_FORMAT_F32;
	info.channels = kChannels;
	info.position[0] = SPA_AUDIO_CHANNEL_FL;
	info.position[1] = SPA_AUDIO_CHANNEL_FR;
	const spa_pod* params[1];
	params[0] = spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info);

	int res = pw_stream_connect(sink_stream_, PW_DIRECTION_INPUT, PW_ID_ANY,
		static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS),
		params, 1);
	if (res < 0)
	{
		spa_hook_remove(&sink_listener_);
		pw_stream_destroy(sink_stream_);
		sink_stream_ = nullptr;
		return false;
	}
	return true;
}

bool AudioPassthruPrivate::createOutputStream(const std::string& target)
{
	destroyOutputStream();

	if (target.empty() || target == kSinkNodeName)
		return false;

	pw_properties* props = pw_properties_new(
		PW_KEY_MEDIA_TYPE, "Audio",
		PW_KEY_MEDIA_CATEGORY, "Playback",
		PW_KEY_NODE_NAME, kOutputNodeName,
		PW_KEY_NODE_DESCRIPTION, kOutputDescription,
		PW_KEY_NODE_GROUP, kNodeGroup,
		"node.link-group", kNodeGroup,
		PW_KEY_TARGET_OBJECT, target.c_str(),
		PW_KEY_NODE_DONT_RECONNECT, "true",
		"node.dont-fallback", "true",   // never fall back to the default sink (that is us)
		"node.dont-move", "true",
		"stream.dont-remix", "false",
		kRoleProp, "output",
		nullptr);

	if (buffer_msecs_ > 0)
	{
		uint32_t rate = sink_rate_.load();
		if (rate == 0)
			rate = 48000;
		uint32_t frames = static_cast<uint32_t>(static_cast<uint64_t>(buffer_msecs_) * rate / 1000);
		pw_properties_setf(props, PW_KEY_NODE_LATENCY, "%u/%u", std::max<uint32_t>(frames, 64), rate);
	}

	output_stream_ = pw_stream_new(core_, kOutputDescription, props);
	if (output_stream_ == nullptr)
		return false;
	pw_stream_add_listener(output_stream_, &output_listener_, &output_events_, this);

	uint8_t buffer[1024];
	spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
	spa_audio_info_raw info;
	std::memset(&info, 0, sizeof(info));
	info.format = SPA_AUDIO_FORMAT_F32;
	info.channels = kChannels;
	info.position[0] = SPA_AUDIO_CHANNEL_FL;
	info.position[1] = SPA_AUDIO_CHANNEL_FR;
	uint32_t rate = sink_rate_.load();
	if (rate != 0)
		info.rate = rate; // keep both ends at the sink's rate so no drift between them
	const spa_pod* params[1];
	params[0] = spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info);

	output_failed_.store(false);
	ring_reset_.store(true);

	int res = pw_stream_connect(output_stream_, PW_DIRECTION_OUTPUT, PW_ID_ANY,
		static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS),
		params, 1);
	if (res < 0)
	{
		destroyOutputStream();
		return false;
	}

	output_target_ = target;
	return true;
}

void AudioPassthruPrivate::destroyOutputStream()
{
	if (output_stream_ != nullptr)
	{
		spa_hook_remove(&output_listener_);
		pw_stream_destroy(output_stream_);
		output_stream_ = nullptr;
	}
	output_target_.clear();
}

void AudioPassthruPrivate::setDefaultSink(const std::string& node_name)
{
	if (metadata_ == nullptr || node_name.empty())
		return;
	std::string json = "{ \"name\": \"" + jsonEscape(node_name) + "\" }";
	pw_metadata_set_property(metadata_, PW_ID_CORE, "default.configured.audio.sink", "Spa:String:JSON", json.c_str());
}

const NodeEntry* AudioPassthruPrivate::findNodeByName(const std::string& name) const
{
	if (name.empty())
		return nullptr;
	for (const auto& kv : nodes_)
	{
		if (kv.second->name == name)
			return kv.second.get();
	}
	return nullptr;
}

bool AudioPassthruPrivate::isRealSink(const NodeEntry& n) const
{
	// Virtual sinks (null sinks, other effect chains) are excluded: routing FxSound into them
	// is pointless and can create loops. Bluetooth sinks are loopbacks but are not node.virtual.
	return !n.is_ours && !n.is_virtual && !n.name.empty();
}

std::string AudioPassthruPrivate::firstRealSink() const
{
	if (const NodeEntry* d = findNodeByName(default_sink_))
	{
		if (isRealSink(*d))
			return d->name;
	}
	for (const auto& kv : nodes_)
	{
		if (isRealSink(*kv.second))
			return kv.second->name;
	}
	return {};
}

std::string AudioPassthruPrivate::formFactorFor(const NodeEntry& n)
{
	auto contains = [](const std::string& s, const char* what) { return s.find(what) != std::string::npos; };

	if (contains(n.profile, "hdmi") || contains(n.name, "hdmi"))
		return "HDMI";
	if (contains(n.profile, "iec958") || contains(n.name, "iec958"))
		return "SPDIF";

	const std::string& ff = n.form_factor;
	if (ff == "headphone") return "Headphones";
	if (ff == "headset" || ff == "hands-free") return "Headset";
	if (ff == "handset") return "Handset";
	if (ff == "speaker" || ff == "internal" || ff == "computer") return "Speakers";
	if (ff == "tv" || ff == "monitor") return "HDMI";
	if (ff == "hifi" || ff == "portable" || ff == "car") return "Speakers";

	if (n.api == "bluez5" || contains(n.name, "bluez"))
		return "Headphones";
	if (contains(n.profile, "analog") || contains(n.name, "analog"))
		return "Speakers";
	return "Unknown";
}

std::vector<SoundDevice> AudioPassthruPrivate::getSoundDevices(bool /*active_devices*/)
{
	// PipeWire only lists devices that are present, so every entry is active.
	std::vector<SoundDevice> devices;
	std::lock_guard<std::mutex> api_lock(api_mutex_);
	if (loop_ == nullptr)
		return devices;

	pw_thread_loop_lock(loop_);
	for (const auto& kv : nodes_)
	{
		const NodeEntry& n = *kv.second;
		if (n.name.empty())
			continue;

		SoundDevice d;
		d.pAllDevices = nullptr;
		d.pwszIDPreviousRealDevices[0] = L'\0';
		d.pwszID = utf8ToWide(n.name.c_str());
		std::string friendly = !n.description.empty() ? n.description : (!n.nick.empty() ? n.nick : n.name);
		d.deviceFriendlyName = utf8ToWide(friendly.c_str());
		d.deviceDescription = utf8ToWide(!n.nick.empty() ? n.nick.c_str() : friendly.c_str());
		d.deviceFormFactor = utf8ToWide(formFactorFor(n).c_str());
		d.deviceNumChannel = n.channels != 0 ? static_cast<int>(n.channels) : 2;
		d.isActive = true;
		d.isPlaybackDevice = true;
		d.isCaptureDevice = n.is_ours;      // on Windows the capture endpoint is the DFX device
		d.isDFXDevice = n.is_ours;
		d.isRealDevice = isRealSink(n);
		d.isDefaultDevice = (n.name == default_sink_);
		d.isTargetedRealPlaybackDevice = d.isRealDevice && (n.name == target_sink_);
		if (d.isRealDevice)
		{
			d.pwszIDRealDevices = d.pwszID;
			d.deviceFriendlyNameRealDevices = d.deviceFriendlyName;
			d.deviceDescriptionRealDevices = d.deviceDescription;
		}
		devices.push_back(std::move(d));
	}
	pw_thread_loop_unlock(loop_);

	return devices;
}

int AudioPassthruPrivate::setBufferLength(int i_buffer_length_msecs)
{
	std::lock_guard<std::mutex> api_lock(api_mutex_);
	if (loop_ == nullptr)
		return kNotOkay;
	pw_thread_loop_lock(loop_);
	buffer_msecs_ = std::max(0, i_buffer_length_msecs);
	destroyOutputStream(); // processTimer() recreates it with the new node.latency
	playback_available_.store(false);
	pw_thread_loop_unlock(loop_);
	return kOkay;
}

void AudioPassthruPrivate::setAsPlaybackDevice(const SoundDevice& sound_device)
{
	std::lock_guard<std::mutex> api_lock(api_mutex_);
	if (loop_ == nullptr)
		return;
	std::string name = wideToUtf8(sound_device.pwszID);

	pw_thread_loop_lock(loop_);
	const NodeEntry* n = findNodeByName(name);
	if (n != nullptr && isRealSink(*n))
	{
		// Same as Windows: the selected device becomes the system default. While FxSound is on,
		// processTimer() then adopts it as the target and moves the default to the FxSound sink.
		target_sink_ = name;
		setDefaultSink(name);
	}
	pw_thread_loop_unlock(loop_);
}

void AudioPassthruPrivate::restoreDefaultPlaybackDevice()
{
	std::lock_guard<std::mutex> api_lock(api_mutex_);
	if (loop_ == nullptr)
		return;
	pw_thread_loop_lock(loop_);
	std::string target = target_sink_;
	const NodeEntry* n = findNodeByName(target);
	if (n == nullptr || !isRealSink(*n))
		target = firstRealSink();
	if (!target.empty())
		setDefaultSink(target);
	pw_thread_loop_unlock(loop_);
}

void AudioPassthruPrivate::registerCallback(AudioPassthruCallback* callback)
{
	callback_.store(callback);
}

int AudioPassthruPrivate::processTimer()
{
	std::unique_lock<std::mutex> api_lock(api_mutex_);
	if (!initialized_)
		return kNotOkay;

	// Reconnect if the PipeWire daemon went away (restart, crash).
	if (core_broken_.load())
	{
		auto now = std::chrono::steady_clock::now();
		if (now - last_reconnect_ < kReconnectInterval)
			return kNotOkay;
		last_reconnect_ = now;
		disconnect();
		if (!connect())
			return kNotOkay;
		queueDeviceNotification();
	}

	bool restarted = false;

	pw_thread_loop_lock(loop_);

	if (sink_stream_ == nullptr && !createSinkStream())
	{
		pw_thread_loop_unlock(loop_);
		return kNotOkay;
	}

	const NodeEntry* sink = findNodeByName(kSinkNodeName);

	// If the user picked another real device as system default (desktop settings, wpctl),
	// follow it, exactly like the Windows build does when the default endpoint changes.
	if (sink != nullptr && !default_sink_.empty() && default_sink_ != kSinkNodeName)
	{
		const NodeEntry* d = findNodeByName(default_sink_);
		if (d != nullptr && isRealSink(*d))
			target_sink_ = default_sink_;
	}

	const NodeEntry* target = findNodeByName(target_sink_);
	if (target == nullptr || !isRealSink(*target))
	{
		target_sink_ = firstRealSink();
		target = findNodeByName(target_sink_);
	}

	if (target == nullptr)
	{
		// No real playback device at all: nothing to play to.
		if (output_stream_ != nullptr)
			destroyOutputStream();
		playback_available_.store(false);
	}
	else
	{
		if (output_stream_ == nullptr || output_target_ != target_sink_ || output_failed_.load())
		{
			restarted = createOutputStream(target_sink_);
			playback_available_.store(restarted);
		}
		else
		{
			playback_available_.store(true);
		}

		if (sink != nullptr && default_sink_ != kSinkNodeName)
			setDefaultSink(kSinkNodeName);
	}

	pw_thread_loop_unlock(loop_);
	api_lock.unlock();

	if (restarted)
	{
		if (AudioPassthruCallback* cb = callback_.load())
			cb->onSoundDeviceChange(true);
	}

	return kOkay;
}

void AudioPassthruPrivate::queueDeviceNotification()
{
	devices_changed_.store(true);
	{
		std::lock_guard<std::mutex> lock(notify_mutex_);
		notify_pending_ = true;
	}
	notify_cv_.notify_one();
}

void AudioPassthruPrivate::notifierMain()
{
	std::unique_lock<std::mutex> lock(notify_mutex_);
	while (!notify_quit_)
	{
		notify_cv_.wait(lock, [this] { return notify_pending_ || notify_quit_; });
		if (notify_quit_)
			break;

		// Coalesce bursts (a Bluetooth connect produces several registry events).
		notify_cv_.wait_for(lock, kNotifyDebounce, [this] { return notify_quit_; });
		if (notify_quit_)
			break;
		notify_pending_ = false;

		lock.unlock();
		if (AudioPassthruCallback* cb = callback_.load())
			cb->onSoundDeviceChange(false);
		lock.lock();
	}
}

/* ---------------------------------------------------------------------------------------------
 * PipeWire callbacks: loop thread, loop lock held.
 * ------------------------------------------------------------------------------------------- */

void AudioPassthruPrivate::onCoreDone(void* data, uint32_t id, int seq)
{
	auto* self = static_cast<AudioPassthruPrivate*>(data);
	if (id == PW_ID_CORE && seq == self->pending_seq_)
	{
		self->sync_done_ = true;
		pw_thread_loop_signal(self->loop_, false);
	}
}

void AudioPassthruPrivate::onCoreError(void* data, uint32_t id, int /*seq*/, int res, const char* message)
{
	auto* self = static_cast<AudioPassthruPrivate*>(data);
	std::fprintf(stderr, "FxSound: PipeWire error id=%u res=%d: %s\n", id, res, message ? message : "");
	if (id == PW_ID_CORE && res == -EPIPE)
	{
		self->core_broken_.store(true);
		self->playback_available_.store(false);
		pw_thread_loop_signal(self->loop_, false);
	}
}

void AudioPassthruPrivate::onRegistryGlobal(void* data, uint32_t id, uint32_t /*permissions*/, const char* type, uint32_t /*version*/, const spa_dict* props)
{
	auto* self = static_cast<AudioPassthruPrivate*>(data);

	if (std::strcmp(type, PW_TYPE_INTERFACE_Metadata) == 0)
	{
		const char* name = dictGet(props, PW_KEY_METADATA_NAME);
		if (name != nullptr && std::strcmp(name, "default") == 0 && self->metadata_ == nullptr)
		{
			self->metadata_ = static_cast<pw_metadata*>(pw_registry_bind(self->registry_, id, PW_TYPE_INTERFACE_Metadata, PW_VERSION_METADATA, 0));
			if (self->metadata_ != nullptr)
			{
				self->metadata_id_ = id;
				pw_metadata_add_listener(self->metadata_, &self->metadata_listener_, &self->metadata_events_, self);
			}
		}
		return;
	}

	if (std::strcmp(type, PW_TYPE_INTERFACE_Node) != 0)
		return;

	const char* media_class = dictGet(props, PW_KEY_MEDIA_CLASS);
	if (media_class == nullptr || std::strcmp(media_class, "Audio/Sink") != 0)
		return;

	auto entry = std::make_unique<NodeEntry>();
	entry->id = id;
	entry->owner = self;
	if (const char* v = dictGet(props, PW_KEY_NODE_NAME)) entry->name = v;
	if (const char* v = dictGet(props, PW_KEY_NODE_DESCRIPTION)) entry->description = v;
	if (const char* v = dictGet(props, PW_KEY_NODE_NICK)) entry->nick = v;
	entry->is_ours = (entry->name == kSinkNodeName);

	// Global props are a subset; bind to get audio.channels, node.virtual, profile, etc.
	entry->proxy = static_cast<pw_node*>(pw_registry_bind(self->registry_, id, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0));
	if (entry->proxy != nullptr)
		pw_node_add_listener(entry->proxy, &entry->listener, &self->node_events_, entry.get());

	bool ours = entry->is_ours;
	self->nodes_[id] = std::move(entry);

	if (!ours)
		self->queueDeviceNotification();
}

void AudioPassthruPrivate::onRegistryGlobalRemove(void* data, uint32_t id)
{
	auto* self = static_cast<AudioPassthruPrivate*>(data);

	if (id == self->metadata_id_ && self->metadata_ != nullptr)
	{
		spa_hook_remove(&self->metadata_listener_);
		pw_proxy_destroy(reinterpret_cast<pw_proxy*>(self->metadata_));
		self->metadata_ = nullptr;
		self->metadata_id_ = SPA_ID_INVALID;
		return;
	}

	auto it = self->nodes_.find(id);
	if (it == self->nodes_.end())
		return;

	bool ours = it->second->is_ours;
	if (it->second->proxy != nullptr)
	{
		spa_hook_remove(&it->second->listener);
		pw_proxy_destroy(reinterpret_cast<pw_proxy*>(it->second->proxy));
	}
	if (it->second->name == self->output_target_)
		self->playback_available_.store(false);
	self->nodes_.erase(it);

	if (!ours)
		self->queueDeviceNotification();
}

void AudioPassthruPrivate::onNodeInfo(void* data, const pw_node_info* info)
{
	auto* entry = static_cast<NodeEntry*>(data);
	auto* self = static_cast<AudioPassthruPrivate*>(entry->owner);
	if (info == nullptr || !(info->change_mask & PW_NODE_CHANGE_MASK_PROPS) || info->props == nullptr)
		return;

	const spa_dict* p = info->props;
	std::string old_description = entry->description;

	if (const char* v = dictGet(p, PW_KEY_NODE_NAME)) entry->name = v;
	if (const char* v = dictGet(p, PW_KEY_NODE_DESCRIPTION)) entry->description = v;
	if (const char* v = dictGet(p, PW_KEY_NODE_NICK)) entry->nick = v;
	if (const char* v = dictGet(p, "device.profile.name")) entry->profile = v;
	if (const char* v = dictGet(p, "device.form-factor")) entry->form_factor = v;
	if (const char* v = dictGet(p, "device.api")) entry->api = v;
	entry->is_virtual = isTrue(dictGet(p, PW_KEY_NODE_VIRTUAL));
	entry->is_ours = (entry->name == kSinkNodeName) || (dictGet(p, kRoleProp) != nullptr);

	if (const char* v = dictGet(p, PW_KEY_AUDIO_CHANNELS))
	{
		entry->channels = static_cast<uint32_t>(std::atoi(v));
	}
	else if (const char* pos = dictGet(p, "audio.position"))
	{
		// "[ FL, FR ]" or "FL,FR": count the entries.
		uint32_t count = 0;
		bool in_token = false;
		for (const char* c = pos; *c; ++c)
		{
			bool sep = (*c == ',' || *c == ' ' || *c == '[' || *c == ']');
			if (!sep && !in_token) { ++count; in_token = true; }
			else if (sep) in_token = false;
		}
		entry->channels = count;
	}

	if (!entry->is_ours && entry->description != old_description && !old_description.empty())
		self->queueDeviceNotification();
}

int AudioPassthruPrivate::onMetadataProperty(void* data, uint32_t subject, const char* key, const char* /*type*/, const char* value)
{
	auto* self = static_cast<AudioPassthruPrivate*>(data);
	if (subject != PW_ID_CORE)
		return 0;

	if (key == nullptr)
	{
		// All properties cleared.
		self->default_sink_.clear();
		return 0;
	}

	if (std::strcmp(key, "default.audio.sink") == 0)
		self->default_sink_ = jsonName(value);

	return 0;
}

void AudioPassthruPrivate::onSinkParamChanged(void* data, uint32_t id, const spa_pod* param)
{
	auto* self = static_cast<AudioPassthruPrivate*>(data);
	if (param == nullptr || id != SPA_PARAM_Format)
		return;

	spa_audio_info_raw info;
	std::memset(&info, 0, sizeof(info));
	if (spa_format_audio_raw_parse(param, &info) < 0)
		return;

	uint32_t old_rate = self->sink_rate_.exchange(info.rate);
	self->sink_channels_.store(info.channels);

	// The output stream was negotiated for another rate: rebuild it on the next timer tick.
	if (old_rate != 0 && old_rate != info.rate)
		self->output_failed_.store(true);
}

void AudioPassthruPrivate::onOutputStateChanged(void* data, pw_stream_state /*old*/, pw_stream_state state, const char* error)
{
	auto* self = static_cast<AudioPassthruPrivate*>(data);
	if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED)
	{
		if (error != nullptr)
			std::fprintf(stderr, "FxSound: output stream error: %s\n", error);
		self->output_failed_.store(true);
		self->playback_available_.store(false);
	}
}

/* ---------------------------------------------------------------------------------------------
 * Real-time callbacks: PipeWire data thread. No locks, no allocation, no logging.
 * ------------------------------------------------------------------------------------------- */

void AudioPassthruPrivate::onSinkProcess(void* data)
{
	auto* self = static_cast<AudioPassthruPrivate*>(data);
	pw_buffer* b = pw_stream_dequeue_buffer(self->sink_stream_);
	if (b == nullptr)
		return;

	spa_data* d = &b->buffer->datas[0];
	const uint32_t channels = self->sink_channels_.load(std::memory_order_relaxed);
	const uint32_t rate = self->sink_rate_.load(std::memory_order_relaxed);

	if (d->data != nullptr && d->chunk != nullptr && channels == kChannels && rate != 0)
	{
		uint32_t offset = std::min(d->chunk->offset, d->maxsize);
		uint32_t size = std::min(d->chunk->size, d->maxsize - offset);
		const float* in = static_cast<const float*>(SPA_PTROFF(d->data, offset, void));
		uint32_t frames = size / (sizeof(float) * channels);

		DfxDsp* dsp = self->dsp_.load(std::memory_order_acquire);
		if (dsp != nullptr && (dsp != self->dsp_configured_for_ || rate != self->dsp_rate_ || channels != self->dsp_channels_))
		{
			// 32-bit float interleaved, same as the WASAPI path on Windows.
			dsp->setSignalFormat(32, static_cast<int>(channels), static_cast<int>(rate), 32);
			self->dsp_configured_for_ = dsp;
			self->dsp_rate_ = rate;
			self->dsp_channels_ = channels;
		}

		float* scratch = self->scratch_.data();
		while (frames > 0)
		{
			uint32_t n = std::min(frames, kScratchFrames);
			std::memcpy(scratch, in, n * channels * sizeof(float));
			if (dsp != nullptr)
				dsp->processAudio(reinterpret_cast<short int*>(scratch), reinterpret_cast<short int*>(scratch), static_cast<int>(n), 0);
			self->ring_.write(scratch, n * channels); // drops on overflow (output stalled)
			in += n * channels;
			frames -= n;
		}
	}

	pw_stream_queue_buffer(self->sink_stream_, b);
}

void AudioPassthruPrivate::onOutputProcess(void* data)
{
	auto* self = static_cast<AudioPassthruPrivate*>(data);
	pw_buffer* b = pw_stream_dequeue_buffer(self->output_stream_);
	if (b == nullptr)
		return;

	spa_data* d = &b->buffer->datas[0];
	if (d->data == nullptr)
	{
		pw_stream_queue_buffer(self->output_stream_, b);
		return;
	}

	const uint32_t stride = sizeof(float) * kChannels;
	uint32_t frames = d->maxsize / stride;
	if (b->requested != 0)
		frames = std::min<uint32_t>(frames, static_cast<uint32_t>(b->requested));
	const uint32_t want = frames * kChannels;
	float* out = static_cast<float*>(d->data);

	if (self->ring_reset_.exchange(false, std::memory_order_acq_rel))
		self->ring_.skip(self->ring_.available());

	// Keep latency bounded: if more than two periods are queued, drop the oldest audio.
	uint32_t avail = self->ring_.available();
	if (avail > want * 2)
		self->ring_.skip(avail - want);

	uint32_t got = self->ring_.read(out, want);
	if (got < want)
		std::memset(out + got, 0, (want - got) * sizeof(float));

	if (self->mute_.load(std::memory_order_relaxed))
		std::memset(out, 0, want * sizeof(float));

	d->chunk->offset = 0;
	d->chunk->stride = static_cast<int32_t>(stride);
	d->chunk->size = want * sizeof(float);
	pw_stream_queue_buffer(self->output_stream_, b);
}

/* ---------------------------------------------------------------------------------------------
 * Public wrapper (same API as the Windows build).
 * ------------------------------------------------------------------------------------------- */

AudioPassthru::AudioPassthru() : data_(new AudioPassthruPrivate()) {}

AudioPassthru::~AudioPassthru()
{
	delete data_;
}

int AudioPassthru::init()
{
	try
	{
		return data_->init();
	}
	catch (...)
	{
		return kNotOkay;
	}
}

void AudioPassthru::mute(bool mute)
{
	data_->mute(mute);
}

std::vector<SoundDevice> AudioPassthru::getSoundDevices(bool active_devices)
{
	return data_->getSoundDevices(active_devices);
}

int AudioPassthru::setBufferLength(int i_buffer_length_msecs)
{
	return data_->setBufferLength(i_buffer_length_msecs);
}

int AudioPassthru::processTimer()
{
	int ret = data_->processTimer();
	if (!data_->isPlaybackDeviceAvailable())
		return kNotOkay;
	return ret;
}

void AudioPassthru::setDspProcessingModule(DfxDsp* pDspProcessingModule)
{
	data_->setDspProcessingModule(pDspProcessingModule);
}

void AudioPassthru::setAsPlaybackDevice(const SoundDevice sound_device)
{
	data_->setAsPlaybackDevice(sound_device);
}

void AudioPassthru::registerCallback(AudioPassthruCallback* callback)
{
	data_->registerCallback(callback);
}

bool AudioPassthru::isPlaybackDeviceAvailable()
{
	return data_->isPlaybackDeviceAvailable();
}

bool AudioPassthru::checkDeviceChanges()
{
	return data_->checkDeviceChanges();
}

void AudioPassthru::restoreDefaultPlaybackDevice()
{
	data_->restoreDefaultPlaybackDevice();
}
