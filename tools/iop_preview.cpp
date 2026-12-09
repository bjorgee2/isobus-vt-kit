// Renders every data mask and alarm mask of an object pool file to SVG.
//
//   vtkit_iop_preview <pool.iop> <output dir> [<mask px> <soft key px>]
#include "vtkit/host/render_svg.hpp"
#include "vtkit/host/validate.hpp"

#include "isobus/isobus/isobus_virtual_terminal_objects.hpp"
#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char **argv)
{
	if ((argc != 3) && (argc != 5))
	{
		std::fprintf(stderr, "usage: %s <pool.iop> <output dir> [<mask px> <soft key px>]\n", argv[0]);
		return 2;
	}
	std::ifstream in(argv[1], std::ios::binary);
	std::vector<std::uint8_t> pool((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	vtkit::Target target;
	if (argc == 5)
	{
		target.maskPixels = static_cast<std::uint16_t>(std::atoi(argv[3]));
		target.softKeyWidth = target.softKeyHeight = static_cast<std::uint16_t>(std::atoi(argv[4]));
	}
	const auto check = vtkit::host::validate_pool(pool, target);
	for (const auto &p : check.problems)
	{
		std::printf("warning: %s\n", p.c_str());
	}
	isobus::VirtualTerminalServerManagedWorkingSet ws;
	if (!ws.parse_iop_into_objects(pool.data(), static_cast<std::uint32_t>(pool.size())))
	{
		std::fprintf(stderr, "pool does not parse\n");
		return 1;
	}
	int count = 0;
	for (const auto &entry : ws.get_object_tree())
	{
		const auto t = entry.second->get_object_type();
		if ((t == isobus::VirtualTerminalObjectType::DataMask) || (t == isobus::VirtualTerminalObjectType::AlarmMask))
		{
			const std::string path = std::string(argv[2]) + "/mask_" + std::to_string(entry.first) + ".svg";
			std::ofstream(path) << vtkit::host::render_mask_svg(ws, entry.first, target.maskPixels, target.softKeyWidth);
			count++;
		}
	}
	std::printf("%d masks written to %s (%zu bytes, %zu objects)\n", count, argv[2], pool.size(), ws.get_object_tree().size());
	return 0;
}
