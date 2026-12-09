// Regression test for the "swapped terminal is never picked up" problem
// (docs/LESSONS.md, "A VT that goes away").
//
// On a virtual CAN bus: VT A claims 0x26 and our partner binds to it. A goes
// silent and VT B (another NAME) claims, at the same or another address. We
// then send network-wide address claim requests the way VtSession::poll does
// while disconnected, and B answers them. The partner must move to B.
//
//   vtkit_vt_swap_test <new address> [norollcall]
//   vtkit_vt_swap_test rebind
// "rebind" checks what VtSession::bind() relies on to move between two live
// VTs without a restart: a deactivated partner leaves its VT known, a new
// partner filtered on a VT's NAME is matched at once, and VT Status messages
// reach a global callback with the sender's NAME (only once it has claimed).
// With "norollcall" the requests are not sent: this shows the original bug
// (the test then expects the partner to be stuck, so it documents the
// AgIsoStack++ behaviour the work-around depends on).
#include "isobus/hardware_integration/can_hardware_interface.hpp"
#include "isobus/hardware_integration/virtual_can_plugin.hpp"
#include "isobus/isobus/can_NAME_filter.hpp"
#include "isobus/isobus/can_general_parameter_group_numbers.hpp"
#include "isobus/isobus/can_message.hpp"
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

	void vt_status(std::uint8_t address)
	{
		CANMessageFrame f{};
		f.identifier = 0x18E6FF00u | address; // VT to ECU, global
		f.isExtendedFrame = true;
		f.dataLength = 8;
		f.data[0] = 0xFE;
		for (int i = 1; i < 8; i++)
		{
			f.data[i] = 0xFF;
		}
		bus->write_frame(f);
	}

	std::shared_ptr<PartneredControlFunction> partner_for(std::uint64_t name)
	{
		std::vector<NAMEFilter> filter = { NAMEFilter(NAME::NAMEParameters::FunctionCode, static_cast<std::uint8_t>(NAME::Function::VirtualTerminal)) };
		if (0 != name)
		{
			const NAME n(name);
			filter.emplace_back(NAME::NAMEParameters::IdentityNumber, n.get_identity_number());
			filter.emplace_back(NAME::NAMEParameters::ManufacturerCode, n.get_manufacturer_code());
			filter.emplace_back(NAME::NAMEParameters::EcuInstance, n.get_ecu_instance());
			filter.emplace_back(NAME::NAMEParameters::FunctionInstance, n.get_function_instance());
		}
		return CANNetworkManager::CANNetwork.create_partnered_control_function(0, filter);
	}

	struct StatusSeen
	{
		std::uint64_t name = 1;
		std::uint8_t address = 0xFF;
	} lastStatus;

	void on_vt_to_ecu(const CANMessage &message, void *)
	{
		if ((message.get_data_length() > 0) && (0xFE == message.get_uint8_at(0)))
		{
			auto source = message.get_source_control_function();
			lastStatus.name = (nullptr != source) ? source->get_NAME().get_full_name() : 0;
			lastStatus.address = message.get_identifier().get_source_address();
		}
	}

	bool check(bool ok, const char *what)
	{
		std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
		return ok;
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
	const bool rebind = (argc > 1) && (std::string(argv[1]) == "rebind");
	const std::uint8_t newAddress = static_cast<std::uint8_t>(((argc > 1) && !rebind) ? std::stoi(argv[1], nullptr, 0) : 0x26);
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

	if (rebind)
	{
		bool pass = true;
		CANNetworkManager::CANNetwork.add_global_parameter_group_number_callback(
		  static_cast<std::uint32_t>(CANLibParameterGroupNumber::VirtualTerminalToECU), on_vt_to_ecu, nullptr);
		vt_status(0x30); // a VT that has not claimed yet
		wait_ms(200);
		// The network manager drops global messages from unknown sources, so a
		// VT is only seen once it has claimed (hence VtSession's roll-call).
		pass &= check(0xFF == lastStatus.address, "VT Status from a VT that has not claimed is not delivered");
		vt_status(0x26);
		wait_ms(200);
		pass &= check((vtA == lastStatus.name) && (0x26 == lastStatus.address), "VT Status from VT A carries A's NAME");

		claim(vtB, 0x27);
		wait_ms(300);
		CANNetworkManager::CANNetwork.deactivate_control_function(partner);
		auto toB = partner_for(vtB);
		wait_ms(100);
		pass &= check(toB->get_address_valid() && (toB->get_address() == 0x27) && (toB->get_NAME().get_full_name() == vtB), "new partner for B is matched at once");
		vt_status(0x26);
		wait_ms(200);
		pass &= check(vtA == lastStatus.name, "A is still known by NAME after its partner was deactivated");

		CANNetworkManager::CANNetwork.deactivate_control_function(toB);
		auto backToA = partner_for(vtA);
		wait_ms(100);
		pass &= check(backToA->get_address_valid() && (backToA->get_address() == 0x26) && (backToA->get_NAME().get_full_name() == vtA), "and back to A");

		CANNetworkManager::CANNetwork.deactivate_control_function(backToA);
		auto again = partner_for(vtA);
		wait_ms(100);
		pass &= check(again->get_address_valid() && (again->get_address() == 0x26), "rebinding to the same VT (restart) works");
		std::printf("%s\n", pass ? "PASS" : "FAIL");
		std::fflush(stdout);
		std::_Exit(pass ? 0 : 1);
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
