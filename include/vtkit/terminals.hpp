// Known terminals: what each tested VT reports and what we learned about it.
// Data: terminals/terminals.json (generated into src/terminals_data.inc).
#pragma once

#include <cstddef>
#include <cstdint>

namespace vtkit
{
	struct TerminalProfile
	{
		const char *id;
		const char *name;
		std::uint8_t vtVersion;
		std::uint16_t maskPixels;
		std::uint16_t softKeyWidth;
		std::uint16_t softKeyHeight;
		std::uint8_t virtualSoftKeys;
		std::uint8_t physicalSoftKeys;
		std::uint16_t fonts; ///< bit n = FontSize n, 0 = not recorded
		const char *status; ///< "verified", ...
		const char *setup; ///< how to enable the VT on this terminal
		const char *notes; ///< quirks found in testing
	};

	/// All terminals in terminals.json.
	const TerminalProfile *known_terminals(std::size_t &count);

	/// The known terminal that reports exactly these values, or nullptr.
	/// (Terminals don't identify themselves by model on the VT protocol,
	/// so this is a match on what they report.)
	const TerminalProfile *match_terminal(std::uint8_t vtVersion, std::uint16_t maskPixels, std::uint16_t softKeyWidth,
	                                      std::uint16_t softKeyHeight, std::uint8_t physicalSoftKeys);
} // namespace vtkit
