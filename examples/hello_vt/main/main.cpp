// hello_vt: claims an address on the ISOBUS, uploads a one-screen object
// pool to the first VT it finds and counts soft key presses on it.
//
// CAN pins: set kTx / kRx for your board (transceiver on these GPIOs).
#include "vtkit/esp/isobus_fixes.hpp"
#include "vtkit/esp/vt_session.hpp"
#include "vtkit/pool_writer.hpp"

#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/hardware_integration/twai_plugin.hpp"
#include "isobus/isobus/can_network_manager.hpp"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cstdio>

namespace
{
	constexpr gpio_num_t kTx = GPIO_NUM_17;
	constexpr gpio_num_t kRx = GPIO_NUM_18;

	// Object IDs
	constexpr std::uint16_t WorkingSet = 0;
	constexpr std::uint16_t Mask = 1000;
	constexpr std::uint16_t SoftKeys = 2000;
	constexpr std::uint16_t KeyPress = 3000;
	constexpr std::uint16_t FontBig = 4000;
	constexpr std::uint16_t FontKey = 4001;
	constexpr std::uint16_t TextTitle = 5000;
	constexpr std::uint16_t TextKey = 5001;
	constexpr std::uint16_t TextDesignator = 5002;
	constexpr std::uint16_t Count = 6000; ///< number variable
	constexpr std::uint16_t CountOut = 6001;

	constexpr std::uint8_t Black = 0, White = 1, Navy = 4, Silver = 8;

	// Draw in a 480 px mask and 80 px soft keys; vtkit scales it to the VT.
	std::vector<std::uint8_t> build_pool(const vtkit::Target &target)
	{
		vtkit::PoolWriter w(target, vtkit::Design{ 480, 80 });
		const std::uint8_t centred = vtkit::justify::Center | vtkit::justify::Middle;

		w.use_soft_key_coordinates();
		w.font(FontKey, Black, vtkit::FontSize::F12x16);
		w.output_string(TextKey, 80, 80, Silver, FontKey, vtkit::text::Transparent | vtkit::text::AutoWrap, 0xFFFF, centred, "PRESS ME");
		w.key(KeyPress, Silver, 1, { { TextKey, 0, 0 } });
		w.output_string(TextDesignator, 80, 80, Navy, FontKey, vtkit::text::AutoWrap, 0xFFFF, centred, "HELLO");
		w.working_set(WorkingSet, Navy, Mask, { { TextDesignator, 0, 0 } });

		w.use_mask_coordinates();
		w.soft_key_mask(SoftKeys, Black, { KeyPress });
		w.font(FontBig, White, vtkit::FontSize::F16x24);
		w.output_string(TextTitle, 460, 60, Black, FontBig, vtkit::text::Transparent, 0xFFFF, centred, "Hello from isobus-vt-kit");
		w.number_variable(Count, 0);
		w.output_number(CountOut, 200, 60, Black, FontBig, vtkit::text::Transparent, Count, 1.0f, 0, centred);
		w.data_mask(Mask, Black, SoftKeys, { { TextTitle, 10, 100 }, { CountOut, 140, 220 } });
		return w.take();
	}

	// The TWAI plugin keeps pointers to these.
	twai_general_config_t general = TWAI_GENERAL_CONFIG_DEFAULT(kTx, kRx, TWAI_MODE_NORMAL);
	twai_timing_config_t timing = TWAI_TIMING_CONFIG_250KBITS();
	twai_filter_config_t filter = TWAI_FILTER_CONFIG_ACCEPT_ALL();
} // namespace

extern "C" void app_main()
{
	auto driver = std::make_shared<isobus::TWAIPlugin>(&general, &timing, &filter, 20, 20);
	isobus::CANHardwareInterface::set_number_of_can_channels(1);
	isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, driver);
	isobus::CANHardwareInterface::set_periodic_update_interval(4);
	if (!isobus::CANHardwareInterface::start() || !driver->get_is_valid())
	{
		std::printf("CAN start failed\n");
		return;
	}

	isobus::NAME name(0);
	name.set_arbitrary_address_capable(true);
	name.set_industry_group(2); // agriculture
	name.set_function_code(static_cast<std::uint8_t>(isobus::NAME::Function::RateControl));
	name.set_identity_number(1234); // make unique per unit (e.g. from the MAC)
	name.set_manufacturer_code(1407); // replace with your own manufacturer code
	auto icf = isobus::CANNetworkManager::CANNetwork.create_internal_control_function(name, 0, 0x80);
	vtkit::esp::answer_address_claim_requests(icf);

	vtkit::esp::SessionOptions options;
	options.workingSetId = WorkingSet;
	options.initialMask = Mask;
	options.labelPrefix = "HV";
	options.design = vtkit::Design{ 480, 80 };
	vtkit::esp::VtSession session;
	session.begin(icf, build_pool, options);

	std::uint32_t presses = 0;
	std::vector<vtkit::esp::VtSession::Event> events;
	while (true)
	{
		session.poll(4);
		session.drain(events);
		for (const auto &e : events)
		{
			if ((e.kind == vtkit::esp::VtSession::Event::Kind::Key) && (e.objectId == KeyPress))
			{
				presses++;
			}
		}
		events.clear();
		if (session.connected())
		{
			session.set_number(Count, presses);
		}
		vTaskDelay(pdMS_TO_TICKS(100));
	}
}
