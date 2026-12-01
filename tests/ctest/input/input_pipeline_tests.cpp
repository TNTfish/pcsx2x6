#include "DEV9/JVSPulseLatch.h"
#include "Input/InputEventQueue.h"
#include "Input/InputPollingThread.h"
#include "Host/ASIOBufferSize.h"
#include "Host/AudioDeviceResampler.h"
#include "Host/AudioControlThread.h"
#ifdef _WIN32
#include "Input/RawKeyboardInput.h"
#endif

#include <gtest/gtest.h>
#include <array>
#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

TEST(JVSPulseLatch, RetainsHitUntilGuestReads)
{
	JVSPulseLatch pulse;
	ASSERT_TRUE(pulse.Push());
	EXPECT_EQ(pulse.Sample(1000, 1), 0xffff);
	EXPECT_EQ(pulse.Sample(1000, 1), 0xffff);
	EXPECT_EQ(pulse.Sample(1001, 1), 0);
}

TEST(JVSPulseLatch, DoesNotReleaseAtVsyncBoundaryBeforeFullPeriod)
{
	JVSPulseLatch pulse;
	pulse.Push();
	pulse.Push();
	EXPECT_EQ(pulse.Sample(10, 1, 900, 100), 0xffff);
	EXPECT_EQ(pulse.Sample(11, 1, 905, 100), 0xffff);
	EXPECT_EQ(pulse.Sample(11, 1, 1000, 100), 0);
	EXPECT_EQ(pulse.Sample(11, 1, 1100, 100), 0);
	EXPECT_EQ(pulse.Sample(12, 1, 1200, 100), 0xffff);
	EXPECT_EQ(pulse.Sample(13, 1, 1205, 100), 0xffff);
}

TEST(JVSPulseLatch, RapidHitsHaveVisibleReleaseFrame)
{
	JVSPulseLatch pulse;
	for (unsigned hit = 0; hit < 4; hit++)
		ASSERT_TRUE(pulse.Push());
	for (unsigned frame = 0; frame < 8; frame++)
	{
		const auto expected = (frame % 2 == 0) ? 0xffff : 0;
		EXPECT_EQ(pulse.Sample(frame, 1), expected);
		EXPECT_EQ(pulse.Sample(frame, 1), expected);
	}
	EXPECT_EQ(pulse.Sample(8, 1), 0);
}

TEST(JVSPulseLatch, HoldsTwoFramesAndDoesNotSkipReleaseAfterStall)
{
	JVSPulseLatch pulse;
	pulse.Push();
	pulse.Push();
	EXPECT_EQ(pulse.Sample(0, 2), 0xffff);
	EXPECT_EQ(pulse.Sample(1, 2), 0xffff);
	EXPECT_EQ(pulse.Sample(10, 2), 0);
	EXPECT_EQ(pulse.Sample(10, 2), 0);
	EXPECT_EQ(pulse.Sample(11, 2), 0xffff);
}

TEST(JVSPulseLatch, IndependentSimultaneousChannels)
{
	std::array<JVSPulseLatch, 8> pulses;
	pulses[0].Push();
	pulses[3].Push();
	for (unsigned channel = 0; channel < pulses.size(); channel++)
		EXPECT_EQ(pulses[channel].Sample(0, 1), channel == 0 || channel == 3 ? 0xffff : 0);
}

TEST(JVSPulseLatch, ResetCancelsActiveAndPendingHits)
{
	JVSPulseLatch pulse;
	pulse.Push();
	pulse.Push();
	pulse.Sample(1, 1);
	pulse.Reset();
	EXPECT_EQ(pulse.GetPendingHits(), 0u);
	EXPECT_EQ(pulse.Sample(2, 1), 0);
}

TEST(JVSPulseLatch, BoundedOverflowIsCounted)
{
	JVSPulseLatch pulse;
	for (unsigned hit = 0; hit < JVSPulseLatch::MAX_PENDING_HITS; hit++)
		ASSERT_TRUE(pulse.Push());
	EXPECT_FALSE(pulse.Push());
	EXPECT_EQ(pulse.GetDroppedHits(), 1u);
}

