// Checks an object pool the way a terminal would, using AgIsoStack++'s VT
// *server* parser, plus the things terminals have rejected in the field.
#pragma once

#include "vtkit/pool_writer.hpp"

#include <string>
#include <vector>

namespace vtkit
{
	namespace host
	{
		struct ValidationResult
		{
			bool ok = true;
			std::vector<std::string> problems;
		};

		/// Checks:
		///  - the whole pool parses and every object is valid (references resolve)
		///  - everything on a data/alarm mask fits the target's mask, everything
		///    on a key / the working set designator fits the target's soft key
		///  - only fonts the target supports
		///  - VT version 3 targets: no vertical justification (rejected by
		///    version 3 terminals such as the Ag Leader Integra)
		ValidationResult validate_pool(const std::vector<std::uint8_t> &pool, const Target &target);
	} // namespace host
} // namespace vtkit
