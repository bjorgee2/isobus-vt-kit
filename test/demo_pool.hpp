// A small pool that uses every object type PoolWriter emits: a home screen
// with a bar, a settings form, soft keys. Used by the tests and as an
// example of the API.
#pragma once

#include "vtkit/pool_writer.hpp"

namespace demo
{
	using namespace vtkit;

	enum : std::uint16_t
	{
		WorkingSet = 1,
		MaskHome = 100,
		MaskForm = 101,
		AlarmMask = 120,
		KeysHome = 200,
		KeysForm = 201,
		KeysAlarm = 202,
		KeyNext = 300,
		KeyBack = 301,
		KeyAck = 302,
		FontText = 400,
		FontTitle = 401,
		FontInput = 402,
		FontKey = 410,
		FontDesignator = 411,
		LineWhite = 420,
		FillNavy = 430,
		HeaderRect = 440,
		Label = 500, // labels 500..
		Value = 900,
		Setting = 901,
		Choice = 902,
		Status = 910,
		InSetting = 960,
		InChoice = 961,
		Toggle = 970,
		StatePointer = 971,
		Bar = 1000,
		Rate = 1001
	};

	inline std::vector<std::uint8_t> build(const Target &target)
	{
		PoolWriter w(target);
		std::uint16_t nextLabel = Label;
		auto label = [&](const std::string &text, std::uint16_t width, std::uint16_t height, std::uint16_t font, std::uint8_t just, std::uint8_t options) {
			const std::uint16_t id = nextLabel++;
			w.output_string(id, width, height, 0, font, options, kNullId, just, text);
			return id;
		};

		w.font(FontText, 1, FontSize::F8x12);
		w.font(FontTitle, 1, FontSize::F16x24);
		w.font(FontInput, 0, FontSize::F12x16);
		w.line(LineWhite, 1, 1);
		w.fill(FillNavy, 15);
		w.output_rectangle(HeaderRect, LineWhite, 480, 40, 0x0F, FillNavy);
		w.number_variable(Value, 0);
		w.number_variable(Setting, 25);
		w.number_variable(Choice, 1);
		w.string_variable(Status, fit("READY", 12));

		w.use_soft_key_coordinates();
		w.font(FontKey, 0, FontSize::F12x16);
		w.font(FontDesignator, 1, FontSize::F16x24);
		const auto keyLabel = [&](const char *text) { return label(text, 72, 72, FontKey, justify::Center | justify::Middle, text::Transparent | text::AutoWrap); };
		w.key(KeyNext, 7, 1, { { keyLabel("NEXT PAGE"), 0, 0 } });
		w.key(KeyBack, 7, 2, { { keyLabel("BACK"), 0, 0 } });
		w.key(KeyAck, 14, 3, { { keyLabel("ACK"), 0, 0 } });
		w.working_set(WorkingSet, 15, MaskHome, { { label("DEMO VT", 72, 72, FontDesignator, justify::Center | justify::Middle, text::Transparent | text::AutoWrap), 0, 0 } });
		w.use_mask_coordinates();
		w.soft_key_mask(KeysHome, 0, { KeyNext });
		w.soft_key_mask(KeysForm, 0, { KeyBack });
		w.soft_key_mask(KeysAlarm, 0, { KeyAck });

		w.linear_bar(Bar, 60, 300, 10, 1, 0x01 | 0x02 | 0x20, 0, 200, Value, 100);
		w.output_number(Rate, 200, 40, 0, FontTitle, text::Transparent, Value, 0.1f, 1, justify::Right | justify::Middle);
		w.data_mask(MaskHome, 0, KeysHome,
		            { { HeaderRect, 0, 0 },
		              { label("HOME", 300, 40, FontTitle, justify::Left | justify::Middle, text::Transparent), 8, 0 },
		              { Bar, 40, 80 },
		              { Rate, 160, 200 },
		              { label("Status:", 120, 30, FontText, justify::Left | justify::Middle, text::Transparent), 8, 420 } });

		w.input_number(InSetting, 180, 30, 1, FontInput, Setting, 0, 100, 1.0f, 0, justify::Right | justify::Middle);
		const std::uint16_t itemA = nextLabel++;
		w.output_string(itemA, 180, 30, 1, FontInput, 0, kNullId, justify::Right | justify::Middle, "OFF ");
		const std::uint16_t itemB = nextLabel++;
		w.output_string(itemB, 180, 30, 1, FontInput, 0, kNullId, justify::Right | justify::Middle, "ON ");
		w.input_list(InChoice, 180, 30, Choice, { itemA, itemB });
		const std::uint16_t stateOff = label("STOPPED", 160, 30, FontInput, justify::Left | justify::Middle, text::Transparent);
		label("RUNNING", 160, 30, FontInput, justify::Left | justify::Middle, text::Transparent);
		w.object_pointer(StatePointer, stateOff); // the firmware points it at either label
		w.button(Toggle, 180, 40, 8, 1, 4, 0, { { StatePointer, 10, 5 } });
		w.data_mask(MaskForm, 0, KeysForm,
		            { { HeaderRect, 0, 0 },
		              { label("SETTINGS", 300, 40, FontTitle, justify::Left | justify::Middle, text::Transparent), 8, 0 },
		              { label("Setting", 276, 30, FontText, justify::Left | justify::Middle, text::Transparent), 8, 60 },
		              { InSetting, 290, 60 },
		              { label("Choice", 276, 30, FontText, justify::Left | justify::Middle, text::Transparent), 8, 100 },
		              { InChoice, 290, 100 },
		              { label("Machine", 276, 30, FontText, justify::Left | justify::Middle, text::Transparent), 8, 150 },
		              { Toggle, 290, 145 } });
		w.alarm_mask(AlarmMask, 12, KeysAlarm, 1, 3,
		             { { label("ALARM", 460, 60, FontTitle, justify::Center | justify::Middle, text::Transparent), 10, 40 } });
		return w.ok() ? w.take() : std::vector<std::uint8_t>{};
	}
} // namespace demo