TEST(InputEventQueue, FifoWrapOverflowAndReset)
{
	InputEventQueue<unsigned, 3> queue;
	unsigned value = 0;
	EXPECT_FALSE(queue.Peek(value));
	EXPECT_FALSE(queue.Pop(value));
	for (unsigned event = 0; event < 3; event++)
		EXPECT_TRUE(queue.Push(event));
	EXPECT_FALSE(queue.Push(3));
	EXPECT_EQ(queue.GetDroppedEvents(), 1u);
	ASSERT_TRUE(queue.Peek(value));
	EXPECT_EQ(value, 0u);
	ASSERT_TRUE(queue.Pop(value));
	EXPECT_EQ(value, 0u);
	EXPECT_TRUE(queue.Push(3));
	for (unsigned event = 1; event < 4; event++)
	{
		ASSERT_TRUE(queue.Pop(value));
		EXPECT_EQ(value, event);
	}
	queue.Push(10);
	queue.Clear();
	EXPECT_FALSE(queue.Pop(value));
}

TEST(InputEventQueue, ResetRetainsDeviceEventsInOrderAfterWrap)
{
	InputEventQueue<unsigned, 4> queue;
	unsigned value = 0;
	queue.Push(1);
	queue.Push(2);
	queue.Pop(value);
	queue.Push(3);
	queue.Push(4);
	queue.Push(5);
	queue.DiscardIf([](unsigned event) { return event % 2 != 0; });
	ASSERT_TRUE(queue.Pop(value));
	EXPECT_EQ(value, 2u);
	ASSERT_TRUE(queue.Pop(value));
	EXPECT_EQ(value, 4u);
	EXPECT_FALSE(queue.Pop(value));
}

TEST(InputEventQueue, MultipleProducersPreserveEveryEvent)
{
	InputEventQueue<unsigned, 64> queue;
	std::array<std::jthread, 4> producers;
	for (unsigned producer = 0; producer < producers.size(); producer++)
	{
		producers[producer] = std::jthread([producer, &queue] {
			for (unsigned event = 0; event < 1000; event++)
			{
				while (!queue.Push(producer * 1000 + event))
					std::this_thread::yield();
			}
		});
	}
	std::array<unsigned, 4> next{};
	for (unsigned received = 0; received < 4000;)
	{
		unsigned value;
		if (!queue.Pop(value))
		{
			std::this_thread::yield();
			continue;
		}
		ASSERT_LT(value / 1000, next.size());
		EXPECT_EQ(value % 1000, next[value / 1000]++);
		received++;
	}
}

TEST(InputPollingThread, StopsBeforeCapturedStateIsDestroyed)
{
	InputPollingThread worker;
	std::atomic<unsigned> polls{0};
	worker.Start([&polls] { polls.fetch_add(1); polls.notify_one(); });
	polls.wait(0);
	worker.Stop();
	const unsigned stopped_count = polls.load();
	std::this_thread::sleep_for(std::chrono::milliseconds(5));
	EXPECT_EQ(polls.load(), stopped_count);
	worker.Start([&polls] { polls.fetch_add(1); polls.notify_one(); });
	polls.wait(stopped_count);
	worker.Stop();
	EXPECT_GT(polls.load(), stopped_count);
}

TEST(ASIOBufferSize, HandlesNativeDriverConstraints)
{
	EXPECT_EQ(SelectASIOBufferSize(64, 32, 2048, 256, -1), 64);
	EXPECT_EQ(SelectASIOBufferSize(65, 32, 2048, 256, -1), 128);
	EXPECT_EQ(SelectASIOBufferSize(64, 128, 1024, 256, -1), 128);
	EXPECT_EQ(SelectASIOBufferSize(0, 32, 1024, 256, -1), 256);
	EXPECT_EQ(SelectASIOBufferSize(65, 32, 1024, 256, 32), 96);
	EXPECT_EQ(SelectASIOBufferSize(64, 256, 256, 256, 0), 256);
	EXPECT_EQ(SelectASIOBufferSize(64, 0, 1024, 256, -1), 0);
}

