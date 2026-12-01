#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>

template <typename Event, std::size_t Capacity>
class InputEventQueue
{
public:
	static_assert(Capacity > 0);

	bool Push(const Event& event)
	{
		std::lock_guard lock(m_mutex);
		if (m_size == Capacity)
		{
			m_dropped++;
			return false;
		}
		m_events[(m_read + m_size) % Capacity] = event;
		m_size++;
		return true;
	}

	bool Peek(Event& event) const
	{
		std::lock_guard lock(m_mutex);
		if (m_size == 0)
			return false;
		event = m_events[m_read];
		return true;
	}

	bool Pop(Event& event)
	{
		std::lock_guard lock(m_mutex);
		if (m_size == 0)
			return false;
		event = m_events[m_read];
		m_read = (m_read + 1) % Capacity;
		m_size--;
		return true;
	}

	void Clear()
	{
		std::lock_guard lock(m_mutex);
		m_read = 0;
		m_size = 0;
	}

	template <typename Predicate>
	void DiscardIf(Predicate predicate)
	{
		std::lock_guard lock(m_mutex);
		std::size_t retained = 0;
		for (std::size_t index = 0; index < m_size; index++)
		{
			const Event& event = m_events[(m_read + index) % Capacity];
			if (!predicate(event))
				m_events[(m_read + retained++) % Capacity] = event;
		}
		m_size = retained;
	}

	std::uint64_t GetDroppedEvents() const
	{
		std::lock_guard lock(m_mutex);
		return m_dropped;
	}

private:
	mutable std::mutex m_mutex;
	std::array<Event, Capacity> m_events{};
	std::size_t m_read = 0;
	std::size_t m_size = 0;
	std::uint64_t m_dropped = 0;
};
