#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

class AudioDeviceResampler
{
public:
	static constexpr unsigned CHANNELS = 2;
	static constexpr unsigned BLOCK_FRAMES = 64;
	static constexpr unsigned TAPS = 32;
	static constexpr unsigned PHASES = 256;

	void Initialize(unsigned source_rate, unsigned device_rate)
	{
		m_step = static_cast<double>(source_rate) / device_rate;
		const double cutoff = std::min(1.0, 1.0 / m_step) * 0.94;
		for (unsigned phase = 0; phase < PHASES; phase++)
		{
			double total = 0.0;
			for (unsigned tap = 0; tap < TAPS; tap++)
			{
				const double distance = static_cast<double>(tap) - TAPS / 2 - static_cast<double>(phase) / PHASES;
				const double argument = std::numbers::pi * distance * cutoff;
				const double sinc = std::abs(argument) < 1e-12 ? 1.0 : std::sin(argument) / argument;
				const double window = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * tap / (TAPS - 1));
				m_coefficients[phase][tap] = static_cast<float>(sinc * window * cutoff);
				total += m_coefficients[phase][tap];
			}
			for (float& coefficient : m_coefficients[phase])
				coefficient /= static_cast<float>(total);
		}
		Reset();
	}

	void Reset()
	{
		m_history.fill(0.0f);
		m_input_position = BLOCK_FRAMES;
		m_history_position = 0;
		m_position = 1.0;
	}

	template <typename Reader>
	void Process(float* output, unsigned frames, Reader&& read)
	{
		for (unsigned frame = 0; frame < frames; frame++)
		{
			while (m_position >= 1.0)
			{
				if (m_input_position == BLOCK_FRAMES)
				{
					read(m_input.data(), BLOCK_FRAMES);
					m_input_position = 0;
				}
				for (unsigned channel = 0; channel < CHANNELS; channel++)
					m_history[m_history_position * CHANNELS + channel] = m_input[m_input_position * CHANNELS + channel];
				m_input_position++;
				m_history_position = (m_history_position + 1) % TAPS;
				m_position -= 1.0;
			}
			const unsigned phase = std::min(static_cast<unsigned>(m_position * PHASES), PHASES - 1);
			for (unsigned channel = 0; channel < CHANNELS; channel++)
			{
				float sample = 0.0f;
				for (unsigned tap = 0; tap < TAPS; tap++)
					sample += m_history[((m_history_position + tap) % TAPS) * CHANNELS + channel] * m_coefficients[phase][tap];
				output[frame * CHANNELS + channel] = sample;
			}
			m_position += m_step;
		}
	}

private:
	std::array<std::array<float, TAPS>, PHASES> m_coefficients{};
	std::array<float, BLOCK_FRAMES * CHANNELS> m_input{};
	std::array<float, TAPS * CHANNELS> m_history{};
	unsigned m_input_position = BLOCK_FRAMES;
	unsigned m_history_position = 0;
	double m_position = 1.0;
	double m_step = 1.0;
};
