// Pool validation with AgIsoStack++'s VT server parser, for every known
// terminal and a few extreme ones.
#include "test_framework.hpp"

#include "demo_pool.hpp"
#include "vtkit/host/render_svg.hpp"
#include "vtkit/host/validate.hpp"
#include "vtkit/terminals.hpp"

#include "isobus/isobus/isobus_virtual_terminal_server_managed_working_set.hpp"

using namespace vtkit;

namespace
{
	std::vector<Target> targets()
	{
		std::vector<Target> list;
		std::size_t n = 0;
		const TerminalProfile *known = known_terminals(n);
		for (std::size_t i = 0; i < n; i++)
		{
			Target t;
			t.vtVersion = known[i].vtVersion;
			t.maskPixels = known[i].maskPixels;
			t.softKeyWidth = known[i].softKeyWidth;
			t.softKeyHeight = known[i].softKeyHeight;
			t.fontsSupported = (0 != known[i].fonts) ? known[i].fonts : kAllFonts;
			list.push_back(t);
		}
		list.push_back(Target{}); // the design itself
		list.push_back(Target{ 3, 240, 60, 40, 0x0007 }); // small, three fonts
		list.push_back(Target{ 4, 800, 100, 100, 0x007F }); // large, version 4
		return list;
	}
} // namespace

TEST("validate: demo pool is valid on every known and extreme terminal")
{
	for (const auto &t : targets())
	{
		const auto pool = demo::build(t);
		const auto r = host::validate_pool(pool, t);
		if (!r.ok)
		{
			std::printf("    target %u px / %ux%u keys / v%u:\n", t.maskPixels, t.softKeyWidth, t.softKeyHeight, t.vtVersion);
			for (const auto &p : r.problems)
			{
				std::printf("      %s\n", p.c_str());
			}
		}
		CHECK(r.ok);
	}
}

TEST("validate: catches what terminals reject")
{
	// A version 4 pool sent to a version 3 terminal (the Ag Leader Integra case)
	Target v4;
	v4.vtVersion = 4;
	const auto pool = demo::build(v4);
	Target v3 = v4;
	v3.vtVersion = 3;
	CHECK(!host::validate_pool(pool, v3).ok);

	// Built for a big screen, shown on a small one
	Target big;
	big.maskPixels = 800;
	Target small;
	small.maskPixels = 240;
	CHECK(!host::validate_pool(demo::build(big), small).ok);

	// Fonts the terminal doesn't have
	Target fewFonts;
	fewFonts.fontsSupported = 0x0001;
	CHECK(!host::validate_pool(demo::build(Target{}), fewFonts).ok);

	CHECK(!host::validate_pool({}, Target{}).ok);
	std::vector<std::uint8_t> broken = demo::build(Target{});
	broken.resize(broken.size() / 2);
	CHECK(!host::validate_pool(broken, Target{}).ok);
}

TEST("render: masks render to SVG")
{
	std::vector<std::uint8_t> pool = demo::build(Target{});
	isobus::VirtualTerminalServerManagedWorkingSet ws;
	CHECK(ws.parse_iop_into_objects(pool.data(), static_cast<std::uint32_t>(pool.size())));
	const std::string svg = host::render_mask_svg(ws, demo::MaskHome, 480, 72);
	CHECK(svg.find("<svg") == 0);
	CHECK(svg.find("HOME") != std::string::npos);
	CHECK(svg.find("NEXT") != std::string::npos);
}

TEST("render: a button draws its frame and what its object pointer points at")
{
	std::vector<std::uint8_t> pool = demo::build(Target{});
	isobus::VirtualTerminalServerManagedWorkingSet ws;
	CHECK(ws.parse_iop_into_objects(pool.data(), static_cast<std::uint32_t>(pool.size())));
	const std::string svg = host::render_mask_svg(ws, demo::MaskForm, 480, 72);
	CHECK(svg.find("STOPPED") != std::string::npos);
	CHECK(svg.find("RUNNING") == std::string::npos);
	CHECK(svg.find("stroke-width='2'/>") != std::string::npos);
}

int main()
{
	return lbtest::run_all();
}
