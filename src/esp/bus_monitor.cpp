#include "vtkit/esp/bus_monitor.hpp"

#include "isobus/isobus/can_NAME.hpp"
#include "isobus/isobus/can_general_parameter_group_numbers.hpp"
#include "isobus/isobus/can_message.hpp"
#include "isobus/isobus/can_network_manager.hpp"

#include "esp_timer.h"

#include <cstdio>

namespace vtkit
{
	namespace esp
	{
		void BusMonitor::begin()
		{
			isobus::CANNetworkManager::CANNetwork.add_global_parameter_group_number_callback(
			  static_cast<std::uint32_t>(isobus::CANLibParameterGroupNumber::VirtualTerminalToECU), &BusMonitor::on_vt_message, this);
		}

		void BusMonitor::on_vt_message(const isobus::CANMessage &message, void *parent)
		{
			auto *self = static_cast<BusMonitor *>(parent);
			if ((message.get_data_length() >= 1) && (message.get_uint8_at(0) == 0xFE)) // VT Status
			{
				self->statusCount++;
				self->statusSource = message.get_identifier().get_source_address();
				self->statusLastMs = static_cast<std::uint32_t>(esp_timer_get_time() / 1000);
			}
		}

		void BusMonitor::print(std::uint8_t ownAddress, bool ownAddressValid, const Labeler &labeler) const
		{
			std::printf("This node: address 0x%02X %s\n", ownAddress, ownAddressValid ? "(claimed)" : "(NOT claimed)");
			std::printf("Control functions seen on the bus:\n");
			int count = 0;
			for (const auto &cf : isobus::CANNetworkManager::CANNetwork.get_control_functions(false))
			{
				if ((nullptr == cf) || !cf->get_address_valid())
				{
					continue;
				}
				const isobus::NAME name = cf->get_NAME();
				const std::uint8_t function = name.get_function_code();
				const char *what = labeler ? labeler(name) : nullptr;
				if (nullptr == what)
				{
					what = (function == static_cast<std::uint8_t>(isobus::NAME::Function::VirtualTerminal)) ? "  <-- VIRTUAL TERMINAL" : "";
				}
				std::printf("  0x%02X  NAME %016llX  function %3u  manufacturer %4u%s\n", cf->get_address(),
				            static_cast<unsigned long long>(name.get_full_name()), function, name.get_manufacturer_code(), what);
				count++;
			}
			if (0 == count)
			{
				std::printf("  (none: nothing else has claimed an address since start-up)\n");
			}
			const std::uint32_t n = statusCount.load();
			if (0 == n)
			{
				std::printf("VT Status messages: NONE received. No Virtual Terminal is active on this bus.\n");
			}
			else
			{
				const std::uint32_t ago = static_cast<std::uint32_t>(esp_timer_get_time() / 1000) - statusLastMs.load();
				std::printf("VT Status messages: %lu received, last from 0x%02X %lu ms ago\n", static_cast<unsigned long>(n),
				            statusSource.load(), static_cast<unsigned long>(ago));
			}
		}
	} // namespace esp
} // namespace vtkit
