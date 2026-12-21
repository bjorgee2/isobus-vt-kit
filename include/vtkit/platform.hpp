// What the VT session needs from the platform: a microsecond clock, a log,
// and a mutex. One implementation (src/session/platform.cpp) covers:
//
//  - ESP-IDF: esp_timer and ESP_LOG, std::mutex.
//  - Everything else (Arduino, PC): AgIsoStack++'s SystemTiming (so a test
//    can replace the clock with isobus::SystemTiming::override_time_source)
//    and a log output you can set (set_log_output); printf by default.
//
// Without threads (AgIsoStack++ built with CAN_STACK_DISABLE_THREADS, or
// any Arduino build) the mutex is a no-op and the session runs the VT
// client from poll() instead of a thread of its own.
#pragma once

#include <cstdarg>
#include <cstdint>

#if defined(CAN_STACK_DISABLE_THREADS) || defined(ARDUINO)
#define VTKIT_NO_THREADS 1
#else
#include <mutex>
#endif

namespace vtkit
{
	/// Microseconds since start-up.
	std::int64_t now_us();

	/// Where log lines and diagnostics go on platforms other than ESP-IDF.
	/// `level` is 'E', 'W', 'I', 'D', or 'P' for diagnostics output (print());
	/// `tag` is "" for 'P'. `text` has no trailing newline.
	using LogOutput = void (*)(char level, const char *tag, const char *text);
	/// nullptr restores the default (printf).
	void set_log_output(LogOutput output);

	void log(char level, const char *tag, const char *format, ...) __attribute__((format(printf, 3, 4)));
	/// One line of diagnostics output (print_diagnostics and friends).
	void print(const char *format, ...) __attribute__((format(printf, 1, 2)));

#if defined(VTKIT_NO_THREADS)
	struct Mutex
	{
		void lock() {}
		void unlock() {}
	};
#else
	using Mutex = std::mutex;
#endif

	class Lock
	{
	public:
		explicit Lock(Mutex &m) :
		  mutex(m) { mutex.lock(); }
		~Lock() { mutex.unlock(); }
		Lock(const Lock &) = delete;
		Lock &operator=(const Lock &) = delete;

	private:
		Mutex &mutex;
	};
} // namespace vtkit
