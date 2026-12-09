#include "vtkit/rejection.hpp"

#include <cstdlib>

namespace vtkit
{
	namespace
	{
		std::uint16_t id_after(const std::string &line, const std::string &key)
		{
			const std::size_t at = line.find(key);
			if (at == std::string::npos)
			{
				return 0xFFFF;
			}
			const char *start = line.c_str() + at + key.size();
			char *end = nullptr;
			const unsigned long id = std::strtoul(start, &end, 10);
			return (end == start) ? 0xFFFF : static_cast<std::uint16_t>(id); // "NULL" -> 0xFFFF
		}

		std::string name(std::uint16_t id, const ObjectNamer &namer)
		{
			if (id == 0xFFFF)
			{
				return "NULL";
			}
			return namer ? namer(id) : std::to_string(id);
		}
	} // namespace

	bool RejectionCapture::feed(const std::string &line)
	{
		if (line.find("[VT]: Error in end of object pool") != std::string::npos)
		{
			report = Rejection{};
			report.present = true;
			report.faultyObject = id_after(line, "Faulty Object ");
			report.parentObject = id_after(line, "Faulty Object Parent ");
			collecting = true;
			return true;
		}
		if (collecting && (0 == line.rfind(" - ", 0)))
		{
			report.reasons.push_back(line.substr(3));
			return true;
		}
		if (collecting && (line.find("Error(s) occurred") != std::string::npos))
		{
			return true;
		}
		collecting = false;
		return false;
	}

	std::string RejectionCapture::describe(const ObjectNamer &namer) const
	{
		if (!report.present)
		{
			return "";
		}
		std::string text = "Terminal rejected the object pool.\n  faulty object: " + name(report.faultyObject, namer) +
		  "\n  its parent:    " + name(report.parentObject, namer) + "\n  reasons:";
		for (const auto &r : report.reasons)
		{
			text += "\n   - " + r;
		}
		if (report.reasons.empty())
		{
			text += " (none given)";
		}
		return text;
	}
} // namespace vtkit