TEST(AudioDeviceResampler, Converts64KTo48KWithoutChangingPitch)
{
	AudioDeviceResampler converter;
	converter.Initialize(64000, 48000);
	unsigned source_frames = 0;
	auto reader = [&source_frames](float* output, unsigned frames) {
		for (unsigned frame = 0; frame < frames; frame++, source_frames++)
		{
			const float sample = static_cast<float>(std::sin(2.0 * std::numbers::pi * 1000.0 * source_frames / 64000.0));
			output[frame * 2] = sample;
			output[frame * 2 + 1] = -sample;
		}
	};
	std::vector<float> output(48000 * 2);
	for (unsigned offset = 0; offset < 48000;)
	{
		const unsigned count = std::min(127u, 48000 - offset);
		converter.Process(output.data() + offset * 2, count, reader);
		offset += count;
	}
	EXPECT_GE(source_frames, 63999u);
	EXPECT_LE(source_frames, 64064u);
	unsigned crossings = 0;
	double power = 0.0;
	for (unsigned frame = 480; frame < 48000; frame++)
	{
		EXPECT_FLOAT_EQ(output[frame * 2], -output[frame * 2 + 1]);
		if (output[(frame - 1) * 2] <= 0.0f && output[frame * 2] > 0.0f)
			crossings++;
		power += output[frame * 2] * output[frame * 2];
	}
	EXPECT_NEAR(crossings, 990, 1);
	EXPECT_NEAR(power / 47520, 0.5, 0.02);
}

TEST(AudioDeviceResampler, CallbackBoundariesAndResetAreDeterministic)
{
	AudioDeviceResampler converter;
	converter.Initialize(64000, 44100);
	auto reader = [](float* output, unsigned frames) { std::fill_n(output, frames * 2, 0.5f); };
	std::array<float, 1024> whole{};
	std::array<float, 1024> split{};
	converter.Process(whole.data(), 512, reader);
	converter.Reset();
	converter.Process(split.data(), 17, reader);
	converter.Process(split.data() + 34, 495, reader);
	EXPECT_EQ(whole, split);
	EXPECT_NEAR(whole.back(), 0.5f, 1e-5f);
}

TEST(AudioControlThread, AllDriverOperationsUseOneThread)
{
	AudioControlThread control;
	const auto driver_thread = control.Run([] { return std::this_thread::get_id(); });
	EXPECT_NE(driver_thread, std::this_thread::get_id());
	std::array<std::jthread, 4> callers;
	for (auto& caller : callers)
	{
		caller = std::jthread([&] {
			EXPECT_EQ(control.Run([] { return std::this_thread::get_id(); }), driver_thread);
		});
	}
	EXPECT_EQ(control.Run([&] { return control.Run([] { return 123; }); }), 123);
}

#ifdef _WIN32
TEST(RawKeyboardInput, RepeatedStartAndStopReleasesWindowsResources)
{
	RawKeyboardInput keyboard;
	for (unsigned iteration = 0; iteration < 2; iteration++)
	{
		ASSERT_TRUE(keyboard.Start([](unsigned, bool) {}, [] {}));
		EXPECT_TRUE(keyboard.IsRunning());
		keyboard.SetFocused(true);
		EXPECT_TRUE(keyboard.CapturesKey('D'));
		EXPECT_FALSE(keyboard.CapturesKey(0x01000000));
		keyboard.SetFocused(false);
		EXPECT_FALSE(keyboard.CapturesKey('D'));
		keyboard.Stop();
		EXPECT_FALSE(keyboard.IsRunning());
	}
}
#endif
