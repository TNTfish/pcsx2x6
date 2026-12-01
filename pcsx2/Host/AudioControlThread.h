#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>

class AudioControlThread
{
public:
	AudioControlThread()
		: m_thread([this](std::stop_token stop) {
			std::stop_callback wake(stop, [this] { m_wake.notify_all(); });
			for (;;)
			{
				std::function<void()> operation;
				{
					std::unique_lock lock(m_mutex);
					m_wake.wait(lock, [&] { return stop.stop_requested() || !m_operations.empty(); });
					if (m_operations.empty())
						return;
					operation = std::move(m_operations.front());
					m_operations.pop_front();
				}
				operation();
			}
		})
	{
	}

	~AudioControlThread()
	{
		m_thread.request_stop();
		m_wake.notify_all();
		m_thread.join();
	}

	template <typename Operation>
	auto Run(Operation&& operation) -> std::invoke_result_t<Operation>
	{
		if (std::this_thread::get_id() == m_thread.get_id())
			return operation();
		using Result = std::invoke_result_t<Operation>;
		auto task = std::make_shared<std::packaged_task<Result()>>(std::forward<Operation>(operation));
		auto result = task->get_future();
		{
			std::lock_guard lock(m_mutex);
			m_operations.emplace_back([task] { (*task)(); });
		}
		m_wake.notify_one();
		return result.get();
	}

private:
	std::mutex m_mutex;
	std::condition_variable m_wake;
	std::deque<std::function<void()>> m_operations;
	std::jthread m_thread;
};
