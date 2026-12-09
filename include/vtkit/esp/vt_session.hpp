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
//  - Terminal swaps: while no VT is connected it roll-calls the network
//    (address claim requests) so a VT that was switched off is dropped and
//    the next one is used.
//  - Diagnostics: connection step in words, terminal geometry and fonts,
//    match against the known terminal list, last pool rejection.
//
// One session per program (the pool data callback is static).
#pragma once

#include "vtkit/pool_writer.hpp"
#include "vtkit/rejection.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace isobus
{
	class InternalControlFunction;
	class VirtualTerminalClient;
} // namespace isobus

namespace vtkit
{
	namespace esp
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
		};

		class VtSession
		{
		public:
			struct Event
			{
				enum class Kind : std::uint8_t
				{
					Key, ///< soft key or button released
					Numeric ///< input number / input list changed by the operator
				} kind;
				std::uint16_t objectId;
				std::uint32_t value;
			};

			/// Build the design-size pool, create the VT client and start it.
			bool begin(std::shared_ptr<isobus::InternalControlFunction> icf, PoolBuilder builder, const SessionOptions &options);

			/// Call once per application update. Returns true on the update in
			/// which the VT has just (re)connected: the value cache has been
			/// cleared and everything should be sent again. Resets the command
			/// budget to `commandBudget`.
			///
			/// While no VT is connected it also asks the network for address
			/// claims every few seconds. AgIsoStack++ only drops a silent VT
			/// (switched off, unplugged) after it misses two network-wide
			/// requests, and only then lets the session move to another VT.
			/// Terminals don't send those requests themselves, so without this
			/// a swapped or restarted terminal is never picked up.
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

			/// Drop the connection and connect (and upload if needed) again.
			void restart();

			/// Console diagnostics. `namer` turns object IDs into names in the
			/// rejection report.
			void print_diagnostics(const ObjectNamer &namer = nullptr) const;

			std::size_t pool_size() const { return designPool.size(); }
			const std::string &version_label() const { return label; }
			isobus::VirtualTerminalClient *client() const { return vtClient.get(); }

		private:
			static bool pool_chunk(std::uint32_t index, std::uint32_t offset, std::uint32_t length, std::uint8_t *buffer, void *parent);
			void prepare_upload_pool();
			Target reported_target() const;

			static VtSession *instance;
			std::shared_ptr<isobus::VirtualTerminalClient> vtClient;
			PoolBuilder builder;
			SessionOptions options;
			std::vector<std::uint8_t> designPool;
			std::vector<std::uint8_t> uploadPool;
			std::string label;

			std::atomic<int> servedVersion{ 0 };
			std::atomic<unsigned> servedMask{ 0 };
			std::atomic<unsigned> servedKeyW{ 0 };
			std::atomic<unsigned> servedKeyH{ 0 };

			std::mutex eventMutex;
			std::vector<Event> events;

			std::unordered_map<std::uint16_t, std::uint32_t> numbers;
			std::unordered_map<std::uint16_t, std::string> strings;
			std::unordered_map<std::uint32_t, std::uint32_t> attributes; ///< (id << 8) | attribute
			bool wasConnected = false;
			std::uint8_t canPort = 0;
			std::int64_t disconnectedSinceUs = 0;
			std::int64_t lastClaimRequestUs = 0;
			std::uint64_t lastPartnerName = 0;
			int lastLoggedState = -1;
			int budget = 0;
			std::uint16_t activeMask = 0;
		};
	} // namespace esp
} // namespace vtkit
