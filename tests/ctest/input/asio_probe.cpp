#include "Host/ASIOBufferSize.h"
#include "common/RedtapeWindows.h"
#include "portaudio.h"
#include "pa_asio.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <thread>

struct CallbackState
{
	std::atomic<unsigned> callbacks{0};
	std::atomic<unsigned> underruns{0};
};

static int Silence(const void*, void* output, unsigned long frames, const PaStreamCallbackTimeInfo*, PaStreamCallbackFlags flags, void* user)
{
	std::memset(output, 0, frames * 2 * sizeof(float));
	auto* state = static_cast<CallbackState*>(user);
	state->callbacks.fetch_add(1, std::memory_order_relaxed);
	if (flags & paOutputUnderflow)
		state->underruns.fetch_add(1, std::memory_order_relaxed);
	return paContinue;
}

int main(int count, char** arguments)
{
	if (count < 2)
	{
		std::fprintf(stderr, "Usage: asio_probe <absolute PortAudio DLL path> [ASIO device name]\n");
		return 2;
	}
	HMODULE library = LoadLibraryExA(arguments[1], nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
	if (!library)
	{
		std::fprintf(stderr, "Cannot load DLL: %lu\n", GetLastError());
		return 1;
	}
#define LOAD_API(symbol) \
	const auto symbol = reinterpret_cast<decltype(&::symbol)>(GetProcAddress(library, #symbol)); \
	if (!symbol) \
	return 1
	LOAD_API(Pa_Initialize);
	LOAD_API(Pa_Terminate);
	LOAD_API(Pa_GetErrorText);
	LOAD_API(Pa_GetDeviceCount);
	LOAD_API(Pa_GetDeviceInfo);
	LOAD_API(Pa_GetHostApiInfo);
	LOAD_API(Pa_IsFormatSupported);
	LOAD_API(Pa_OpenStream);
	LOAD_API(Pa_CloseStream);
	LOAD_API(Pa_StartStream);
	LOAD_API(Pa_StopStream);
	LOAD_API(Pa_GetStreamInfo);
	LOAD_API(PaAsio_GetAvailableBufferSizes);
#undef LOAD_API
	const PaError initialized = Pa_Initialize();
	if (initialized != paNoError)
	{
		std::fprintf(stderr, "Initialize: %s\n", Pa_GetErrorText(initialized));
		return 1;
	}
	int failures = 0;
	bool found = count < 3;
	for (PaDeviceIndex index = 0; index < Pa_GetDeviceCount(); index++)
	{
		const PaDeviceInfo* device = Pa_GetDeviceInfo(index);
		if (!device || Pa_GetHostApiInfo(device->hostApi)->type != paASIO)
			continue;
		std::printf("ASIO: %s, outputs=%d, defaultRate=%.0f\n", device->name, device->maxOutputChannels, device->defaultSampleRate);
		if (count < 3 || std::strcmp(arguments[2], device->name) != 0)
			continue;
		found = true;
		long minimum = 0, maximum = 0, preferred = 0, granularity = 0;
		const PaError sizes = PaAsio_GetAvailableBufferSizes(index, &minimum, &maximum, &preferred, &granularity);
		std::printf("Buffers: result=%d, min=%ld, max=%ld, preferred=%ld, granularity=%ld\n", sizes, minimum, maximum, preferred, granularity);
		PaStreamParameters output{};
		output.device = index;
		output.channelCount = 2;
		output.sampleFormat = paFloat32;
		for (double rate : {64000.0, 48000.0, 44100.0})
			std::printf("Rate %.0f: %s\n", rate, Pa_GetErrorText(Pa_IsFormatSupported(nullptr, &output, rate)));
		for (long requested : {64L, 128L})
		{
			const long frames = sizes == paNoError ? SelectASIOBufferSize(requested, minimum, maximum, preferred, granularity) : 0;
			if (frames <= 0)
			{
				failures++;
				continue;
			}
			CallbackState state;
			PaStream* stream = nullptr;
			PaError result = Pa_OpenStream(&stream, nullptr, &output, 48000, frames, paClipOff | paDitherOff, Silence, &state);
			if (result == paNoError)
			{
				const PaStreamInfo* info = Pa_GetStreamInfo(stream);
				std::printf("Requested=%ld, selected=%ld, reported output latency=%.3f ms\n", requested, frames, info->outputLatency * 1000.0);
				result = Pa_StartStream(stream);
				if (result == paNoError)
				{
					std::this_thread::sleep_for(std::chrono::milliseconds(250));
					Pa_StopStream(stream);
					std::printf("Silent callbacks=%u, underruns=%u\n", state.callbacks.load(), state.underruns.load());
					if (state.callbacks.load() == 0)
						failures++;
				}
				Pa_CloseStream(stream);
			}
			if (result != paNoError)
			{
				std::fprintf(stderr, "ASIO test: %s\n", Pa_GetErrorText(result));
				failures++;
			}
		}
	}
	Pa_Terminate();
	FreeLibrary(library);
	return found && failures == 0 ? 0 : 1;
}
