// Small fixes for AgIsoStack++ behaviour seen on real terminals.
#pragma once

#include <memory>

namespace isobus
{
	class InternalControlFunction;
}

namespace vtkit
{
	namespace esp
	{
		/// AgIsoStack++ re-claims the address when a terminal requests our
		/// Address Claim (PGN 60928) directly, but its PGN request handler also
		/// NACKs the same request and logs a warning. Ag Leader terminals do
		/// this about once a minute. Call once after creating the control
		/// function; the re-claim still happens, the NACK doesn't.
		void answer_address_claim_requests(const std::shared_ptr<isobus::InternalControlFunction> &icf);
	} // namespace esp
} // namespace vtkit
