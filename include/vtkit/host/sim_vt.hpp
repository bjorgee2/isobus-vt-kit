// A simulated Virtual Terminal for host tests, at the CAN frame level.
//
// Connect it to whatever carries your firmware's frames (a fake CAN driver,
// an AgIsoStack++ hardware plugin of your own): hand it every frame the
// firmware sends with receive(), call tick() as time passes, and deliver
// what transmit() returns to the firmware. It has no dependencies, so the
// same tests run whatever ISOBUS stack is under test.
//
// What it does, like a real VT:
//  - claims its address with a VT NAME, answers requests for address claim;
//  - sends VT Status once a second (global);
//  - answers the connection handshake: Get Memory, Get Number of Soft Keys,
//    Get Text Font Data, Get Hardware, Get Versions (no stored versions),
//    End of Object Pool (accept, or reject with `rejectPool`), Store Version;
//  - receives multi-frame messages over TP and ETP (the object pool upload
//    uses ETP above 1785 bytes) and reassembles the pool;
//  - keeps the last value the firmware sent for every object (Change Numeric
//    Value, Change String Value, Change Active Mask) so tests can check the
//    screen.
// And the operator: soft keys, buttons, numeric entry, the Language Command.
//
// Not simulated: drawing, object validation (see host::validate_pool),
// stored pool versions, auxiliary inputs.
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace vtkit
{
	namespace host
	{
		struct CanFrame
		{
			std::uint32_t id = 0; ///< 29-bit identifier
			std::uint8_t length = 8;
			std::uint8_t data[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
		};

		class SimVt
		{
		public:
			struct Config
			{
				std::uint8_t address = 0x26;
				std::uint32_t identityNumber = 1; ///< part of the VT's NAME
				std::uint8_t vtVersion = 3; ///< answered in Get Memory (3, 4, 5 or 6)
				std::uint16_t maskPixels = 480;
				std::uint8_t softKeyWidth = 60;
				std::uint8_t softKeyHeight = 60;
				std::uint8_t virtualSoftKeys = 64;
				std::uint8_t physicalSoftKeys = 6;
				std::uint8_t smallFonts = 0xFF; ///< Get Text Font Data byte 6 (6x8 ... 32x32)
				std::uint8_t largeFonts = 0x00; ///< byte 7 (32x48 ... 128x192)
				std::uint8_t ctsPackets = 16; ///< packets granted per TP/ETP clear to send
			};

			SimVt();
			explicit SimVt(const Config &config);

			// --- Bus -----------------------------------------------------------
			/// A frame the firmware sent (all of them: the VT picks its own).
			void receive(const CanFrame &frame);
			/// Time passes: VT Status every second, the first address claim.
			void tick(std::uint32_t nowMs);
			/// Next frame from the VT; false if none.
			bool transmit(CanFrame &frame);

			/// false: the VT is switched off (receives and sends nothing). When
			/// it comes back it claims its address again, like after power-up.
			void set_present(bool present);
			bool present() const { return isPresent; }
			/// Reject the next pools (End of Object Pool with an error).
			bool rejectPool = false;

			// --- Operator --------------------------------------------------------
			/// code: 0 released, 1 pressed, 2 held (still pressed), 3 aborted.
			void soft_key(std::uint16_t objectId, std::uint8_t code, std::uint16_t parentMask = 0xFFFF, std::uint8_t keyNumber = 1);
			void button(std::uint16_t objectId, std::uint8_t code, std::uint16_t parentMask = 0xFFFF, std::uint8_t keyNumber = 1);
			/// The operator finished entering a value in an input object.
			void enter_number(std::uint16_t objectId, std::uint32_t value);
			/// Broadcast a Language Command (PGN 0xFE0F) and answer requests for
			/// it from now on. byte4/byte5 hold the unit systems as in ISO
			/// 11783-7 (byte5 bits 4-5 = pressure: 0 metric, 1 imperial/US).
			void language(const char *code, std::uint8_t byte4, std::uint8_t byte5);

			// --- What the firmware did -----------------------------------------
			std::uint8_t ecu_address() const { return ecuAddress; }
			/// Pool accepted at the last End of Object Pool.
			bool pool_accepted() const { return accepted; }
			/// Object pool bytes of the last complete upload.
			const std::vector<std::uint8_t> &pool() const { return lastPool; }
			int uploads() const { return uploadCount; }
			/// Object Pool Transfer messages in the last upload.
			int pool_messages() const { return lastPoolMessages; }
			std::uint16_t active_mask() const { return activeMask; }
			bool has_number(std::uint16_t objectId) const { return numbers.count(objectId) != 0; }
			/// Last Change Numeric Value for the object (0xFFFFFFFF if none).
			std::uint32_t number(std::uint16_t objectId) const;
			/// Last Change String Value for the object ("" if none).
			std::string string_value(std::uint16_t objectId) const;
			/// How many messages with this function code the firmware sent.
			int count(std::uint8_t function) const;
			/// Every ECU to VT message, reassembled, oldest first.
			const std::vector<std::vector<std::uint8_t>> &messages() const { return log; }
			/// Forget the values and messages seen (not the connection).
			void clear_log();

			/// The VT's NAME as it claims it.
			std::uint64_t name() const;

		private:
			struct Transfer
			{
				bool active = false;
				bool extended = false;
				std::uint32_t size = 0;
				std::uint32_t packets = 0; ///< total
				std::uint32_t received = 0; ///< packets so far
				std::uint32_t offset = 0; ///< ETP data packet offset
				std::uint32_t granted = 0; ///< packets left in this CTS
				std::uint32_t pgn = 0;
				std::vector<std::uint8_t> data;
			};

			void send(std::uint32_t pgn, std::uint8_t destination, const std::uint8_t (&data)[8], std::uint8_t priority = 5);
			void reply(const std::uint8_t (&data)[8]);
			void claim();
			void status();
			void message(const std::vector<std::uint8_t> &m);
			void transport(std::uint32_t pf, std::uint8_t source, const CanFrame &frame);
			void clear_to_send(std::uint8_t source);

			Config cfg;
			bool isPresent = true;
			bool claimed = false;
			std::uint32_t now = 0;
			std::uint32_t nextStatusMs = 0;
			std::deque<CanFrame> out;
			std::uint8_t ecuAddress = 0xFE;
			Transfer rx;
			std::vector<std::uint8_t> poolBuffer;
			int poolBufferMessages = 0;
			std::vector<std::uint8_t> lastPool;
			int lastPoolMessages = 0;
			int uploadCount = 0;
			bool accepted = false;
			std::uint16_t activeMask = 0xFFFF;
			std::uint16_t activeSoftKeyMask = 0xFFFF;
			std::map<std::uint16_t, std::uint32_t> numbers;
			std::map<std::uint16_t, std::string> strings;
			std::vector<std::vector<std::uint8_t>> log;
			bool languageSet = false;
			std::uint8_t languageCommand[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
		};
	} // namespace host
} // namespace vtkit
