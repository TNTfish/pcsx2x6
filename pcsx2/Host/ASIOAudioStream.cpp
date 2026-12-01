#include "Host/AudioStream.h"
#include "common/Error.h"
#include "fmt/format.h"

#ifdef _WIN32

#include "Host/ASIOBufferSize.h"
#include "Host/AudioControlThread.h"
#include "Host/AudioDeviceResampler.h"
#include "common/Console.h"
#include "common/DynamicLibrary.h"
#include "common/FileSystem.h"
#include "common/Path.h"

#include "portaudio.h"
#include "pa_asio.h"

#include <cmath>
#include <cstring>
#include <mutex>

namespace
{
	struct PortAudioAPI
	{
		DynamicLibrary library;
		decltype(&Pa_Initialize) initialize = nullptr;
		decltype(&Pa_Terminate) terminate = nullptr;
		decltype(&Pa_GetErrorText) error_text = nullptr;
		decltype(&Pa_GetHostApiCount) host_count = nullptr;
		decltype(&Pa_GetHostApiInfo) host_info = nullptr;
		decltype(&Pa_GetDeviceCount) device_count = nullptr;
		decltype(&Pa_GetDeviceInfo) device_info = nullptr;
		decltype(&Pa_IsFormatSupported) format_supported = nullptr;
		decltype(&Pa_OpenStream) open_stream = nullptr;
		decltype(&Pa_CloseStream) close_stream = nullptr;
		decltype(&Pa_StartStream) start_stream = nullptr;
		decltype(&Pa_StopStream) stop_stream = nullptr;
		decltype(&Pa_GetStreamInfo) stream_info = nullptr;
		decltype(&PaAsio_GetAvailableBufferSizes) buffer_sizes = nullptr;

		bool Load(Error* error)
		{
			if (initialize)
				return true;
			const std::string filename = Path::Combine(Path::GetDirectory(FileSystem::GetProgramPath()), "portaudio.dll");
			if (!library.Open(filename.c_str(), error))
			{
				Error::AddPrefix(error, "ASIO requires an x64 PortAudio DLL built with ASIO support beside the executable: ");
				return false;
			}
			if (!library.GetSymbol("Pa_Initialize", &initialize) ||
				!library.GetSymbol("Pa_Terminate", &terminate) ||
				!library.GetSymbol("Pa_GetErrorText", &error_text) ||
				!library.GetSymbol("Pa_GetHostApiCount", &host_count) ||
				!library.GetSymbol("Pa_GetHostApiInfo", &host_info) ||
				!library.GetSymbol("Pa_GetDeviceCount", &device_count) ||
				!library.GetSymbol("Pa_GetDeviceInfo", &device_info) ||
				!library.GetSymbol("Pa_IsFormatSupported", &format_supported) ||
				!library.GetSymbol("Pa_OpenStream", &open_stream) ||
				!library.GetSymbol("Pa_CloseStream", &close_stream) ||
				!library.GetSymbol("Pa_StartStream", &start_stream) ||
				!library.GetSymbol("Pa_StopStream", &stop_stream) ||
				!library.GetSymbol("Pa_GetStreamInfo", &stream_info) ||
				!library.GetSymbol("PaAsio_GetAvailableBufferSizes", &buffer_sizes))
			{
				initialize = nullptr;
				library.Close();
				Error::SetStringView(error, "portaudio.dll is missing required exports, including ASIO support.");
				return false;
			}
			return true;
		}
	};

	PortAudioAPI s_api;
	AudioControlThread s_control;

	class PortAudioContext
	{
	public:
		~PortAudioContext()
		{
			s_control.Run([this] {
				if (m_initialized)
					s_api.terminate();
			});
		}

		bool Initialize(Error* error)
		{
			return s_control.Run([this, error] {
				if (!s_api.Load(error))
					return false;
				const PaError result = s_api.initialize();
				if (result != paNoError)
				{
					Error::SetStringFmt(error, "PortAudio initialization failed: {}", s_api.error_text(result));
					return false;
				}
				m_initialized = true;
				return true;
			});
		}

	private:
		bool m_initialized = false;
	};

	bool IsASIODevice(const PaDeviceInfo* device)
	{
		const PaHostApiInfo* host = device ? s_api.host_info(device->hostApi) : nullptr;
		return host && host->type == paASIO && device->maxOutputChannels >= 2;
	}

	class ASIOAudioStream final : public AudioStream
	{
	public:
		ASIOAudioStream(u32 sample_rate, const AudioStreamParameters& parameters)
			: AudioStream(sample_rate, parameters)
		{
			m_allow_underrun_stretch = false;
		}

		~ASIOAudioStream() override
		{
			s_control.Run([this] {
				if (m_stream)
				{
					s_api.stop_stream(m_stream);
					s_api.close_stream(m_stream);
				}
			});
		}

