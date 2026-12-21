#include "vtkit/host/sim_vt.hpp"

#include <algorithm>
#include <cstring>

namespace vtkit
{
	namespace host
	{
		namespace
		{
			constexpr std::uint32_t kVtToEcu = 0xE600;
			constexpr std::uint32_t kEcuToVt = 0xE700;
			constexpr std::uint32_t kRequest = 0xEA00;
			constexpr std::uint32_t kAddressClaim = 0xEE00;
			constexpr std::uint32_t kLanguageCommand = 0xFE0F;
			constexpr std::uint8_t kTpCm = 0xEC;
			constexpr std::uint8_t kTpDt = 0xEB;
			constexpr std::uint8_t kEtpCm = 0xC8;
			constexpr std::uint8_t kEtpDt = 0xC7;
			constexpr std::uint8_t kGlobal = 0xFF;

			std::uint16_t u16(const std::vector<std::uint8_t> &m, std::size_t at)
			{
				return static_cast<std::uint16_t>(m[at] | (m[at + 1] << 8));
			}

			std::uint32_t u32(const std::uint8_t *d)
			{
				return static_cast<std::uint32_t>(d[0]) | (static_cast<std::uint32_t>(d[1]) << 8) | (static_cast<std::uint32_t>(d[2]) << 16) |
				  (static_cast<std::uint32_t>(d[3]) << 24);
			}

			std::uint32_t u24(const std::uint8_t *d)
			{
				return static_cast<std::uint32_t>(d[0]) | (static_cast<std::uint32_t>(d[1]) << 8) | (static_cast<std::uint32_t>(d[2]) << 16);
			}

			std::uint8_t b(std::uint32_t v, int byte)
			{
				return static_cast<std::uint8_t>(v >> (8 * byte));
			}
		} // namespace

		SimVt::SimVt() :
		  SimVt(Config{})
		{
		}

		SimVt::SimVt(const Config &config) :
		  cfg(config)
		{
		}

		std::uint64_t SimVt::name() const
		{
			return static_cast<std::uint64_t>(cfg.identityNumber & 0x1FFFFF) | (100ull << 21) | // manufacturer 100
			  (29ull << 40) | // function: virtual terminal
			  (2ull << 60) | // industry group: agriculture
			  (1ull << 63); // arbitrary address capable
		}

		void SimVt::send(std::uint32_t pgn, std::uint8_t destination, const std::uint8_t (&data)[8], std::uint8_t priority)
		{
			CanFrame f;
			const std::uint8_t pf = static_cast<std::uint8_t>(pgn >> 8);
			std::uint32_t id = (static_cast<std::uint32_t>(priority & 0x07) << 26) | ((pgn & 0x30000u) << 8) | (static_cast<std::uint32_t>(pf) << 16) | cfg.address;
			id |= static_cast<std::uint32_t>((pf < 240) ? destination : static_cast<std::uint8_t>(pgn)) << 8;
			f.id = id;
			f.length = 8;
			std::memcpy(f.data, data, 8);
			out.push_back(f);
		}

		void SimVt::reply(const std::uint8_t (&data)[8])
		{
			send(kVtToEcu, ecuAddress, data);
		}

		void SimVt::claim()
		{
			std::uint8_t d[8];
			const std::uint64_t n = name();
			for (int i = 0; i < 8; i++)
			{
				d[i] = static_cast<std::uint8_t>(n >> (8 * i));
			}
			send(kAddressClaim, kGlobal, d, 6);
		}

		void SimVt::status()
		{
			const std::uint8_t d[8] = { 0xFE, accepted ? ecuAddress : kGlobal, b(activeMask, 0), b(activeMask, 1), b(activeSoftKeyMask, 0), b(activeSoftKeyMask, 1), 0x00, 0xFF };
			send(kVtToEcu, kGlobal, d);
		}

		void SimVt::set_present(bool p)
		{
			if (p == isPresent)
			{
				return;
			}
			isPresent = p;
			claimed = false;
			out.clear();
			rx = Transfer{};
			poolBuffer.clear();
			poolBufferMessages = 0;
			accepted = false;
			activeMask = activeSoftKeyMask = 0xFFFF;
			nextStatusMs = now;
		}

