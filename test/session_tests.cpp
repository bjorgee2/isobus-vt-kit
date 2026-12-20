// VtSession end to end against the simulated VT (host::SimVt), on a fake
// clock and without threads: the same code path as an Arduino build.
// Built when AgIsoStack++ is configured with CAN_STACK_DISABLE_THREADS=ON.
#include "test_framework.hpp"

#include "demo_pool.hpp"
#include "vtkit/host/sim_vt.hpp"
#include "vtkit/isobus_fixes.hpp"
#include "vtkit/log_sink.hpp"
#include "vtkit/vt_session.hpp"

#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/hardware_integration/can_hardware_plugin.hpp"
#include "isobus/isobus/can_NAME.hpp"
#include "isobus/isobus/can_internal_control_function.hpp"
#include "isobus/isobus/can_network_manager.hpp"
#include "isobus/isobus/can_stack_logger.hpp"
#include "isobus/isobus/isobus_virtual_terminal_client.hpp"
#include "isobus/utility/system_timing.hpp"
#include "isobus/utility/time_source.hpp"

#include <cstring>
#include <deque>
#include <memory>

using namespace vtkit;

#if !defined(VTKIT_NO_THREADS)
#error "session_tests needs AgIsoStack++ built with CAN_STACK_DISABLE_THREADS"
#endif

namespace
{
	std::uint64_t clockUs = 1000000;

	class FakeClock : public isobus::TimeSource
	{
	public:
		std::uint32_t get_current_time_ms() const override { return static_cast<std::uint32_t>(clockUs / 1000); }
		std::uint64_t get_current_time_us() const override { return clockUs; }
	} fakeClock;

	host::SimVt vt;

	// The firmware's CAN driver, wired to the simulated VT.
	class SimBus : public isobus::CANHardwarePlugin
	{
	public:
		std::string get_name() const override { return "sim"; }
		bool get_is_valid() const override { return true; }
		void close() override {}
		void open() override {}
		bool read_frame(isobus::CANMessageFrame &f) override
		{
			host::CanFrame in;
			if (!vt.transmit(in))
			{
				return false;
			}
			std::memset(&f, 0, sizeof(f));
			f.identifier = in.id;
			f.isExtendedFrame = true;
			f.dataLength = in.length;
			std::memcpy(f.data, in.data, 8);
			f.timestamp_us = clockUs;
			return true;
		}
		bool write_frame(const isobus::CANMessageFrame &f) override
		{
			host::CanFrame outFrame;
			outFrame.id = f.identifier;
			outFrame.length = f.dataLength;
			std::memcpy(outFrame.data, f.data, 8);
			vt.receive(outFrame);
			return true;
		}
	};

	std::shared_ptr<isobus::InternalControlFunction> icf;
	VtSession &session = *new VtSession(); // never destroyed: it outlives the CAN stack at exit
	int connects = 0;
	std::vector<VtSession::Event> events;

	void run(std::uint32_t ms)
	{
		for (std::uint32_t i = 0; i < ms; i++)
		{
			clockUs += 1000;
			vt.tick(static_cast<std::uint32_t>(clockUs / 1000));
			isobus::CANHardwareInterface::update();
			if (session.poll(20))
			{
				connects++;
			}
			std::vector<VtSession::Event> e;
			session.drain(e);
			events.insert(events.end(), e.begin(), e.end());
		}
	}

	Target reported()
	{
		Target t;
		t.vtVersion = 3;
		t.maskPixels = 480;
		t.softKeyWidth = t.softKeyHeight = 60;
		t.fontsSupported = 0x00FF;
		return t;
	}

	void start(bool pressAndHold)
	{
		static bool started = false;
		if (!started)
		{
			isobus::SystemTiming::override_time_source(&fakeClock);
			install_log_sink();
			isobus::CANStackLogger::set_log_level(isobus::CANStackLogger::LoggingLevel::Error);
			isobus::CANHardwareInterface::set_number_of_can_channels(1);
			isobus::CANHardwareInterface::assign_can_channel_frame_handler(0, std::make_shared<SimBus>());
			isobus::CANHardwareInterface::start();
			isobus::NAME n(0);
			n.set_arbitrary_address_capable(true);
			n.set_industry_group(2);
			n.set_function_code(static_cast<std::uint8_t>(isobus::NAME::Function::RateControl));
			n.set_identity_number(42);
			n.set_manufacturer_code(0x7FF);
			icf = isobus::CANNetworkManager::CANNetwork.create_internal_control_function(n, 0, 0x81);
			answer_address_claim_requests(icf);
			started = true;
		}
		SessionOptions o;
		o.workingSetId = demo::WorkingSet;
		o.initialMask = demo::MaskHome;
		o.labelPrefix = "DM";
		o.keyPressAndHold = pressAndHold;
		CHECK(session.begin(icf, demo::build, o));
	}
} // namespace

