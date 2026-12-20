#include "vtkit/platform.hpp"

#include <cstdio>

#if defined(ESP_PLATFORM)
#include "esp_log.h"
#include "esp_timer.h"
#else
#include "isobus/utility/system_timing.hpp"
#endif

namespace vtkit
{
	namespace
	{
		void default_output(char level, const char *tag, const char *text)
		{
			if ('P' == level)
			{
				std::printf("%s\n", text);
			}
			else
			{
				std::printf("%c (%s) %s\n", level, tag, text);
			}
		}

		LogOutput output = default_output;
	} // namespace

	void set_log_output(LogOutput o)
	{
		output = (nullptr != o) ? o : default_output;
	}

#if defined(ESP_PLATFORM)
	std::int64_t now_us()
	{
		return esp_timer_get_time();
	}

	void log(char level, const char *tag, const char *format, ...)
	{
		const esp_log_level_t l = ('E' == level) ? ESP_LOG_ERROR : ('W' == level) ? ESP_LOG_WARN : ('I' == level) ? ESP_LOG_INFO : ESP_LOG_DEBUG;
		if (LOG_LOCAL_LEVEL < l)
		{
			return;
		}
		char text[256];
		va_list args;
		va_start(args, format);
		std::vsnprintf(text, sizeof(text), format, args);
		va_end(args);
		switch (l)
		{
			case ESP_LOG_ERROR:
				ESP_LOGE(tag, "%s", text);
				break;
			case ESP_LOG_WARN:
				ESP_LOGW(tag, "%s", text);
				break;
			case ESP_LOG_INFO:
				ESP_LOGI(tag, "%s", text);
				break;
			default:
				ESP_LOGD(tag, "%s", text);
				break;
		}
	}

	void print(const char *format, ...)
	{
		va_list args;
		va_start(args, format);
		std::vprintf(format, args);
		va_end(args);
		std::printf("\n");
	}
#else
	std::int64_t now_us()
	{
		return static_cast<std::int64_t>(isobus::SystemTiming::get_timestamp_us());
	}

	void log(char level, const char *tag, const char *format, ...)
	{
		char text[256];
		va_list args;
		va_start(args, format);
		std::vsnprintf(text, sizeof(text), format, args);
		va_end(args);
		output(level, tag, text);
	}

	void print(const char *format, ...)
	{
		char text[512];
		va_list args;
		va_start(args, format);
		std::vsnprintf(text, sizeof(text), format, args);
		va_end(args);
		output('P', "", text);
	}
#endif
} // namespace vtkit
