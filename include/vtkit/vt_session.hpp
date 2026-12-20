// A Virtual Terminal session on top of AgIsoStack++'s VirtualTerminalClient.
//
// What it adds (each learned on real terminals, see docs/LESSONS.md):
//
//  - The pool is built for the terminal: when the upload starts, the
//    terminal has reported its VT version, data mask, soft key size and
//    fonts, and your PoolBuilder is called with that Target. The pool size
//    is fixed earlier from a design-size build, so every Target must give
//    the same size (PoolWriter guarantees this). AgIsoStack++'s own scaling
//    is not used.
//  - Value cache: set_number/set_string/set_attribute send only changes,
//    with an optional deadband and a per-update command budget. Cleared
//    when the VT (re)connects so everything is sent again.
//  - Soft key / button releases and numeric input are queued from the VT
//    client's thread and handed to your thread with drain().
//  - More than one VT, or a VT swapped or switched off: every VT on the bus
//    is tracked by its once-a-second VT Status message. If ours goes quiet
//    and another one is talking, the session moves to it, the same as a
//    restart would. next_vt() moves to the next VT on request (a "NEXT VT"
//    key). The VT used last can be preferred at power-up.
//  - Diagnostics: connection step in words, terminal geometry and fonts,
//    match against the known terminal list, last pool rejection.
//
// Runs anywhere AgIsoStack++ runs: ESP-IDF, Arduino, PC (see platform.hpp).
// With threads (ESP-IDF, PC) the VT client runs in its own thread. Without
// (Arduino, or AgIsoStack++ built with CAN_STACK_DISABLE_THREADS) poll()
// runs it, so call poll() often (every 10-20 ms) together with
// isobus::CANHardwareInterface::update().
//
// One session per program (the pool data callback is static).
#pragma once

#include "vtkit/pool_writer.hpp"
#include "vtkit/platform.hpp"
#include "vtkit/rejection.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace isobus
{
	class CANMessage;
	class InternalControlFunction;
	class PartneredControlFunction;
	class VirtualTerminalClient;
} // namespace isobus

namespace vtkit
{
	/// Builds the object pool for a terminal. Must return the same number of
	/// bytes for every Target (only values may differ).
	using PoolBuilder = std::function<std::vector<std::uint8_t>(const Target &target)>;

	struct SessionOptions
	{
		std::uint16_t workingSetId = 1;
		std::uint16_t initialMask = 0; ///< the working set's active mask in the pool
		const char *labelPrefix = "VK"; ///< 2 characters, e.g. your product's initials
		Design design; ///< what the builder draws in
		/// NAME of the VT to use if it is on the bus (store vt_name() after
		/// each connection to come back to the VT used last). 0 = the first
		/// VT found.
		std::uint64_t preferredVt = 0;
		/// false: a Key event when a soft key or button is released (value 0).
		/// true: also when it is pressed (value 1), held (2, repeated while
		/// held) and aborted (3), e.g. for "hold 3 s to save" buttons.
		bool keyPressAndHold = false;
	};

	/// A VT seen on the bus.
	struct VtSeen
	{
		std::uint64_t name; ///< 0 until its address claim has been seen
		std::uint8_t address;
		bool alive; ///< VT Status received in the last 3 s
		bool ours; ///< the VT the session is bound to
	};

	class VtSession
	{
	public:
		struct Event
		{
			enum class Kind : std::uint8_t
			{
				Key, ///< soft key or button released (or pressed/held, see SessionOptions::keyPressAndHold)
				Numeric ///< input number / input list changed by the operator
			} kind;
			std::uint16_t objectId;
			/// Numeric: the new value. Key: 0 released, 1 pressed, 2 held, 3 aborted.
			std::uint32_t value;
		};

		/// Build the design-size pool, create the VT client and start it.
		bool begin(std::shared_ptr<isobus::InternalControlFunction> icf, PoolBuilder builder, const SessionOptions &options);

		/// Call once per application update. Returns true on the update in
		/// which the VT has just (re)connected: the value cache has been
		/// cleared and everything should be sent again. Resets the command
		/// budget to `commandBudget`.
		///
		/// While no VT is connected it also:
		///  - asks the network for address claims every few seconds, so
		///    VTs that just appeared are known by NAME;
		///  - moves to another VT if ours has stopped sending VT Status and
		///    another one is sending it (after 8 s, or 20 s while waiting
		///    for the preferred VT).
		bool poll(int commandBudget);