		void SimVt::tick(std::uint32_t nowMs)
		{
			now = nowMs;
			if (!isPresent)
			{
				return;
			}
			if (!claimed)
			{
				claim();
				claimed = true;
				nextStatusMs = now;
			}
			if (static_cast<std::int32_t>(now - nextStatusMs) >= 0)
			{
				status();
				nextStatusMs = now + 1000;
			}
		}

		bool SimVt::transmit(CanFrame &frame)
		{
			if (!isPresent || out.empty())
			{
				return false;
			}
			frame = out.front();
			out.pop_front();
			return true;
		}

		void SimVt::receive(const CanFrame &frame)
		{
			if (!isPresent)
			{
				return;
			}
			const std::uint8_t pf = static_cast<std::uint8_t>(frame.id >> 16);
			const std::uint8_t ps = static_cast<std::uint8_t>(frame.id >> 8);
			const std::uint8_t source = static_cast<std::uint8_t>(frame.id);
			const std::uint32_t dp = (frame.id >> 8) & 0x30000u;
			if (source == cfg.address)
			{
				return;
			}
			const bool pdu1 = pf < 240;
			const std::uint8_t destination = pdu1 ? ps : kGlobal;
			const std::uint32_t pgn = dp | (static_cast<std::uint32_t>(pf) << 8) | (pdu1 ? 0u : ps);

			if ((kRequest == pgn) && ((kGlobal == destination) || (cfg.address == destination)) && (frame.length >= 3))
			{
				const std::uint32_t requested = u24(frame.data);
				if (kAddressClaim == requested)
				{
					claim();
				}
				else if ((kLanguageCommand == requested) && languageSet)
				{
					send(kLanguageCommand, kGlobal, languageCommand, 6);
				}
				return;
			}
			if (!pdu1 || (destination != cfg.address))
			{
				return;
			}
			if ((kTpCm == pf) || (kTpDt == pf) || (kEtpCm == pf) || (kEtpDt == pf))
			{
				transport(pf, source, frame);
				return;
			}
			if (kEcuToVt == pgn)
			{
				ecuAddress = source;
				message(std::vector<std::uint8_t>(frame.data, frame.data + frame.length));
			}
		}

		void SimVt::clear_to_send(std::uint8_t source)
		{
			const std::uint32_t remaining = rx.packets - rx.received;
			const std::uint32_t n = std::min<std::uint32_t>(std::min<std::uint32_t>(remaining, cfg.ctsPackets), 255);
			rx.granted = n;
			const std::uint32_t next = rx.received + 1;
			if (rx.extended)
			{
				const std::uint8_t d[8] = { 0x15, static_cast<std::uint8_t>(n), b(next, 0), b(next, 1), b(next, 2), b(rx.pgn, 0), b(rx.pgn, 1), b(rx.pgn, 2) };
				send(static_cast<std::uint32_t>(kEtpCm) << 8, source, d, 7);
			}
			else
			{
				const std::uint8_t d[8] = { 0x11, static_cast<std::uint8_t>(n), static_cast<std::uint8_t>(next), 0xFF, 0xFF, b(rx.pgn, 0), b(rx.pgn, 1), b(rx.pgn, 2) };
				send(static_cast<std::uint32_t>(kTpCm) << 8, source, d, 7);
			}
		}

