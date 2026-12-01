#pragma once

#include <algorithm>
#include <cstdint>

class JVSPulseLatch
{
public:
	static constexpr std::uint32_t MAX_PENDING_HITS = 32;

	void Reset()
	{
		m_pending = 0;
		m_phase = Phase::Idle;
		m_started_frame = 0;
		m_started_cycle = 0;
	}

	bool Push()
	{
		if (m_pending == MAX_PENDING_HITS)
		{
			m_dropped++;
			return false;
		}
		m_pending++;
		return true;
	}

	std::uint16_t Sample(std::uint64_t frame, std::uint32_t hold_frames, std::uint64_t cycle = 0, std::uint64_t minimum_cycles = 0)
	{
		hold_frames = std::clamp(hold_frames, 1u, 2u);
		if (m_phase == Phase::High && frame - m_started_frame >= hold_frames && cycle - m_started_cycle >= minimum_cycles)
		{
			m_phase = Phase::Low;
			m_started_frame = frame;
			m_started_cycle = cycle;
		}
		else if (m_phase == Phase::Low && frame > m_started_frame)
		{
			m_phase = Phase::Idle;
		}

		if (m_phase == Phase::Idle && m_pending != 0)
		{
			m_pending--;
			m_phase = Phase::High;
			m_started_frame = frame;
			m_started_cycle = cycle;
		}

		return m_phase == Phase::High ? 0xffff : 0;
	}

	std::uint32_t GetPendingHits() const { return m_pending; }
	std::uint64_t GetDroppedHits() const { return m_dropped; }

private:
	enum class Phase
	{
		Idle,
		High,
		Low
	};
	Phase m_phase = Phase::Idle;
	std::uint32_t m_pending = 0;
	std::uint64_t m_started_frame = 0;
	std::uint64_t m_started_cycle = 0;
	std::uint64_t m_dropped = 0;
};
