#include "vtkit/log_sink.hpp"

#include "vtkit/platform.hpp"

#include "isobus/isobus/can_stack_logger.hpp"

namespace vtkit
{
	namespace
	{
		Mutex captureMutex;
		RejectionCapture capture;

		class Sink : public isobus::CANStackLogger
		{
		public:
			void sink_CAN_stack_log(CANStackLogger::LoggingLevel level, const std::string &text) override
			{
				{
					Lock lock(captureMutex);
					if (capture.feed(text) && (capture.last().reasons.empty()) && (text.find("Faulty Object") != std::string::npos))
					{
						log('E', "vt", "terminal rejected the object pool (faulty object %u, parent %u) - run your VT diagnostics for details",
						    capture.last().faultyObject, capture.last().parentObject);
					}
				}
				Lock lock(mutex);
				const std::int64_t nowUs = now_us();
				if (text == lastText)
				{
					repeats++;
					if ((nowUs - lastPrintUs) < 5000000)
					{
						return;
					}
					log('W', "isobus", "(last message repeated %lu times)", static_cast<unsigned long>(repeats));
					repeats = 0;
					lastPrintUs = nowUs;
					return;
				}
				if (repeats > 0)
				{
					log('W', "isobus", "(last message repeated %lu times)", static_cast<unsigned long>(repeats));
				}
				repeats = 0;
				lastText = text;
				lastPrintUs = nowUs;
				switch (level)
				{
					case LoggingLevel::Debug:
						log('D', "isobus", "%s", text.c_str());
						break;
					case LoggingLevel::Info:
						log('I', "isobus", "%s", text.c_str());
						break;
					case LoggingLevel::Warning:
						log('W', "isobus", "%s", text.c_str());
						break;
					default:
						log('E', "isobus", "%s", text.c_str());
						break;
				}
			}

		private:
			Mutex mutex;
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
		Lock lock(captureMutex);
		return capture.describe(namer);
	}
} // namespace vtkit
