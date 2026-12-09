#include "vtkit/esp/twai_supervisor.hpp"

#include "driver/twai.h"
#include "esp_log.h"
#include "esp_timer.h"

#include <cstdio>

namespace vtkit
{
	namespace esp
	{
		namespace
		{
			const char *TAG = "can";
		}

		void TwaiSupervisor::tick()
		{
			twai_status_info_t st = {};
			if (twai_get_status_info(&st) != ESP_OK)
			{
				return;
			}
			const std::int64_t now = esp_timer_get_time();
			switch (st.state)
			{
				case TWAI_STATE_BUS_OFF:
					ESP_LOGW(TAG, "CAN bus-off (tx errors %lu): recovering", static_cast<unsigned long>(st.tx_error_counter));
					twai_initiate_recovery();
					busOffRecoveries++;
					return;
				case TWAI_STATE_STOPPED:
					if (twai_start() == ESP_OK) // recovery finished
					{
						ESP_LOGI(TAG, "CAN controller restarted");
					}
					return;
				default:
					break;
			}
			if (st.tx_error_counter >= 128)
			{
				if (errorPassiveSinceUs < 0)
				{
					errorPassiveSinceUs = now;
					ESP_LOGW(TAG, "CAN frames are not being acknowledged (tx errors %lu): check wiring and termination",
					         static_cast<unsigned long>(st.tx_error_counter));
				}
				else if ((now - errorPassiveSinceUs) > 2000000)
				{
					twai_clear_transmit_queue(); // send fresh frames once the bus works
					errorPassiveSinceUs = now;
				}
			}
			else
			{
				errorPassiveSinceUs = -1;
			}
		}

		void TwaiSupervisor::print(int txPin, int rxPin) const
		{
			twai_status_info_t st = {};
			if (twai_get_status_info(&st) != ESP_OK)
			{
				std::printf("TWAI driver not running\n");
				return;
			}
			const char *state = "?";
			switch (st.state)
			{
				case TWAI_STATE_STOPPED:
					state = "STOPPED";
					break;
				case TWAI_STATE_RUNNING:
					state = "RUNNING";
					break;
				case TWAI_STATE_BUS_OFF:
					state = "BUS-OFF";
					break;
				case TWAI_STATE_RECOVERING:
					state = "RECOVERING";
					break;
			}
			std::printf("TWAI TX GPIO%d RX GPIO%d: %s\n", txPin, rxPin, state);
			std::printf("  tx error counter %lu, rx error counter %lu, bus-off recoveries %lu\n", static_cast<unsigned long>(st.tx_error_counter),
			            static_cast<unsigned long>(st.rx_error_counter), static_cast<unsigned long>(busOffRecoveries));
			std::printf("  tx failed %lu, rx missed %lu, rx overrun %lu, arbitration lost %lu, bus errors %lu, queued tx %lu rx %lu\n",
			            static_cast<unsigned long>(st.tx_failed_count), static_cast<unsigned long>(st.rx_missed_count),
			            static_cast<unsigned long>(st.rx_overrun_count), static_cast<unsigned long>(st.arb_lost_count),
			            static_cast<unsigned long>(st.bus_error_count), static_cast<unsigned long>(st.msgs_to_tx),
			            static_cast<unsigned long>(st.msgs_to_rx));
			if ((st.tx_error_counter >= 128) || (st.state == TWAI_STATE_BUS_OFF) || (busOffRecoveries > 0))
			{
				std::printf("  -> frames are not being acknowledged: wrong CAN pins for this board,\n"
				            "     no other node on the bus (an analyser must be in normal, not listen-only, mode),\n"
				            "     wrong bit rate on the other node (ISOBUS: 250 kbit/s), CAN_H/CAN_L swapped,\n"
				            "     termination (CAN_H-CAN_L should read ~60 ohm powered off), or no power on the CAN side.\n");
			}
		}
	} // namespace esp
} // namespace vtkit
