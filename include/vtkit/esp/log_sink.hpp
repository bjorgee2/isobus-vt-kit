// AgIsoStack++ log sink for ESP-IDF.
//
//  - Routes the stack's log into ESP_LOG.
//  - Collapses a repeating line (e.g. a CAN error 35 times a second) into
//    one "repeated N times" line every 5 s, so the console stays usable.
//  - Captures a VT's object pool rejection so it can be shown later
//    (vt_rejection_report()).
#pragma once

#include "vtkit/rejection.hpp"

#include <string>

namespace vtkit
{
	namespace esp
	{
		/// Install the sink and set the stack's log level to Info.
		void install_log_sink();

		/// The last pool rejection, decoded ("" if none this session).
		std::string vt_rejection_report(const ObjectNamer &namer = nullptr);
	} // namespace esp
} // namespace vtkit