		void SimVt::transport(std::uint32_t pf, std::uint8_t source, const CanFrame &frame)
		{
			const std::uint8_t *d = frame.data;
			if ((kTpCm == pf) || (kEtpCm == pf))
			{
				switch (d[0])
				{
					case 0x10: // TP request to send
						rx = Transfer{};
						rx.active = true;
						rx.size = static_cast<std::uint32_t>(d[1] | (d[2] << 8));
						rx.packets = d[3];
						rx.pgn = u24(d + 5);
						clear_to_send(source);
						break;
					case 0x14: // ETP request to send
						rx = Transfer{};
						rx.active = true;
						rx.extended = true;
						rx.size = u32(d + 1);
						rx.packets = (rx.size + 6) / 7;
						rx.pgn = u24(d + 5);
						clear_to_send(source);
						break;
					case 0x16: // ETP data packet offset
						if (rx.active)
						{
							rx.offset = u24(d + 2);
						}
						break;
					case 0xFF: // abort
						rx = Transfer{};
						break;
					default:
						break;
				}
				return;
			}
			if (!rx.active || (rx.extended != (kEtpDt == pf)))
			{
				return;
			}
			const std::uint32_t packet = (rx.extended ? rx.offset : 0) + d[0];
			if ((packet != rx.received + 1) || (0 == rx.granted))
			{
				return; // out of sequence: ignored (the sender times out)
			}
			for (int i = 1; (i < 8) && (rx.data.size() < rx.size); i++)
			{
				rx.data.push_back(d[i]);
			}
			rx.received++;
			rx.granted--;
			if (rx.received == rx.packets)
			{
				if (rx.extended)
				{
					const std::uint8_t e[8] = { 0x17, b(rx.size, 0), b(rx.size, 1), b(rx.size, 2), b(rx.size, 3), b(rx.pgn, 0), b(rx.pgn, 1), b(rx.pgn, 2) };
					send(static_cast<std::uint32_t>(kEtpCm) << 8, source, e, 7);
				}
				else
				{
					const std::uint8_t e[8] = { 0x13, b(rx.size, 0), b(rx.size, 1), static_cast<std::uint8_t>(rx.packets), 0xFF, b(rx.pgn, 0), b(rx.pgn, 1), b(rx.pgn, 2) };
					send(static_cast<std::uint32_t>(kTpCm) << 8, source, e, 7);
				}
				const Transfer done = rx;
				rx = Transfer{};
				if (kEcuToVt == done.pgn)
				{
					ecuAddress = source;
					message(done.data);
				}
			}
			else if (0 == rx.granted)
			{
				clear_to_send(source);
			}
		}

