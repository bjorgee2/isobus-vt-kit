// AgIsoStack++ log sink.
//
//  - Routes the stack's log into vtkit::log (ESP_LOG on ESP-IDF, the output
//    set with vtkit::set_log_output elsewhere).
//  - Collapses a repeating line (e.g. a CAN error 35 times a second) into
//    one "repeated N times" line every 5 s, so the console stays usable.
//  - Captures a VT's object pool rejection so it can be shown later
//    (vt_rejection_report()).
#pragma once

#include "vtkit/rejection.hpp"

#include <string>

namespace vtkit
{
	/// Install the sink and set the stack's log level to Info.
	void install_log_sink();

	/// The last pool rejection, decoded ("" if none this session).
	std::string vt_rejection_report(const ObjectNamer &namer = nullptr);
} // namespace vtkit
