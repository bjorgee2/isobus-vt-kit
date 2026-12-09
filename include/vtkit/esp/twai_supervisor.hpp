// Keeps the ESP32 TWAI (CAN) controller alive.
//
// AgIsoStack++'s TWAI plugin never recovers from bus-off, and frames that
// nobody acknowledges are retried forever, filling the transmit queue
// ("Error sending message: ESP_ERR_TIMEOUT"). Call TwaiSupervisor::tick()
// at ~10 Hz.
#pragma once

#include <cstdint>

namespace vtkit
{
	namespace esp
	{
		class TwaiSupervisor
		{
		public:
			/// Restart after bus-off; drop stale frames after 2 s unacknowledged.
			void tick();
			/// Controller state, error counters and likely causes (console).
			void print(int txPin, int rxPin) const;
			std::uint32_t bus_off_recoveries() const { return busOffRecoveries; }

		private:
			std::int64_t errorPassiveSinceUs = -1;
			std::uint32_t busOffRecoveries = 0;
		};
	} // namespace esp
} // namespace vtkit
