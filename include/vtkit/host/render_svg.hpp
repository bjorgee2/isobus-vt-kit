// Draws a data mask / alarm mask (and its soft keys) of a parsed pool as SVG.
// A simplified renderer for reviewing layouts: fonts are approximated.
// For pixel accuracy load the .iop into AgISOVirtualTerminal.
#pragma once

#include <cstdint>
#include <string>

namespace isobus
{
	class VirtualTerminalServerManagedWorkingSet;
}

namespace vtkit
{
	namespace host
	{
		/// `ws` holds the parsed pool (set variable values on its objects first
		/// to show sample data). Sizes are the terminal's, in pixels.
		std::string render_mask_svg(isobus::VirtualTerminalServerManagedWorkingSet &ws, std::uint16_t maskId, std::uint16_t maskPixels,
		                            std::uint16_t softKeyPixels);
	} // namespace host
} // namespace vtkit