		bool Initialize(const char* device_name, AudioSynchronizationMode mode, Error* error)
		{
			if (IsExpansionEnabled())
			{
				Error::SetStringView(error, "ASIO currently supports stereo output. Disable audio expansion.");
				return false;
			}
			if (!m_context.Initialize(error))
				return false;
			return s_control.Run([this, device_name, mode, error] {
				PaDeviceIndex selected = paNoDevice;
				const bool specific = device_name && *device_name;
				const PaDeviceIndex count = s_api.device_count();
				for (PaDeviceIndex index = 0; index < count; index++)
				{
					const PaDeviceInfo* device = s_api.device_info(index);
					if (IsASIODevice(device) && (!specific || std::strcmp(device_name, device->name) == 0))
					{
						selected = index;
						break;
					}
				}
				if (selected == paNoDevice)
				{
					Error::SetStringView(error, "Requested ASIO output device was not found. Install its 64-bit ASIO driver and select the device.");
					return false;
				}
				const PaDeviceInfo* device = s_api.device_info(selected);
				PaStreamParameters output{};
				output.device = selected;
				output.channelCount = 2;
				output.sampleFormat = paFloat32;
				output.suggestedLatency = 0.0;
				for (const double rate : {static_cast<double>(m_sample_rate), 48000.0, 44100.0, device->defaultSampleRate})
				{
					if (std::isfinite(rate) && rate >= 8000.0 && rate <= 192000.0 && s_api.format_supported(nullptr, &output, rate) == paFormatIsSupported)
					{
						m_device_rate = static_cast<u32>(rate);
						break;
					}
				}
				if (m_device_rate == 0)
				{
					Error::SetStringView(error, "ASIO device has no supported stereo output sample rate.");
					return false;
				}
				long minimum = 0, maximum = 0, preferred = 0, granularity = 0;
				PaError result = s_api.buffer_sizes(selected, &minimum, &maximum, &preferred, &granularity);
				const long buffer_frames = result == paNoError ? SelectASIOBufferSize(m_parameters.asio_buffer_frames, minimum, maximum, preferred, granularity) : 0;
				if (buffer_frames == 0)
				{
					Error::SetStringView(error, "ASIO device did not report a valid native buffer size.");
					return false;
				}
				m_converter.Initialize(m_sample_rate, m_device_rate);
				BaseInitialize(&StereoSampleReaderImpl, mode);
				result = s_api.open_stream(&m_stream, nullptr, &output, m_device_rate,
					static_cast<unsigned long>(buffer_frames), paClipOff | paDitherOff, Callback, this);
				if (result != paNoError)
				{
					Error::SetStringFmt(error, "ASIO stream open failed: {}", s_api.error_text(result));
					return false;
				}
				const PaStreamInfo* info = s_api.stream_info(m_stream);
				INFO_LOG("ASIO: {}, source={} Hz, device={} Hz, requested={} frames, selected={} frames, driver output latency={} ms",
					device->name, m_sample_rate, m_device_rate, m_parameters.asio_buffer_frames, buffer_frames,
					info ? info->outputLatency * 1000.0 : 0.0);
				result = s_api.start_stream(m_stream);
				if (result != paNoError)
				{
					Error::SetStringFmt(error, "ASIO stream start failed: {}", s_api.error_text(result));
					return false;
				}
				return true;
			});
		}

		void SetPaused(bool paused) override
		{
			if (paused == m_paused || !m_stream)
				return;
			s_control.Run([this, paused] {
				if (paused)
				{
					const PaError result = s_api.stop_stream(m_stream);
					if (result != paNoError && result != paStreamIsStopped)
					{
						ERROR_LOG("ASIO pause failed: {}", s_api.error_text(result));
						return;
					}
					AudioStream::SetPaused(true);
					m_converter.Reset();
				}
				else
				{
					AudioStream::SetPaused(false);
					const PaError result = s_api.start_stream(m_stream);
					if (result != paNoError)
					{
						AudioStream::SetPaused(true);
						ERROR_LOG("ASIO resume failed: {}", s_api.error_text(result));
					}
				}
			});
		}

	private:
		static int Callback(const void*, void* output, unsigned long frames, const PaStreamCallbackTimeInfo*, PaStreamCallbackFlags, void* user)
		{
			auto* stream = static_cast<ASIOAudioStream*>(user);
			if (stream->m_device_rate == stream->m_sample_rate)
				stream->ReadFrames(static_cast<float*>(output), static_cast<u32>(frames));
			else
				stream->m_converter.Process(static_cast<float*>(output), static_cast<u32>(frames),
					[stream](float* samples, unsigned count) { stream->ReadFrames(samples, count); });
			return paContinue;
		}

		PortAudioContext m_context;
		PaStream* m_stream = nullptr;
		AudioDeviceResampler m_converter;
		u32 m_device_rate = 0;
	};
} // namespace

std::unique_ptr<AudioStream> AudioStream::CreateASIOAudioStream(u32 sample_rate, const AudioStreamParameters& parameters,
	const char* device_name, AudioSynchronizationMode mode, Error* error)
{
	auto stream = std::make_unique<ASIOAudioStream>(sample_rate, parameters);
	if (!stream->Initialize(device_name, mode, error))
		return {};
	return stream;
}

std::vector<AudioStream::DeviceInfo> AudioStream::GetASIOOutputDevices()
{
	std::vector<DeviceInfo> devices;
	PortAudioContext context;
	Error error;
	if (!context.Initialize(&error))
	{
		WARNING_LOG("ASIO device enumeration failed: {}", error.GetDescription());
		return devices;
	}
	s_control.Run([&devices] {
		const PaDeviceIndex count = s_api.device_count();
		for (PaDeviceIndex index = 0; index < count; index++)
		{
			const PaDeviceInfo* device = s_api.device_info(index);
			if (IsASIODevice(device))
				devices.emplace_back(device->name, device->name, 0);
		}
	});
	return devices;
}

#else

std::unique_ptr<AudioStream> AudioStream::CreateASIOAudioStream(u32 sample_rate, const AudioStreamParameters& parameters,
	const char* device_name, AudioSynchronizationMode mode, Error* error)
{
	Error::SetStringView(error, "ASIO output is available on Windows only.");
	return {};
}

std::vector<AudioStream::DeviceInfo> AudioStream::GetASIOOutputDevices()
{
	return {};
}

#endif
