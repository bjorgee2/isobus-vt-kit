// Tests that need nothing but the core library.
#include "test_framework.hpp"

#include "demo_pool.hpp"
#include "vtkit/pool_writer.hpp"
#include "vtkit/rejection.hpp"
#include "vtkit/terminals.hpp"

#include <cstring>

using namespace vtkit;

TEST("fonts: pick the largest available font that fits the scaled cell")
{
	// InCommand Go: 82 px keys for a 72 px design. AgIsoStack's table maps
	// 12x16 to 8x12 here; we keep 12x16.
	CHECK(pick_font(FontSize::F12x16, 82.0f / 72.0f, 82.0f / 72.0f, kAllFonts) == FontSize::F12x16);
	// Integra 600 px mask for a 480 design: 12x16 -> 15x20 cell -> 12x16 (16x16 is too wide)
	CHECK(pick_font(FontSize::F12x16, 1.25f, 1.25f, kAllFonts) == FontSize::F12x16);
	CHECK(pick_font(FontSize::F12x16, 1.5f, 1.5f, kAllFonts) == FontSize::F16x24);
	CHECK(pick_font(FontSize::F12x16, 0.5f, 0.5f, kAllFonts) == FontSize::F6x8);
	// Only 6x8/8x8/8x12 available
	CHECK(pick_font(FontSize::F16x24, 1.0f, 1.0f, 0x0007) == FontSize::F8x12);
	// Nothing fits: smallest available
	CHECK(pick_font(FontSize::F6x8, 0.5f, 0.5f, 0x0008) == FontSize::F12x16);
	CHECK(font_pixels(FontSize::F24x32).first == 24);
	CHECK(std::strcmp(to_string(FontSize::F128x192), "128x192") == 0);
}

TEST("pool: same size for every terminal, version and font set")
{
	const auto base = demo::build(Target{});
	CHECK(!base.empty());
	for (std::uint16_t mask : { 200, 480, 600, 800 })
	{
		for (std::uint16_t key : { 40, 60, 72, 82, 100 })
		{
			for (std::uint8_t version : { 3, 4 })
			{
				for (std::uint16_t fonts : { kAllFonts, std::uint16_t(0x0007), std::uint16_t(0x0001) })
				{
					Target t;
					t.maskPixels = mask;
					t.softKeyWidth = key;
					t.softKeyHeight = key;
					t.vtVersion = version;
					t.fontsSupported = fonts;
					CHECK(demo::build(t).size() == base.size());
				}
			}
		}
	}
}

TEST("pool writer: duplicate IDs and oversized lists are errors")
{
	PoolWriter w;
	w.number_variable(5, 0);
	CHECK(w.ok());
	w.number_variable(5, 1);
	CHECK(!w.ok());
	CHECK(w.first_bad_id() == 5);

	PoolWriter w2;
	w2.number_variable(kNullId, 0);
	CHECK(!w2.ok());

	PoolWriter w3;
	std::vector<std::uint16_t> keys(300, 1);
	w3.soft_key_mask(10, 0, keys);
	CHECK(!w3.ok());
}

TEST("pool writer: object types and chosen fonts are recorded")
{
	PoolWriter w(Target{ 3, 480, 82, 82, kAllFonts });
	w.font(400, 1, FontSize::F12x16);
	w.use_soft_key_coordinates();
	w.font(401, 1, FontSize::F12x16);
	CHECK(w.object_types().at(400) == ObjectType::FontAttributes);
	CHECK(w.chosen_font(400) == FontSize::F12x16);
	CHECK(w.chosen_font(401) == FontSize::F12x16);
	CHECK(std::strcmp(to_string(ObjectType::OutputString), "output string") == 0);
}

TEST("pool writer: button and object pointer bytes (ISO 11783-6 Annex A)")
{
	Target big;
	big.maskPixels = 960; // twice the design
	PoolWriter w(big);
	w.object_pointer(700, 701);
	w.button(710, 100, 40, 8, 1, 9, 0x03, { { 700, 5, 6 } });
	const std::vector<std::uint8_t> expected = {
		0xBC, 0x02, 27, 0xBD, 0x02, // object pointer 700 -> 701
		0xC6, 0x02, 6, 200, 0, 80, 0, 8, 1, 9, 0x01, 1, 0, // button 710: 200x80, latchable only (v3)
		0xBC, 0x02, 10, 0, 12, 0 // child 700 at (10, 12)
	};
	CHECK(w.ok());
	CHECK(w.bytes() == expected);
	CHECK(w.object_types().at(710) == ObjectType::Button);
	CHECK(std::strcmp(to_string(ObjectType::ObjectPointer), "object pointer") == 0);

	Target v4;
	v4.vtVersion = 4;
	PoolWriter w4(v4);
	w4.button(710, 100, 40, 8, 1, 9, 0x03, {});
	CHECK(w4.bytes()[10] == 0x03); // version 4 option bits kept
}

TEST("helpers: fit, crc and version label")
{
	CHECK(fit("AB", 4) == "AB  ");
	CHECK(fit("ABCDEF", 3) == "ABC");
	const std::uint8_t text[] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };
	CHECK(crc32(text, sizeof(text)) == 0xCBF43926u); // standard CRC-32 check value
	const auto pool = demo::build(Target{});
	const std::string label = version_label(pool, "LB");
	CHECK(label.size() == 7);
	CHECK(label.rfind("LB", 0) == 0);
	CHECK(version_label(pool, "LB") == label);
}

TEST("terminals: known list and matching")
{
	std::size_t n = 0;
	const TerminalProfile *list = known_terminals(n);
	CHECK(n >= 2);
	bool integra = false;
	for (std::size_t i = 0; i < n; i++)
	{
		integra = integra || (std::strcmp(list[i].id, "agleader-integra") == 0);
		CHECK(list[i].vtVersion >= 2);
		CHECK(list[i].maskPixels > 0);
	}
	CHECK(integra);
	const TerminalProfile *go = match_terminal(3, 480, 82, 82, 12);
	CHECK((go != nullptr) && (std::strcmp(go->id, "agleader-incommand-go") == 0));
	CHECK(match_terminal(3, 480, 82, 82, 10) == nullptr);
	CHECK(match_terminal(4, 600, 72, 72, 10) == nullptr);
}

TEST("rejection: decode AgIsoStack's end of object pool error")
{
	RejectionCapture c;
	CHECK(c.describe().empty());
	CHECK(!c.feed("[VT]: Sent Get Versions"));
	CHECK(c.feed("[VT]: Error in end of object pool message.Faulty Object 1180 Faulty Object Parent 103 Pool errors: "));
	CHECK(c.feed("Error(s) occurred during the IOP parsing process:"));
	CHECK(c.feed(" - Error in the object pool"));
	CHECK(c.feed(" - Method or attribute not supported by the VT"));
	CHECK(!c.feed("[VT]: something else"));
	CHECK(!c.feed(" - not part of the report"));
	const Rejection &r = c.last();
	CHECK(r.present && r.faultyObject == 1180 && r.parentObject == 103);
	CHECK(r.reasons.size() == 2);
	const std::string text = c.describe([](std::uint16_t id) { return std::to_string(id) + " (test)"; });
	CHECK(text.find("1180 (test)") != std::string::npos);
	CHECK(text.find("Method or attribute not supported") != std::string::npos);

	c.feed("[VT]: Error in end of object pool message.Faulty Object NULL Faulty Object Parent NULL Pool errors: ");
	CHECK(c.last().faultyObject == 0xFFFF);
	CHECK(c.describe().find("NULL") != std::string::npos);
}

int main()
{
	return lbtest::run_all();
}
