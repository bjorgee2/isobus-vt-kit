#include "vtkit/esp/log_sink.hpp"

#include "isobus/isobus/can_stack_logger.hpp"

#include "esp_log.h"
#include "esp_timer.h"

#include <mutex>

namespace vtkit
{
	namespace esp
	{
		namespace
		{
			std::mutex captureMutex;
			RejectionCapture capture;

			class Sink : public isobus::CANStackLogger
			{
			public:
				void sink_CAN_stack_log(CANStackLogger::LoggingLevel level, const std::string &text) override
				{
					{
						std::lock_guard<std::mutex> lock(captureMutex);
						if (capture.feed(text) && (capture.last().reasons.empty()) && (text.find("Faulty Object") != std::string::npos))
						{
							ESP_LOGE("vt", "terminal rejected the object pool (faulty object %u, parent %u) - run your VT diagnostics for details",
							         capture.last().faultyObject, capture.last().parentObject);
						}
					}
					std::lock_guard<std::mutex> lock(mutex);
					const std::int64_t nowUs = esp_timer_get_time();
					if (text == lastText)
					{
						repeats++;
						if ((nowUs - lastPrintUs) < 5000000)
						{
							return;
						}
						ESP_LOGW("isobus", "(last message repeated %lu times)", static_cast<unsigned long>(repeats));
						repeats = 0;
						lastPrintUs = nowUs;
						return;
					}
					if (repeats > 0)
					{
						ESP_LOGW("isobus", "(last message repeated %lu times)", static_cast<unsigned long>(repeats));
					}
					repeats = 0;
					lastText = text;
					lastPrintUs = nowUs;
					switch (level)
					{
						case LoggingLevel::Debug:
							ESP_LOGD("isobus", "%s", text.c_str());
							break;
						case LoggingLevel::Info:
							ESP_LOGI("isobus", "%s", text.c_str());
							break;
						case LoggingLevel::Warning:
							ESP_LOGW("isobus", "%s", text.c_str());
							break;
						default:
							ESP_LOGE("isobus", "%s", text.c_str());
							break;
					}
				}

			private:
				std::mutex mutex;
				std::string lastText;
				std::uint32_t repeats = 0;
				std::int64_t lastPrintUs = 0;
			};

			Sink sink;
		} // namespace

		void install_log_sink()
		{
			isobus::CANStackLogger::set_can_stack_logger_sink(&sink);
			isobus::CANStackLogger::set_log_level(isobus::CANStackLogger::LoggingLevel::Info);
		}

		std::string vt_rejection_report(const ObjectNamer &namer)
		{
			std::lock_guard<std::mutex> lock(captureMutex);
			return capture.describe(namer);
		}
	} // namespace esp
} // namespace vtkit