		bool connected() const;
		const char *state_text() const;
		bool budget_left() const { return budget > 0; }

		// --- Cached sends (return false if not sent: retry next update) ----
		/// Changes smaller than `deadband` are not sent (except to/from 0).
		bool set_number(std::uint16_t objectId, std::uint32_t value, std::uint32_t deadband = 1);
		/// Pads/cuts to the string variable's fixed `length`.
		bool set_string(std::uint16_t objectId, const std::string &value, std::uint16_t length);
		bool set_attribute(std::uint16_t objectId, std::uint8_t attributeId, std::uint32_t value);
		/// The VT already shows this value (the operator just entered it):
		/// update the cache without sending.
		void assume_number(std::uint16_t objectId, std::uint32_t value) { numbers[objectId] = value; }
		bool show_mask(std::uint16_t maskId);
		bool set_soft_key_mask(std::uint16_t dataMaskId, std::uint16_t softKeyMaskId);
		void beep(std::uint8_t activations, std::uint16_t frequencyHz, std::uint16_t onMs, std::uint16_t offMs);
		std::uint16_t active_mask() const { return activeMask; }

		/// Operator input since the last call (empty while disconnected).
		void drain(std::vector<Event> &out);

		/// Drop the connection and connect (and upload if needed) again,
		/// starting from scratch as after a power cycle.
		void restart();

		/// Move to the next VT on the bus (in NAME order, wrapping). With a
		/// single VT this reconnects to it. Thread-safe: done in poll().
		void next_vt();
		/// VTs seen on the bus.
		std::vector<VtSeen> vts() const;
		/// NAME of the VT the session is bound to (0 = not bound yet).
		std::uint64_t vt_name() const;

		/// Console diagnostics. `namer` turns object IDs into names in the
		/// rejection report.
		void print_diagnostics(const ObjectNamer &namer = nullptr) const;

		std::size_t pool_size() const { return designPool.size(); }
		const std::string &version_label() const { return label; }
		isobus::VirtualTerminalClient *client() const { return vtClient.get(); }

	private:
		void bind(std::uint64_t vtName, const char *why);
		static void on_vt_message(const isobus::CANMessage &message, void *parent);
		bool vt_alive(std::uint64_t vtName, std::int64_t now) const;
		std::uint64_t pick_vt(std::uint64_t after, bool next) const;
		static bool pool_chunk(std::uint32_t index, std::uint32_t offset, std::uint32_t length, std::uint8_t *buffer, void *parent);
		void prepare_upload_pool();
		Target reported_target() const;

		static VtSession *instance;
		std::shared_ptr<isobus::InternalControlFunction> icf;
		std::shared_ptr<isobus::PartneredControlFunction> partner;
		std::shared_ptr<isobus::VirtualTerminalClient> vtClient;
		struct Seen
		{
			std::uint64_t name;
			std::uint8_t address;
			std::int64_t lastStatusUs;
		};
		mutable Mutex seenMutex;
		std::vector<Seen> seen;
		std::atomic<int> requests{ 0 }; ///< 1 = next VT, 2 = restart
		std::uint64_t boundName = 0;
		std::int64_t boundAtUs = 0;
		PoolBuilder builder;
		SessionOptions options;
		std::vector<std::uint8_t> designPool;
		std::vector<std::uint8_t> uploadPool;
		std::string label;

		std::atomic<int> servedVersion{ 0 };
		std::atomic<unsigned> servedMask{ 0 };
		std::atomic<unsigned> servedKeyW{ 0 };
		std::atomic<unsigned> servedKeyH{ 0 };

		Mutex eventMutex;
		std::vector<Event> events;

		std::unordered_map<std::uint16_t, std::uint32_t> numbers;
		std::unordered_map<std::uint16_t, std::string> strings;
		std::unordered_map<std::uint32_t, std::uint32_t> attributes; ///< (id << 8) | attribute
		bool wasConnected = false;
		std::uint8_t canPort = 0;
		std::int64_t disconnectedSinceUs = 0;
		std::int64_t lastClaimRequestUs = 0;
		int lastLoggedState = -1;
		int budget = 0;
		std::uint16_t activeMask = 0;
	};
} // namespace vtkit
