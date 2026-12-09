// Regression test for the "swapped terminal is never picked up" problem
// (docs/LESSONS.md, "A VT that goes away").
//
// On a virtual CAN bus: VT A claims 0x26 and our partner binds to it. A goes
// silent and VT B (another NAME) claims, at the same or another address. We
// then send network-wide address claim requests the way VtSession::poll does
// while disconnected, and B answers them. The partner must move to B.
//
//   vtkit_vt_swap_test <new address> [norollcall]
// With "norollcall" the requests are not sent: this shows the original bug
// (the test then expects the partner to be stuck, so it documents the
// AgIsoStack++ behaviour the work-around depends on).
#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/hardware_integration/virtual_can_plugin.hpp"
#include "isobus/isobus/can_NAME_filter.hpp"
#include "isobus/isobus/can_network_manager.hpp"
#include "isobus/isobus/can_partnered_control_function.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <thread>

using namespace isobus;

namespace
{
	VirtualCANPlugin *bus = nullptr; ///< the other VTs' side of the bus

	std::uint64_t vt_name(std::uint32_t identity)
	{
		NAME n(0);
		n.set_arbitrary_address_capable(true);
		n.set_industry_group(2);
		n.set_function_code(static_cast<std::uint8_t>(NAME::Function::VirtualTerminal));
		n.set_identity_number(identity);
		n.set_manufacturer_code(100);
		return n.get_full_name();
	}

	void claim(std::uint64_t name, std::uint8_t address)
	{
		CANMessageFrame f{};
		f.identifier = 0x18EEFF00u | address;
		f.isExtendedFrame = true;
		f.dataLength = 8;
		for (int i = 0; i < 8; i++)
		{
			f.data[i] = static_cast<std::uint8_t>(name >> (8 * i));
		}
		bus->write_frame(f);
	}

	void wait_ms(int ms, const std::function<void(int)> &every10ms = nullptr)
	{
		for (int t = 0; t < ms; t += 10)
		{
			if (every10ms)
			{
				every10ms(t);
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
	}
} // namespace

int main(int argc, char **argv)
{
	const std::uint8_t newAddress = static_cast<std::uint8_t>((argc > 1) ? std::stoi(argv[1], nullptr, 0) : 0x26);
	const bool rollCall = !((argc > 2) && (std::string(argv[2]) == "norollcall"));

	auto plugin = std::make_shared<VirtualCANPlugin>("vt-swap", false);
	CANHardwareInterface::set_number_of_can_channels(1);
	CANHardwareInterface::assign_can_channel_frame_handler(0, plugin);
	CANHardwareInterface::start();
	static VirtualCANPlugin otherSide("vt-swap", false);
	otherSide.open();
	bus = &otherSide;

	NAME me(0);
	me.set_arbitrary_address_capable(true);
	me.set_industry_group(2);
	me.set_function_code(static_cast<std::uint8_t>(NAME::Function::RateControl));
	me.set_identity_number(7);
	auto icf = CANNetworkManager::CANNetwork.create_internal_control_function(me, 0, 0x80);
	auto partner = CANNetworkManager::CANNetwork.create_partnered_control_function(
	  0, { NAMEFilter(NAME::NAMEParameters::FunctionCode, static_cast<std::uint8_t>(NAME::Function::VirtualTerminal)) });

	std::thread([] {
		for (;;)
		{
			CANNetworkManager::CANNetwork.update();
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
	}).detach();

	const std::uint64_t vtA = vt_name(1);
	const std::uint64_t vtB = vt_name(2);
	wait_ms(1500); // our own address claim
	claim(vtA, 0x26);
	wait_ms(300);
	if ((partner->get_NAME().get_full_name() != vtA) || !partner->get_address_valid())
	{
		std::printf("FAIL: partner did not bind to the first VT\n");
		std::fflush(stdout);
		std::_Exit(1);
	}

	// A is switched off / unplugged; B appears.
	wait_ms(1000);
	claim(vtB, newAddress);
	int lastRequest = -100000;
	wait_ms(8000, [&](int t) {
		if (!rollCall)
		{
			return;
		}
		if ((t - lastRequest) >= 2000) // > the stack's 1.25 s response window
		{
			lastRequest = t;
			CANNetworkManager::CANNetwork.send_request_for_address_claim(0);
		}
		else if ((t - lastRequest) == 50)
		{
			claim(vtB, newAddress); // B answers; A doesn't
		}
	});

	const bool followed = (partner->get_NAME().get_full_name() == vtB) && partner->get_address_valid() && (partner->get_address() == newAddress);
	std::printf("new VT at 0x%02X, roll-call %s: partner %016llX at 0x%02X (%s)\n",
	            newAddress,
	            rollCall ? "on" : "off",
	            static_cast<unsigned long long>(partner->get_NAME().get_full_name()),
	            partner->get_address(),
	            followed ? "moved to the new VT" : "still on the old VT");
	const bool pass = rollCall ? followed : !followed;
	std::printf("%s\n", pass ? "PASS" : "FAIL");
	std::fflush(stdout);
	std::_Exit(pass ? 0 : 1); // skip static teardown of the stack's threads
}
