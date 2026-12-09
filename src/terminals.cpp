#include "vtkit/terminals.hpp"

namespace vtkit
{
	namespace
	{
		const TerminalProfile kTerminals[] = {
#include "terminals_data.inc"
		};
	} // namespace

	const TerminalProfile *known_terminals(std::size_t &count)
	{
		count = sizeof(kTerminals) / sizeof(kTerminals[0]);
		return kTerminals;
	}

	const TerminalProfile *match_terminal(std::uint8_t vtVersion, std::uint16_t maskPixels, std::uint16_t softKeyWidth,
	                                      std::uint16_t softKeyHeight, std::uint8_t physicalSoftKeys)
	{
		for (const auto &t : kTerminals)
		{
			if ((t.vtVersion == vtVersion) && (t.maskPixels == maskPixels) && (t.softKeyWidth == softKeyWidth) &&
			    (t.softKeyHeight == softKeyHeight) && (t.physicalSoftKeys == physicalSoftKeys))
			{
				return &t;
			}
		}
		return nullptr;
	}
} // namespace vtkit
