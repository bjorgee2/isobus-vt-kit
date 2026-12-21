// ISO 11783-6 object pool writer.
//
// Emits Virtual Terminal objects as bytes, laid out in "design" coordinates
// (default 480 px data mask, 72 px soft keys) and adapted to a real terminal:
//
//  - Scaling: positions and sizes are scaled to the terminal's data mask or
//    soft key size, depending on which coordinate space is active.
//  - Fonts: every font attributes object gets the largest font the terminal
//    reports that fits the designed font's cell after scaling.
//  - VT version 3: no version 4 attributes. Vertical text justification is
//    reproduced by sizing text objects to their text and offsetting them
//    where they are placed.
//
// None of this changes the byte count, so a pool built for the design
// geometry and one built for any terminal have exactly the same size. That
// matters because the VT client declares the pool size before it knows the
// terminal (see docs/LESSONS.md).
//
// No dependencies beyond the C++17 standard library.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace vtkit
{
	constexpr std::uint16_t kNullId = 0xFFFF;

	/// ISO 11783-6 object type codes (the ones PoolWriter emits).
	enum class ObjectType : std::uint8_t
	{
		WorkingSet = 0,
		DataMask = 1,
		AlarmMask = 2,
		Container = 3,
		SoftKeyMask = 4,
		Key = 5,
		Button = 6,
		InputNumber = 9,
		InputList = 10,
		OutputString = 11,
		OutputNumber = 12,
		OutputRectangle = 14,
		LinearBarGraph = 18,
		NumberVariable = 21,
		StringVariable = 22,
		FontAttributes = 23,
		LineAttributes = 24,
		FillAttributes = 25,
		ObjectPointer = 27
	};

	const char *to_string(ObjectType type);

	/// ISO 11783-6 font sizes (value = font size attribute).
	enum class FontSize : std::uint8_t
	{
		F6x8 = 0,
		F8x8 = 1,
		F8x12 = 2,
		F12x16 = 3,
		F16x16 = 4,
		F16x24 = 5,
		F24x32 = 6,
		F32x32 = 7,
		F32x48 = 8,
		F48x64 = 9,
		F64x64 = 10,
		F64x96 = 11,
		F96x128 = 12,
		F128x128 = 13,
		F128x192 = 14
	};

	constexpr std::uint16_t kAllFonts = 0x7FFF;

	/// Character cell of a font size: { width, height } in pixels.
	std::pair<int, int> font_pixels(FontSize size);
	const char *to_string(FontSize size);

	/// Largest font in `supported` (bit n = FontSize n) that fits inside the
	/// designed font's cell scaled by sx/sy. If none fits, the smallest
	/// supported font.
	FontSize pick_font(FontSize designed, float sx, float sy, std::uint16_t supported);

	/// Justification: bits 0-1 horizontal, bit 2 = vertical middle (VT v4+,
	/// emulated on version 3).
	namespace justify
	{
		constexpr std::uint8_t Left = 0x00;
		constexpr std::uint8_t Center = 0x01;
		constexpr std::uint8_t Right = 0x02;
		constexpr std::uint8_t Middle = 0x04;
	} // namespace justify

	/// Output string / number options.
	namespace text
	{
		constexpr std::uint8_t Transparent = 0x01;
		constexpr std::uint8_t AutoWrap = 0x02;
	} // namespace text

	/// The terminal the pool is built for, as it reports itself during the
	/// connection handshake.
	struct Target
	{
		std::uint8_t vtVersion = 3; ///< 3 = no version 4+ attributes
		std::uint16_t maskPixels = 480; ///< data mask (square)
		std::uint16_t softKeyWidth = 72;
		std::uint16_t softKeyHeight = 72;
		std::uint16_t fontsSupported = kAllFonts; ///< bit n = FontSize n
	};

	/// The coordinate system the screens are drawn in.
	struct Design
	{
		std::uint16_t maskPixels = 480;
		std::uint16_t softKeyPixels = 72;
	};

	struct Child
	{
		std::uint16_t id;
		std::int16_t x; ///< design coordinates
		std::int16_t y;
	};

	class PoolWriter
	{
	public:
		explicit PoolWriter(const Target &target = Target{}, const Design &design = Design{});

		/// Coordinates that follow are data mask coordinates (the default).
		void use_mask_coordinates();
		/// Coordinates that follow are soft key designator coordinates (keys
		/// and their contents, the working set designator).
		void use_soft_key_coordinates();

		// --- Top level and containers -------------------------------------
		void working_set(std::uint16_t id, std::uint8_t background, std::uint16_t activeMask, const std::vector<Child> &children);
		void data_mask(std::uint16_t id, std::uint8_t background, std::uint16_t softKeyMask, const std::vector<Child> &children);
		void alarm_mask(std::uint16_t id, std::uint8_t background, std::uint16_t softKeyMask, std::uint8_t priority, std::uint8_t acousticSignal, const std::vector<Child> &children);
		void soft_key_mask(std::uint16_t id, std::uint8_t background, const std::vector<std::uint16_t> &keys);
		void key(std::uint16_t id, std::uint8_t background, std::uint8_t keyCode, const std::vector<Child> &children);
		/// On-screen button (in a data or alarm mask). Size and children in
		/// the active coordinates. `options` bit 0 = latchable; the rest are
		/// VT version 4 bits and are dropped for version 3 terminals.
		void button(std::uint16_t id, std::uint16_t width, std::uint16_t height, std::uint8_t background, std::uint8_t borderColour,
		            std::uint8_t keyCode, std::uint8_t options, const std::vector<Child> &children);
		/// Shows the object it points at (change it with Change Numeric
		/// Value). kNullId shows nothing.
		void object_pointer(std::uint16_t id, std::uint16_t value);

		// --- Fields (width/height in design coordinates) ---------------------
		void output_string(std::uint16_t id, std::uint16_t width, std::uint16_t height, std::uint8_t background, std::uint16_t font,
		                   std::uint8_t options, std::uint16_t variable, std::uint8_t justification, const std::string &value);
		/// `value` is the value shown until the firmware changes it (unused
		/// when a variable is referenced).
		void output_number(std::uint16_t id, std::uint16_t width, std::uint16_t height, std::uint8_t background, std::uint16_t font,
		                   std::uint8_t options, std::uint16_t variable, float scale, std::uint8_t decimals, std::uint8_t justification,
		                   std::uint32_t value = 0);
		/// `value`: as for output_number. Keep it inside minValue..maxValue.
		void input_number(std::uint16_t id, std::uint16_t width, std::uint16_t height, std::uint8_t background, std::uint16_t font,
		                  std::uint16_t variable, std::uint32_t minValue, std::uint32_t maxValue, float scale, std::uint8_t decimals,
		                  std::uint8_t justification, std::uint32_t value = 0);
		/// Items are drawn by the VT at the list's origin; build them with
		/// output_string() first so the list can take their height.
		void input_list(std::uint16_t id, std::uint16_t width, std::uint16_t height, std::uint16_t variable, const std::vector<std::uint16_t> &items);
		void output_rectangle(std::uint16_t id, std::uint16_t lineAttributes, std::uint16_t width, std::uint16_t height, std::uint8_t lineSuppression,
		                      std::uint16_t fillAttributes);
		void linear_bar(std::uint16_t id, std::uint16_t width, std::uint16_t height, std::uint8_t colour, std::uint8_t targetColour,
		                std::uint8_t options, std::uint16_t minValue, std::uint16_t maxValue, std::uint16_t variable, std::uint16_t targetValue);

		// --- Variables and attributes ----------------------------------------
		void number_variable(std::uint16_t id, std::uint32_t value);
		/// The value's length is the variable's fixed length.
		void string_variable(std::uint16_t id, const std::string &value);
		/// `designed` is the size drawn in the design; the actual size is
		/// picked for the terminal (see pick_font) in the active coordinates.
		void font(std::uint16_t id, std::uint8_t colour, FontSize designed);
		void line(std::uint16_t id, std::uint8_t colour, std::uint8_t width);
		void fill(std::uint16_t id, std::uint8_t colour);

		// --- Result -----------------------------------------------------------
		/// False after a duplicate/null object ID or a count above 255.
		bool ok() const { return !failed; }
		std::uint16_t first_bad_id() const { return firstBadId; }
		const std::vector<std::uint8_t> &bytes() const { return data; }
		std::vector<std::uint8_t> take() { return std::move(data); }
		/// Every object written, by ID (for naming objects in diagnostics).
		const std::map<std::uint16_t, ObjectType> &object_types() const { return types; }
		/// Font actually chosen for a font attributes object.
		FontSize chosen_font(std::uint16_t fontId) const;

	private:
		void u8(std::uint8_t v) { data.push_back(v); }
		void u16(std::uint16_t v);
		void i16(std::int16_t v) { u16(static_cast<std::uint16_t>(v)); }
		void u32(std::uint32_t v);
		void f32(float v);
		void header(std::uint16_t id, ObjectType type);
		void children(const std::vector<Child> &list);
		std::uint8_t count(std::size_t n);
		std::uint16_t scale_x(int v) const;
		std::uint16_t scale_y(int v) const;
		std::uint16_t vertical_centre(std::uint16_t id, std::uint16_t w, std::uint16_t h, std::uint16_t font, std::uint8_t &justification,
		                              std::uint8_t options, const std::string &value, bool opaque);

		Target target;
		Design design;
		float sx = 1.0f;
		float sy = 1.0f;
		std::vector<std::uint8_t> data;
		bool failed = false;
		std::uint16_t firstBadId = kNullId;
		std::set<std::uint16_t> ids;
		std::map<std::uint16_t, ObjectType> types;
		std::map<std::uint16_t, FontSize> fonts; ///< font object -> chosen size
		std::map<std::uint16_t, std::int16_t> yOffset; ///< object -> extra y (pixels) where placed
		std::map<std::uint16_t, std::uint16_t> objectHeight; ///< scaled heights (for input lists)
	};

	/// Pad or cut a string to a string variable's fixed length.
	std::string fit(const std::string &value, std::uint16_t length);

	std::uint32_t crc32(const std::uint8_t *data, std::size_t length);

	/// 7 character pool version label: 2-character prefix + 5 hex digits of
	/// the pool's CRC. Terminals store pools by label, so it must change
	/// whenever the pool does.
	std::string version_label(const std::vector<std::uint8_t> &pool, const char *prefix = "VK");
} // namespace vtkit
