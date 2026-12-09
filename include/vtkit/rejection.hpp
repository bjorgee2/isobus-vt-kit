// Decodes a VT's object pool rejection from AgIsoStack++'s log output.
//
// When a terminal rejects a pool, AgIsoStack++ logs
//   "[VT]: Error in end of object pool message.Faulty Object 1180 Faulty Object Parent 103 Pool errors: "
// followed by " - <reason>" lines. Feed every log line to RejectionCapture
// to keep the last report, with object IDs turned into names.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vtkit
{
	struct Rejection
	{
		bool present = false;
		std::uint16_t faultyObject = 0xFFFF;
		std::uint16_t parentObject = 0xFFFF;
		std::vector<std::string> reasons;
	};

	/// Names an object ID for people, e.g. "1180 (row 12 detail bar)".
	using ObjectNamer = std::function<std::string(std::uint16_t)>;

	class RejectionCapture
	{
	public:
		/// Returns true if the line belonged to a rejection report.
		bool feed(const std::string &line);
		const Rejection &last() const { return report; }
		/// Multi-line, human-readable report ("" if none).
		std::string describe(const ObjectNamer &namer = nullptr) const;

	private:
		Rejection report;
		bool collecting = false;
	};
} // namespace vtkit
