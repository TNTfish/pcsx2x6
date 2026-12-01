#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>

class InputPollingThread
{
public:
	~InputPollingThread() { Stop(); }

	void Start(std::function<void()> poll)
	{
		Stop();
		m_thread = std::jthread([this, poll = std::move(poll)](std::stop_token stop) {
			std::stop_callback wake(stop, [this] { m_wake.notify_all(); });
			auto deadline = std::chrono::steady_clock::now();
			while (!stop.stop_requested())
			{
				poll();
				deadline += std::chrono::milliseconds(1);
				const auto now = std::chrono::steady_clock::now();
				if (deadline < now)
					deadline = now + std::chrono::milliseconds(1);
				std::unique_lock lock(m_mutex);
				m_wake.wait_until(lock, deadline, [&stop] { return stop.stop_requested(); });
			}
		});
	}

	void Stop()
	{
		if (!m_thread.joinable())
			return;
		m_thread.request_stop();
		m_wake.notify_all();
		m_thread.join();
	}

private:
	std::mutex m_mutex;
	std::condition_variable m_wake;
	std::jthread m_thread;
};