		void SimVt::message(const std::vector<std::uint8_t> &m)
		{
			if (m.empty())
			{
				return;
			}
			log.push_back(m);
			switch (m[0])
			{
				case 0x11: // object pool transfer
					poolBuffer.insert(poolBuffer.end(), m.begin() + 1, m.end());
					poolBufferMessages++;
					break;
				case 0x12: // end of object pool
				{
					lastPool = poolBuffer;
					lastPoolMessages = poolBufferMessages;
					poolBuffer.clear();
					poolBufferMessages = 0;
					uploadCount++;
					accepted = !rejectPool;
					if (accepted)
					{
						reply({ 0x12, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0xFF });
					}
					else
					{
						reply({ 0x12, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0xFF }); // errors in the pool, "method or attribute not supported"
					}
				}
				break;
				case 0xC0: // get memory
					reply({ 0xC0, cfg.vtVersion, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
					break;
				case 0xC2: // get number of soft keys
					reply({ 0xC2, 0x00, 0xFF, 0xFF, cfg.softKeyWidth, cfg.softKeyHeight, cfg.virtualSoftKeys, cfg.physicalSoftKeys });
					break;
				case 0xC3: // get text font data
					reply({ 0xC3, 0xFF, 0xFF, 0xFF, 0xFF, cfg.smallFonts, cfg.largeFonts, 0x00 });
					break;
				case 0xC7: // get hardware
					reply({ 0xC7, 0xFF, 0x02, 0x0F, b(cfg.maskPixels, 0), b(cfg.maskPixels, 1), b(cfg.maskPixels, 0), b(cfg.maskPixels, 1) });
					break;
				case 0xE0: // get versions: none stored
				case 0xDF: // extended get versions
					reply({ m[0], 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF });
					break;
				case 0xD0: // store version
				case 0xD4: // extended store version
					reply({ m[0], 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0xFF, 0xFF });
					break;
				case 0xD1: // load version: nothing stored
				case 0xD5:
					reply({ m[0], 0xFF, 0xFF, 0xFF, 0xFF, 0x02, 0xFF, 0xFF });
					break;
				// Commands. The ECU sends the next one only after the response
				// (or a timeout), so every command is answered, without errors.
				case 0xA8: // change numeric value
					if (m.size() >= 8)
					{
						numbers[u16(m, 1)] = u32(m.data() + 4);
						reply({ 0xA8, m[1], m[2], 0x00, m[4], m[5], m[6], m[7] });
					}
					break;
				case 0xAD: // change active mask
					if (m.size() >= 5)
					{
						activeMask = u16(m, 3);
						reply({ 0xAD, m[3], m[4], 0x00, 0xFF, 0xFF, 0xFF, 0xFF });
					}
					break;
				case 0xAE: // change soft key mask
					if (m.size() >= 6)
					{
						activeSoftKeyMask = u16(m, 4);
						reply({ 0xAE, m[2], m[3], m[4], m[5], 0x00, 0xFF, 0xFF });
					}
					break;
				case 0xB3: // change string value
					if (m.size() >= 5)
					{
						const std::size_t len = std::min<std::size_t>(u16(m, 3), m.size() - 5);
						strings[u16(m, 1)] = std::string(m.begin() + 5, m.begin() + 5 + static_cast<std::ptrdiff_t>(len));
						reply({ 0xB3, 0xFF, 0xFF, m[1], m[2], 0x00, 0xFF, 0xFF });
					}
					break;
				case 0xFF: // working set maintenance
					break;
				default:
					if ((m[0] >= 0x92) && (m[0] <= 0xBF))
					{
						// other commands: function code, then "no error" where the
						// response's error byte usually is
						reply({ m[0], 0xFF, 0xFF, 0xFF, 0x00, 0xFF, 0xFF, 0xFF });
					}
					break;
			}
		}

		void SimVt::soft_key(std::uint16_t objectId, std::uint8_t code, std::uint16_t parentMask, std::uint8_t keyNumber)
		{
			if (isPresent)
			{
				reply({ 0x00, code, b(objectId, 0), b(objectId, 1), b(parentMask, 0), b(parentMask, 1), keyNumber, 0xFF });
			}
		}

		void SimVt::button(std::uint16_t objectId, std::uint8_t code, std::uint16_t parentMask, std::uint8_t keyNumber)
		{
			if (isPresent)
			{
				reply({ 0x01, code, b(objectId, 0), b(objectId, 1), b(parentMask, 0), b(parentMask, 1), keyNumber, 0xFF });
			}
		}

		void SimVt::enter_number(std::uint16_t objectId, std::uint32_t value)
		{
			if (isPresent)
			{
				reply({ 0x05, b(objectId, 0), b(objectId, 1), 0xFF, b(value, 0), b(value, 1), b(value, 2), b(value, 3) });
			}
		}

		void SimVt::language(const char *code, std::uint8_t byte4, std::uint8_t byte5)
		{
			const std::uint8_t d[8] = { static_cast<std::uint8_t>(code[0]), static_cast<std::uint8_t>(code[1]), 0x00, 0x00, byte4, byte5, 0xFF, 0xFF };
			std::memcpy(languageCommand, d, 8);
			languageSet = true;
			if (isPresent)
			{
				send(kLanguageCommand, kGlobal, languageCommand, 6);
			}
		}

		std::uint32_t SimVt::number(std::uint16_t objectId) const
		{
			auto it = numbers.find(objectId);
			return (it != numbers.end()) ? it->second : 0xFFFFFFFFu;
		}

		std::string SimVt::string_value(std::uint16_t objectId) const
		{
			auto it = strings.find(objectId);
			return (it != strings.end()) ? it->second : std::string();
		}

		int SimVt::count(std::uint8_t function) const
		{
			return static_cast<int>(std::count_if(log.begin(), log.end(), [&](const std::vector<std::uint8_t> &m) { return m[0] == function; }));
		}

		void SimVt::clear_log()
		{
			numbers.clear();
			strings.clear();
			log.clear();
		}
	} // namespace host
} // namespace vtkit
