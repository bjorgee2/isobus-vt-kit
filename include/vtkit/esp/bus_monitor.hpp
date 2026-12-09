// "Who is on the bus" diagnostics: every control function heard, with the
// Virtual Terminal marked, and a count of VT Status messages (a VT sends one
// per second while its VT function is on).
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>

namespace isobus
{
	class CANMessage;
	class NAME;
} // namespace isobus

namespace vtkit
{
	namespace esp
	{
		class BusMonitor
		{
		public:
			/// Extra label for a control function, e.g. "(our module)", or nullptr.
			using Labeler = std::function<const char *(const isobus::NAME &name)>;

			/// Start counting VT Status messages. Call after the CAN stack starts.
			void begin();
			std::uint32_t vt_status_count() const { return statusCount.load(); }
			/// Print the control function list and VT Status summary.
			void print(std::uint8_t ownAddress, bool ownAddressValid, const Labeler &labeler = nullptr) const;

		private:
			static void on_vt_message(const isobus::CANMessage &message, void *parent);
			std::atomic<std::uint32_t> statusCount{ 0 };
			std::atomic<std::uint8_t> statusSource{ 0xFE };
			std::atomic<std::uint32_t> statusLastMs{ 0 };
		};
	} // namespace esp
} // namespace vtkit
