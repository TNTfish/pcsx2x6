#pragma once

#ifdef _WIN32

#include "common/RedtapeWindows.h"

#include <atomic>
#include <functional>
#include <future>
#include <thread>
#include <unordered_map>
#include <unordered_set>

class RawKeyboardInput
{
public:
	using EventHandler = std::function<void(unsigned, bool)>;
	using ResetHandler = std::function<void()>;

	~RawKeyboardInput() { Stop(); }

	bool Start(EventHandler event, ResetHandler reset)
	{
		Stop();
		m_event = std::move(event);
		m_reset = std::move(reset);
		std::promise<bool> ready;
		auto result = ready.get_future();
		m_thread = std::thread([this, &ready] {
			m_pressed.clear();
			const HINSTANCE instance = GetModuleHandleW(nullptr);
			WNDCLASSW window_class{};
			window_class.lpfnWndProc = WindowProc;
			window_class.hInstance = instance;
			window_class.lpszClassName = L"PCSX2DrumKeyboardInput";
			if (!RegisterClassW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
			{
				ready.set_value(false);
				return;
			}
			m_window = CreateWindowExW(0, window_class.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, this);
			RAWINPUTDEVICE device{0x01, 0x06, RIDEV_INPUTSINK | RIDEV_DEVNOTIFY, m_window};
			const bool initialized = m_window && RegisterRawInputDevices(&device, 1, sizeof(device));
			m_running.store(initialized, std::memory_order_release);
			ready.set_value(initialized);
			if (initialized)
			{
				MSG message;
				while (GetMessageW(&message, nullptr, 0, 0) > 0)
				{
					TranslateMessage(&message);
					DispatchMessageW(&message);
				}
				device.dwFlags = RIDEV_REMOVE;
				device.hwndTarget = nullptr;
				RegisterRawInputDevices(&device, 1, sizeof(device));
			}
			if (m_window)
				DestroyWindow(m_window);
			m_running.store(false, std::memory_order_release);
		});
		const bool initialized = result.get();
		if (!initialized)
			Stop();
		return initialized;
	}

	void Stop()
	{
		if (!m_thread.joinable())
			return;
		if (m_running.load(std::memory_order_acquire))
			PostMessageW(m_window, WM_APP, 0, 0);
		m_thread.join();
		m_window = nullptr;
	}

	void SetFocused(bool focused) { m_focused.store(focused, std::memory_order_release); }
	bool IsRunning() const { return m_running.load(std::memory_order_acquire); }

	bool CapturesKey(unsigned key) const
	{
		return m_running.load(std::memory_order_acquire) && m_focused.load(std::memory_order_acquire) && SupportsKey(key);
	}

	static bool SupportsKey(unsigned key)
	{
		return (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9');
	}

private:
	static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM parameter, LPARAM data)
	{
		if (message == WM_NCCREATE)
			SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(data)->lpCreateParams));
		auto* input = reinterpret_cast<RawKeyboardInput*>(GetWindowLongPtrW(window, GWLP_USERDATA));
		if (input)
		{
			if (message == WM_APP)
			{
				PostQuitMessage(0);
				return 0;
			}
			if (message == WM_INPUT_DEVICE_CHANGE)
			{
				input->m_pressed.clear();
				input->m_reset();
			}
			else if (message == WM_INPUT)
			{
				RAWINPUT raw{};
				UINT size = sizeof(raw);
				if (GetRawInputData(reinterpret_cast<HRAWINPUT>(data), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) != UINT(-1) && raw.header.dwType == RIM_TYPEKEYBOARD)
					input->HandleInput(raw.header.hDevice, raw.data.keyboard);
			}
		}
		return DefWindowProcW(window, message, parameter, data);
	}

	void HandleInput(HANDLE device, const RAWKEYBOARD& keyboard)
	{
		const unsigned key = keyboard.VKey;
		if (!SupportsKey(key))
			return;
		const bool pressed = (keyboard.Flags & RI_KEY_BREAK) == 0;
		auto& keys = m_pressed[device];
		const bool changed = pressed ? keys.insert(key).second : keys.erase(key) != 0;
		if (!changed)
			return;
		DWORD foreground_process = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &foreground_process);
		if (!pressed || (m_focused.load(std::memory_order_acquire) && foreground_process == GetCurrentProcessId()))
			m_event(key, pressed);
	}

	EventHandler m_event;
	ResetHandler m_reset;
	std::unordered_map<HANDLE, std::unordered_set<unsigned>> m_pressed;
	std::thread m_thread;
	HWND m_window = nullptr;
	std::atomic<bool> m_running{false};
	std::atomic<bool> m_focused{false};
};

#endif
