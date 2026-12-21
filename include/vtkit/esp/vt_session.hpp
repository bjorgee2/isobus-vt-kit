// The VT session is portable since v0.3.0: see vtkit/vt_session.hpp.
// These names are kept so ESP-IDF projects written for v0.2 build unchanged.
#pragma once

#include "vtkit/vt_session.hpp"

namespace vtkit
{
	namespace esp
	{
		using vtkit::PoolBuilder;
		using vtkit::SessionOptions;
		using vtkit::VtSeen;
		using vtkit::VtSession;
	} // namespace esp
} // namespace vtkit
