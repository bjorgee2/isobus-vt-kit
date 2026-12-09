#include "vtkit/esp/isobus_fixes.hpp"

#include "isobus/isobus/can_general_parameter_group_numbers.hpp"
#include "isobus/isobus/can_internal_control_function.hpp"
#include "isobus/isobus/can_parameter_group_number_request_protocol.hpp"

namespace vtkit
{
	namespace esp
	{
		void answer_address_claim_requests(const std::shared_ptr<isobus::InternalControlFunction> &icf)
		{
			if (nullptr == icf)
			{
				return;
			}
			if (auto pr = icf->get_pgn_request_protocol().lock())
			{
				pr->register_pgn_request_callback(
				  static_cast<std::uint32_t>(isobus::CANLibParameterGroupNumber::AddressClaim),
				  [](std::uint32_t, std::shared_ptr<isobus::ControlFunction>, std::shared_ptr<isobus::ControlFunction>, bool &ack,
				     isobus::AcknowledgementType &, void *) {
					  ack = false; // the address claim itself is the answer
					  return true;
				  },
				  nullptr);
			}
		}
	} // namespace esp
} // namespace vtkit
