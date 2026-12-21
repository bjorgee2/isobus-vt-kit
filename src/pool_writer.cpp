#include "vtkit/pool_writer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace vtkit
{
	namespace
	{
		constexpr std::pair<int, int> kFontPixels[15] = { { 6, 8 }, { 8, 8 }, { 8, 12 }, { 12, 16 }, { 16, 16 }, { 16, 24 }, { 24, 32 }, { 32, 32 },
			                                            { 32, 48 }, { 48, 64 }, { 64, 64 }, { 64, 96 }, { 96, 128 }, { 128, 128 }, { 128, 192 } };

		int wrapped_lines(const std::string &text, int perLine)
		{
			std::istringstream words(text);
			std::string word;
			int lines = 1;
			int used = 0;
			while (words >> word)
			{
				const int len = static_cast<int>(word.size());
				if ((used > 0) && (used + 1 + len > perLine))
				{
					lines++;
					used = 0;
				}
				used += (used > 0 ? 1 : 0) + len;
			}
			return lines;
		}
	} // namespace

	const char *to_string(ObjectType type)
	{
		switch (type)
		{
			case ObjectType::WorkingSet:
				return "working set";
			case ObjectType::DataMask:
				return "data mask";
			case ObjectType::AlarmMask:
				return "alarm mask";
			case ObjectType::Container:
				return "container";
			case ObjectType::SoftKeyMask:
				return "soft key mask";
			case ObjectType::Key:
				return "key";
			case ObjectType::Button:
				return "button";
			case ObjectType::InputNumber:
				return "input number";
			case ObjectType::InputList:
				return "input list";
			case ObjectType::OutputString:
				return "output string";
			case ObjectType::OutputNumber:
				return "output number";
			case ObjectType::OutputRectangle:
				return "output rectangle";
			case ObjectType::LinearBarGraph:
				return "linear bar graph";
			case ObjectType::NumberVariable:
				return "number variable";
			case ObjectType::StringVariable:
				return "string variable";
			case ObjectType::FontAttributes:
				return "font attributes";
			case ObjectType::LineAttributes:
				return "line attributes";
			case ObjectType::FillAttributes:
				return "fill attributes";
			case ObjectType::ObjectPointer:
				return "object pointer";
		}
		return "object";
	}

	std::pair<int, int> font_pixels(FontSize size)
	{
		const auto i = static_cast<std::uint8_t>(size);
		return (i < 15) ? kFontPixels[i] : kFontPixels[0];
	}

	const char *to_string(FontSize size)
	{
		static const char *names[] = { "6x8", "8x8", "8x12", "12x16", "16x16", "16x24", "24x32", "32x32",
			                           "32x48", "48x64", "64x64", "64x96", "96x128", "128x128", "128x192" };
		const auto i = static_cast<std::uint8_t>(size);
		return (i < 15) ? names[i] : "?";
	}

	FontSize pick_font(FontSize designed, float sx, float sy, std::uint16_t supported)
	{
		const auto d = font_pixels(designed);
		const float maxW = static_cast<float>(d.first) * sx + 0.01f;
		const float maxH = static_cast<float>(d.second) * sy + 0.01f;
		int best = -1;
		int smallest = -1;
		for (int i = 0; i < 15; i++)
		{
			if (0 == (supported & (1u << i)))
			{
				continue;
			}
			if (smallest < 0)
			{
				smallest = i;
			}
			const auto f = kFontPixels[i];
			if ((static_cast<float>(f.first) <= maxW) && (static_cast<float>(f.second) <= maxH))
			{
				if ((best < 0) || (f.second > kFontPixels[best].second) ||
				    ((f.second == kFontPixels[best].second) && (f.first > kFontPixels[best].first)))
				{
					best = i;
				}
			}
		}
		if (best >= 0)
		{
			return static_cast<FontSize>(best);
		}
		return static_cast<FontSize>((smallest >= 0) ? smallest : 0);
	}

	// ---------------------------------------------------------------- PoolWriter

	PoolWriter::PoolWriter(const Target &t, const Design &d) :
	  target(t), design(d)
	{
		if (0 == target.fontsSupported)
		{
			target.fontsSupported = kAllFonts; // terminal said nothing: assume all
		}
		use_mask_coordinates();
	}

	void PoolWriter::use_mask_coordinates()
	{
		sx = sy = static_cast<float>(target.maskPixels) / static_cast<float>(design.maskPixels);
	}

	void PoolWriter::use_soft_key_coordinates()
	{
		sx = static_cast<float>(target.softKeyWidth) / static_cast<float>(design.softKeyPixels);
		sy = static_cast<float>(target.softKeyHeight) / static_cast<float>(design.softKeyPixels);
	}

	std::uint16_t PoolWriter::scale_x(int v) const
	{
		return static_cast<std::uint16_t>(std::max(1, static_cast<int>(std::floor(static_cast<float>(v) * sx))));
	}

	std::uint16_t PoolWriter::scale_y(int v) const
	{
		return static_cast<std::uint16_t>(std::max(1, static_cast<int>(std::floor(static_cast<float>(v) * sy))));
	}

	void PoolWriter::u16(std::uint16_t v)
	{
		u8(static_cast<std::uint8_t>(v & 0xFF));
		u8(static_cast<std::uint8_t>(v >> 8));
	}

	void PoolWriter::u32(std::uint32_t v)
	{
		u16(static_cast<std::uint16_t>(v & 0xFFFF));
		u16(static_cast<std::uint16_t>(v >> 16));
	}

	void PoolWriter::f32(float v)
	{
		std::uint32_t raw;
		std::memcpy(&raw, &v, sizeof(raw));
		u32(raw);
	}

	void PoolWriter::header(std::uint16_t id, ObjectType type)
	{
		if ((id == kNullId) || !ids.insert(id).second)
		{
			failed = true; // duplicate or invalid ID
			if (firstBadId == kNullId)
			{
				firstBadId = id;
			}
		}
		types[id] = type;
		u16(id);
		u8(static_cast<std::uint8_t>(type));
	}

	void PoolWriter::children(const std::vector<Child> &list)
	{
		for (const auto &c : list)
		{
			auto off = yOffset.find(c.id);
			u16(c.id);
			i16(static_cast<std::int16_t>(std::floor(static_cast<float>(c.x) * sx)));
			i16(static_cast<std::int16_t>(std::floor(static_cast<float>(c.y) * sy) + ((off != yOffset.end()) ? off->second : 0)));
		}
	}

	std::uint8_t PoolWriter::count(std::size_t n)
	{
		if (n > 255)
		{
			failed = true;
			return 255;
		}
		return static_cast<std::uint8_t>(n);
	}

	FontSize PoolWriter::chosen_font(std::uint16_t fontId) const
	{
		auto it = fonts.find(fontId);
		return (it != fonts.end()) ? it->second : FontSize::F6x8;
	}

	// VT version 3 terminals have no vertical justification: bits 2-3 of the
	// justification byte are reserved there, and a strict VT (Ag Leader
	// Integra) rejects the whole pool. So the pool never sets them for v3.
	// Instead, a "vertically centred" object is made just tall enough for
	// its text and shifted down by half the spare height where it is placed.
	std::uint16_t PoolWriter::vertical_centre(std::uint16_t id, std::uint16_t w, std::uint16_t h, std::uint16_t font, std::uint8_t &justification,
	                                          std::uint8_t options, const std::string &value, bool opaque)
	{
		if (target.vtVersion >= 4)
		{
			return h; // the VT centres the text itself
		}
		const bool wanted = (justification & 0x0C) != 0;
		justification = static_cast<std::uint8_t>(justification & 0x03);
		auto f = fonts.find(font);
		if (!wanted || (f == fonts.end()))
		{
			return h;
		}
		const auto px = font_pixels(f->second);
		int lines = 1;
		if ((options & text::AutoWrap) && !value.empty())
		{
			lines = wrapped_lines(value, std::max(1, w / px.first));
		}
		const int content = lines * px.second + (opaque ? 2 : 0);
		if (content >= h)
		{
			return h;
		}
		yOffset[id] = static_cast<std::int16_t>((h - content) / 2);
		return static_cast<std::uint16_t>(content);
	}

	void PoolWriter::working_set(std::uint16_t id, std::uint8_t bg, std::uint16_t activeMask, const std::vector<Child> &kids)
	{
		header(id, ObjectType::WorkingSet);
		u8(bg);
		u8(1); // selectable
		u16(activeMask);
		u8(count(kids.size()));
		u8(0); // macros
		u8(0); // languages
		children(kids);
	}

	void PoolWriter::data_mask(std::uint16_t id, std::uint8_t bg, std::uint16_t softKeys, const std::vector<Child> &kids)
	{
		header(id, ObjectType::DataMask);
		u8(bg);
		u16(softKeys);
		u8(count(kids.size()));
		u8(0); // macros
		children(kids);
	}

	void PoolWriter::alarm_mask(std::uint16_t id, std::uint8_t bg, std::uint16_t softKeys, std::uint8_t priority, std::uint8_t acoustic, const std::vector<Child> &kids)
	{
		header(id, ObjectType::AlarmMask);
		u8(bg);
		u16(softKeys);
		u8(priority);
		u8(acoustic);
		u8(count(kids.size()));
		u8(0); // macros
		children(kids);
	}

	void PoolWriter::soft_key_mask(std::uint16_t id, std::uint8_t bg, const std::vector<std::uint16_t> &keys)
	{
		header(id, ObjectType::SoftKeyMask);
		u8(bg);
		u8(count(keys.size()));
		u8(0); // macros
		for (auto k : keys)
		{
			u16(k);
		}
	}

	void PoolWriter::key(std::uint16_t id, std::uint8_t bg, std::uint8_t keyCode, const std::vector<Child> &kids)
	{
		header(id, ObjectType::Key);
		u8(bg);
		u8(keyCode);
		u8(count(kids.size()));
		u8(0); // macros
		children(kids);
	}

	void PoolWriter::button(std::uint16_t id, std::uint16_t w, std::uint16_t h, std::uint8_t bg, std::uint8_t border, std::uint8_t keyCode,
	                        std::uint8_t options, const std::vector<Child> &kids)
	{
		w = scale_x(w);
		h = scale_y(h);
		objectHeight[id] = h;
		header(id, ObjectType::Button);
		u16(w);
		u16(h);
		u8(bg);
		u8(border);
		u8(keyCode);
		u8((target.vtVersion >= 4) ? options : static_cast<std::uint8_t>(options & 0x01));
		u8(count(kids.size()));
		u8(0); // macros
		children(kids);
	}

	void PoolWriter::object_pointer(std::uint16_t id, std::uint16_t value)
	{
		header(id, ObjectType::ObjectPointer);
		u16(value);
	}

	void PoolWriter::output_string(std::uint16_t id, std::uint16_t w, std::uint16_t h, std::uint8_t bg, std::uint16_t font, std::uint8_t options,
	                               std::uint16_t variable, std::uint8_t justification, const std::string &value)
	{
		w = scale_x(w);
		h = scale_y(h);
		h = vertical_centre(id, w, h, font, justification, options, value, (options & text::Transparent) == 0);
		objectHeight[id] = h;
		header(id, ObjectType::OutputString);
		u16(w);
		u16(h);
		u8(bg);
		u16(font);
		u8(options);
		u16(variable);
		u8(justification);
		u16(static_cast<std::uint16_t>(value.size()));
		for (char c : value)
		{
			u8(static_cast<std::uint8_t>(c));
		}
		u8(0); // macros
	}

	void PoolWriter::output_number(std::uint16_t id, std::uint16_t w, std::uint16_t h, std::uint8_t bg, std::uint16_t font, std::uint8_t options,
	                               std::uint16_t variable, float scale, std::uint8_t decimals, std::uint8_t justification, std::uint32_t value)
	{
		w = scale_x(w);
		h = scale_y(h);
		h = vertical_centre(id, w, h, font, justification, options, "", (options & text::Transparent) == 0);
		header(id, ObjectType::OutputNumber);
		u16(w);
		u16(h);
		u8(bg);
		u16(font);
		u8(options);
		u16(variable);
		u32(value); // unused when a variable is referenced
		u32(0); // offset
		f32(scale);
		u8(decimals);
		u8(0); // format: fixed decimal
		u8(justification);
		u8(0); // macros
	}

	void PoolWriter::input_number(std::uint16_t id, std::uint16_t w, std::uint16_t h, std::uint8_t bg, std::uint16_t font, std::uint16_t variable,
	                              std::uint32_t minValue, std::uint32_t maxValue, float scale, std::uint8_t decimals, std::uint8_t justification,
	                              std::uint32_t value)
	{
		w = scale_x(w);
		h = scale_y(h);
		h = vertical_centre(id, w, h, font, justification, 0, "", true);
		header(id, ObjectType::InputNumber);
		u16(w);
		u16(h);
		u8(bg);
		u16(font);
		u8(0); // options
		u16(variable);
		u32(value); // unused when a variable is referenced
		u32(minValue);
		u32(maxValue);
		u32(0); // offset
		f32(scale);
		u8(decimals);
		u8(0); // format
		u8(justification);
		u8(0x01); // options 2: enabled
		u8(0); // macros
	}

	void PoolWriter::input_list(std::uint16_t id, std::uint16_t w, std::uint16_t h, std::uint16_t variable, const std::vector<std::uint16_t> &items)
	{
		w = scale_x(w);
		h = scale_y(h);
		// The VT draws the items at the list's origin: make the list as tall
		// as its items and centre it like they would have been.
		std::uint16_t itemH = 0;
		for (auto item : items)
		{
			auto it = objectHeight.find(item);
			itemH = std::max<std::uint16_t>(itemH, (it != objectHeight.end()) ? it->second : h);
		}
		if ((target.vtVersion < 4) && (itemH > 0) && (itemH < h))
		{
			yOffset[id] = static_cast<std::int16_t>((h - itemH) / 2);
			h = itemH;
		}
		header(id, ObjectType::InputList);
		u16(w);
		u16(h);
		u16(variable);
		u8(0); // value (unused when a variable is referenced)
		u8(count(items.size()));
		u8(0x01); // options: enabled
		u8(0); // macros
		for (auto item : items)
		{
			u16(item);
		}
	}

	void PoolWriter::output_rectangle(std::uint16_t id, std::uint16_t line, std::uint16_t w, std::uint16_t h, std::uint8_t suppression, std::uint16_t fill)
	{
		w = scale_x(w);
		h = scale_y(h);
		header(id, ObjectType::OutputRectangle);
		u16(line);
		u16(w);
		u16(h);
		u8(suppression);
		u16(fill);
		u8(0); // macros
	}

	void PoolWriter::linear_bar(std::uint16_t id, std::uint16_t w, std::uint16_t h, std::uint8_t colour, std::uint8_t targetColour, std::uint8_t options,
	                            std::uint16_t minValue, std::uint16_t maxValue, std::uint16_t variable, std::uint16_t targetValue)
	{
		w = scale_x(w);
		h = scale_y(h);
		header(id, ObjectType::LinearBarGraph);
		u16(w);
		u16(h);
		u8(colour);
		u8(targetColour);
		u8(options);
		u8(0); // number of ticks
		u16(minValue);
		u16(maxValue);
		u16(variable);
		u16(0); // value (unused when a variable is referenced)
		u16(kNullId); // target value variable
		u16(targetValue);
		u8(0); // macros
	}

	void PoolWriter::number_variable(std::uint16_t id, std::uint32_t value)
	{
		header(id, ObjectType::NumberVariable);
		u32(value);
	}

	void PoolWriter::string_variable(std::uint16_t id, const std::string &value)
	{
		header(id, ObjectType::StringVariable);
		u16(static_cast<std::uint16_t>(value.size()));
		for (char c : value)
		{
			u8(static_cast<std::uint8_t>(c));
		}
	}

	void PoolWriter::font(std::uint16_t id, std::uint8_t colour, FontSize designed)
	{
		const FontSize chosen = pick_font(designed, sx, sy, target.fontsSupported);
		fonts[id] = chosen;
		header(id, ObjectType::FontAttributes);
		u8(colour);
		u8(static_cast<std::uint8_t>(chosen));
		u8(0); // ISO 8859-1
		u8(0); // style
		u8(0); // macros
	}

	void PoolWriter::line(std::uint16_t id, std::uint8_t colour, std::uint8_t width)
	{
		header(id, ObjectType::LineAttributes);
		u8(colour);
		u8(width);
		u16(0xFFFF); // solid
		u8(0); // macros
	}

	void PoolWriter::fill(std::uint16_t id, std::uint8_t colour)
	{
		header(id, ObjectType::FillAttributes);
		u8(2); // fill with fill colour
		u8(colour);
		u16(kNullId); // no pattern
		u8(0); // macros
	}

	// ---------------------------------------------------------------- helpers

	std::string fit(const std::string &value, std::uint16_t length)
	{
		std::string out = value.substr(0, length);
		out.resize(length, ' ');
		return out;
	}

	std::uint32_t crc32(const std::uint8_t *data, std::size_t length)
	{
		std::uint32_t crc = 0xFFFFFFFFu;
		for (std::size_t i = 0; i < length; i++)
		{
			crc ^= data[i];
			for (int bit = 0; bit < 8; bit++)
			{
				crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
			}
		}
		return ~crc;
	}

	std::string version_label(const std::vector<std::uint8_t> &pool, const char *prefix)
	{
		char text[8];
		std::snprintf(text, sizeof(text), "%.2s%05X", (nullptr != prefix) ? prefix : "VK",
		              static_cast<unsigned>(crc32(pool.data(), pool.size()) & 0xFFFFF));
		return text;
	}
} // namespace vtkit