TEST("session: connects, uploads the pool laid out for the VT, sends values once")
{
	start(false);
	run(8000);
	CHECK(session.connected());
	CHECK(1 == connects);
	CHECK(vt.uploads() == 1);
	CHECK(vt.pool_accepted());
	// Built for what the VT reported (60 px keys), not the 72 px design
	CHECK(vt.pool() == demo::build(reported()));
	CHECK(vt.pool() != demo::build(Target{}));
	CHECK(vt.pool_messages() >= 1);

	vt.clear_log();
	CHECK(session.set_number(demo::Value, 123));
	CHECK(session.set_number(demo::Value, 123)); // cached: not sent again
	CHECK(session.set_string(demo::Status, "RUNNING", 12));
	CHECK(session.show_mask(demo::MaskForm));
	run(50);
	CHECK(vt.number(demo::Value) == 123);
	CHECK(vt.count(0xA8) == 1);
	CHECK(vt.string_value(demo::Status) == "RUNNING     ");
	CHECK(vt.active_mask() == demo::MaskForm);
	CHECK(session.active_mask() == demo::MaskForm);
}

TEST("session: operator input reaches drain()")
{
	events.clear();
	vt.soft_key(demo::KeyNext, 1);
	vt.soft_key(demo::KeyNext, 0);
	vt.enter_number(demo::InSetting, 42);
	run(50);
	CHECK(events.size() == 2); // the press is not reported by default
	if (events.size() == 2)
	{
		CHECK(events[0].kind == VtSession::Event::Kind::Key);
		CHECK(events[0].objectId == demo::KeyNext);
		CHECK(events[0].value == 0);
		CHECK(events[1].kind == VtSession::Event::Kind::Numeric);
		CHECK(events[1].value == 42);
	}
}

TEST("session: VT switched off and on again: reconnects and re-uploads")
{
	vt.set_present(false);
	run(5000);
	CHECK(!session.connected());
	vt.set_present(true);
	vt.clear_log();
	run(10000);
	CHECK(session.connected());
	CHECK(2 == connects);
	CHECK(vt.uploads() == 2);
	// Values are sent again after a reconnect
	CHECK(session.set_number(demo::Value, 123));
	run(50);
	CHECK(vt.number(demo::Value) == 123);
}

TEST("session: a rejected pool fails, and connects once the VT accepts it")
{
	vt.rejectPool = true;
	session.restart();
	run(8000);
	CHECK(!session.connected());
	CHECK(session.client() != nullptr);
	vt.rejectPool = false;
	vt.set_present(false); // the client waits for the VT to go away before retrying
	run(5000);
	vt.set_present(true);
	run(10000);
	CHECK(session.connected());
}

TEST("session: keyPressAndHold reports press, hold and release")
{
	start(true); // begin() again: a fresh client on the same VT
	run(10000);
	CHECK(session.connected());
	events.clear();
	vt.button(demo::Toggle, 1);
	vt.button(demo::Toggle, 2);
	vt.button(demo::Toggle, 0);
	run(50);
	CHECK(events.size() == 3);
	if (events.size() == 3)
	{
		CHECK(events[0].value == 1);
		CHECK(events[1].value == 2);
		CHECK(events[2].value == 0);
		CHECK(events[2].objectId == demo::Toggle);
	}
}

TEST("session: language command from the VT")
{
	auto *client = session.client();
	CHECK(nullptr != client);
	if (nullptr != client)
	{
		vt.language("en", 0x00, 0x10); // pressure: imperial
		run(50);
		CHECK(client->languageCommandInterface.get_commanded_pressure_units() == isobus::LanguageCommandInterface::PressureUnits::ImperialUS);
	}
}

int main()
{
	return lbtest::run_all();
}
