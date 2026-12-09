#include "vtkit/esp/vt_session.hpp"

#include "vtkit/esp/log_sink.hpp"
#include "vtkit/terminals.hpp"

#include "isobus/isobus/can_NAME_filter.hpp"
#include "isobus/isobus/can_network_manager.hpp"
#include "isobus/isobus/can_partnered_control_function.hpp"
#include "isobus/isobus/isobus_virtual_terminal_client.hpp"

#include "esp_log.h"
#include "esp_timer.h"

#include <cstdio>
#include <cstring>

namespace vtkit
{
	namespace esp
	{
		namespace
		{
			const char *TAG = "vt";
		}

		VtSession *VtSession::instance = nullptr;

		bool VtSession::begin(std::shared_ptr<isobus::InternalControlFunction> icf, PoolBuilder poolBuilder, const SessionOptions &opts)
		{
			builder = std::move(poolBuilder);
			options = opts;
			Target design;
			design.maskPixels = options.design.maskPixels;
			design.softKeyWidth = design.softKeyHeight = options.design.softKeyPixels;
			designPool = builder ? builder(design) : std::vector<std::uint8_t>{};
			if (designPool.empty())
			{
				ESP_LOGE(TAG, "object pool build failed");
				return false;
			}
			label = vtkit::version_label(designPool, options.labelPrefix);
			ESP_LOGI(TAG, "object pool %u bytes, version %s (laid out for each terminal at upload)", static_cast<unsigned>(designPool.size()), label.c_str());

			const std::vector<isobus::NAMEFilter> vtFilter = {
				isobus::NAMEFilter(isobus::NAME::NAMEParameters::FunctionCode, static_cast<std::uint8_t>(isobus::NAME::Function::VirtualTerminal))
			};
			auto partner = isobus::CANNetworkManager::CANNetwork.create_partnered_control_function(icf->get_can_port(), vtFilter);
			canPort = icf->get_can_port();
			vtClient = std::make_shared<isobus::VirtualTerminalClient>(partner, icf);
			instance = this;
			// No set_object_pool_scaling(): the pool is laid out for the
			// terminal in prepare_upload_pool(). (The library's font table maps
			// 12x16 to 8x12 for scale factors 0.75-1.30.)
			vtClient->register_object_pool_data_chunk_callback(0, static_cast<std::uint32_t>(designPool.size()), &VtSession::pool_chunk, label);

			auto keyListener = [this](const isobus::VirtualTerminalClient::VTKeyEvent &e) {
				if (e.keyEvent == isobus::VirtualTerminalClient::KeyActivationCode::ButtonUnlatchedOrReleased)
				{
					std::lock_guard<std::mutex> lock(eventMutex);
					events.push_back({ Event::Kind::Key, e.objectID, 0 });
				}
			};
			vtClient->get_vt_soft_key_event_dispatcher().add_listener(keyListener);
			vtClient->get_vt_button_event_dispatcher().add_listener(keyListener);
			vtClient->get_vt_change_numeric_value_event_dispatcher().add_listener([this](const isobus::VirtualTerminalClient::VTChangeNumericValueEvent &e) {
				std::lock_guard<std::mutex> lock(eventMutex);
				events.push_back({ Event::Kind::Numeric, e.objectID, e.value });
			});

			vtClient->initialize(true);
			activeMask = options.initialMask;
			return true;
		}

		// Called by the VT client (its thread) for each chunk of the upload.
		bool VtSession::pool_chunk(std::uint32_t, std::uint32_t offset, std::uint32_t length, std::uint8_t *buffer, void *)
		{
			VtSession *self = instance;
			if ((nullptr == self) || (nullptr == self->vtClient) || (nullptr == buffer))
			{
				return false;
			}
			if (0 == offset)
			{
				self->prepare_upload_pool();
			}
			const std::vector<std::uint8_t> &source = self->uploadPool.empty() ? self->designPool : self->uploadPool;
			if ((static_cast<std::uint64_t>(offset) + length) > source.size())
			{
				return false;
			}
			std::memcpy(buffer, source.data() + offset, length);
			return true;
		}

		Target VtSession::reported_target() const
		{
			using V = isobus::VirtualTerminalClient::VTVersion;
			using F = isobus::VirtualTerminalClient::FontSize;
			Target t;
			t.maskPixels = options.design.maskPixels;
			t.softKeyWidth = t.softKeyHeight = options.design.softKeyPixels;
			const V v = vtClient->get_connected_vt_version();
			t.vtVersion = ((v == V::Version4) || (v == V::Version5) || (v == V::Version6)) ? 4 : 3;
			if (vtClient->get_number_x_pixels() > 0)
			{
				t.maskPixels = vtClient->get_number_x_pixels();
			}
			if ((vtClient->get_softkey_x_axis_pixels() > 0) && (vtClient->get_softkey_y_axis_pixels() > 0))
			{
				t.softKeyWidth = vtClient->get_softkey_x_axis_pixels();
				t.softKeyHeight = vtClient->get_softkey_y_axis_pixels();
			}
			std::uint16_t fonts = 0;
			for (std::uint8_t f = 0; f < 15; f++)
			{
				if (vtClient->get_font_size_supported(static_cast<F>(f)))
				{
					fonts = static_cast<std::uint16_t>(fonts | (1u << f));
				}
			}
			t.fontsSupported = (0 != fonts) ? fonts : kAllFonts;
			return t;
		}

		// By the time the upload starts, the terminal has answered Get Memory
		// (version), Get Number of Soft Keys, Get Text Font Data and Get
		// Hardware (mask size).
		void VtSession::prepare_upload_pool()
		{
			const Target t = reported_target();
			uploadPool = builder(t);
			if (uploadPool.size() != designPool.size())
			{
				ESP_LOGE(TAG, "pool for this terminal is %u bytes, expected %u: sending the design-size pool",
				         static_cast<unsigned>(uploadPool.size()), static_cast<unsigned>(designPool.size()));
				uploadPool.clear();
				servedVersion = 3;
				return;
			}
			servedVersion = t.vtVersion;
			servedMask = t.maskPixels;
			servedKeyW = t.softKeyWidth;
			servedKeyH = t.softKeyHeight;
			ESP_LOGI(TAG, "building screens for this terminal: VT version %d format, %ux%u mask, %ux%u soft keys", t.vtVersion, t.maskPixels,
			         t.maskPixels, t.softKeyWidth, t.softKeyHeight);
		}

		bool VtSession::poll(int commandBudget)
		{
			budget = commandBudget;
			if (nullptr == vtClient)
			{
				return false;
			}
			const int state = static_cast<int>(vtClient->get_state());
			if (state != lastLoggedState)
			{
				lastLoggedState = state;
				ESP_LOGI(TAG, "VT: %s", state_text());
			}
			const bool isConnected = vtClient->get_is_connected();
			const bool justConnected = isConnected && !wasConnected;
			wasConnected = isConnected;

			// Which VT we're paired with (changes when terminals are swapped)
			if (auto partner = vtClient->get_partner_control_function())
			{
				const std::uint64_t name = partner->get_NAME().get_full_name();
				if ((0 != name) && (name != lastPartnerName))
				{
					if (0 != lastPartnerName)
					{
						ESP_LOGI(TAG, "now paired with a different VT (NAME %016llX)", static_cast<unsigned long long>(name));
					}
					lastPartnerName = name;
				}
			}

			// No VT: roll-call the network so a silent VT is dropped and a new
			// (or restarted) one is adopted. 3 s grace, then every 4 s for a
			// minute, then every 30 s.
			const std::int64_t now = esp_timer_get_time();
			if (isConnected)
			{
				disconnectedSinceUs = 0;
			}
			else
			{
				if (0 == disconnectedSinceUs)
				{
					disconnectedSinceUs = now;
				}
				const std::int64_t away = now - disconnectedSinceUs;
				const std::int64_t interval = (away < 60000000) ? 4000000 : 30000000;
				if ((away > 3000000) && ((now - lastClaimRequestUs) >= interval))
				{
					lastClaimRequestUs = now;
					if (isobus::CANNetworkManager::CANNetwork.send_request_for_address_claim(canPort))
					{
						ESP_LOGD(TAG, "no VT: requesting address claims to find one");
					}
				}
			}
			if (justConnected)
			{
				ESP_LOGI(TAG, "VT connected, sending all values");
				numbers.clear();
				strings.clear();
				attributes.clear();
				activeMask = options.initialMask;
			}
			if (!isConnected)
			{
				std::lock_guard<std::mutex> lock(eventMutex);
				events.clear();
			}
			return justConnected;
		}

		bool VtSession::connected() const
		{
			return (nullptr != vtClient) && vtClient->get_is_connected();
		}

		const char *VtSession::state_text() const
		{
			if (nullptr == vtClient)
			{
				return "disabled";
			}
			using S = isobus::VirtualTerminalClient::StateMachineState;
			switch (vtClient->get_state())
			{
				case S::Disconnected:
					return "disconnected";
				case S::WaitForPartnerVTStatusMessage:
					return "waiting for a VT on the bus (no VT Status message seen)";
				case S::SendWorkingSetMasterMessage:
					return "announcing working set";
				case S::ReadyForObjectPool:
					return "preparing object pool";
				case S::SendGetMemory:
				case S::WaitForGetMemoryResponse:
					return "asking VT for memory";
				case S::SendGetNumberSoftkeys:
				case S::WaitForGetNumberSoftKeysResponse:
					return "asking VT for soft keys";
				case S::SendGetTextFontData:
				case S::WaitForGetTextFontDataResponse:
					return "asking VT for fonts";
				case S::SendGetHardware:
				case S::WaitForGetHardwareResponse:
					return "asking VT for hardware";
				case S::SendGetVersions:
				case S::WaitForGetVersionsResponse:
					return "checking VT for a stored copy of the pool";
				case S::SendLoadVersion:
				case S::WaitForLoadVersionResponse:
					return "loading stored pool on VT";
				case S::UploadObjectPool:
					return "UPLOADING object pool";
				case S::SendEndOfObjectPool:
				case S::WaitForEndOfObjectPoolResponse:
					return "VT is checking the uploaded pool";
				case S::SendStoreVersion:
				case S::WaitForStoreVersionResponse:
					return "VT is storing the pool";
				case S::Connected:
					return "connected";
				case S::Failed:
					return "FAILED (VT rejected the pool or did not answer)";
				default:
					return "connecting";
			}
		}

		bool VtSession::set_number(std::uint16_t objectId, std::uint32_t value, std::uint32_t deadband)
		{
			auto it = numbers.find(objectId);
			if (it != numbers.end())
			{
				const std::uint32_t diff = (it->second > value) ? (it->second - value) : (value - it->second);
				if ((diff == 0) || ((diff < deadband) && (value != 0)))
				{
					return true;
				}
			}
			if (budget <= 0)
			{
				return false;
			}
			budget--;
			if (vtClient->send_change_numeric_value(objectId, value))
			{
				numbers[objectId] = value;
				return true;
			}
			return false;
		}

		bool VtSession::set_string(std::uint16_t objectId, const std::string &value, std::uint16_t length)
		{
			const std::string fitted = fit(value, length);
			auto it = strings.find(objectId);
			if ((it != strings.end()) && (it->second == fitted))
			{
				return true;
			}
			if (budget <= 0)
			{
				return false;
			}
			budget--;
			if (vtClient->send_change_string_value(objectId, fitted))
			{
				strings[objectId] = fitted;
				return true;
			}
			return false;
		}

		bool VtSession::set_attribute(std::uint16_t objectId, std::uint8_t attributeId, std::uint32_t value)
		{
			const std::uint32_t key = (static_cast<std::uint32_t>(objectId) << 8) | attributeId;
			auto it = attributes.find(key);
			if ((it != attributes.end()) && (it->second == value))
			{
				return true;
			}
			if (budget <= 0)
			{
				return false;
			}
			budget--;
			if (vtClient->send_change_attribute(objectId, attributeId, value))
			{
				attributes[key] = value;
				return true;
			}
			return false;
		}

		bool VtSession::show_mask(std::uint16_t maskId)
		{
			if (vtClient->send_change_active_mask(options.workingSetId, maskId))
			{
				activeMask = maskId;
				return true;
			}
			return false;
		}

		bool VtSession::set_soft_key_mask(std::uint16_t dataMaskId, std::uint16_t softKeyMaskId)
		{
			return vtClient->send_change_softkey_mask(isobus::VirtualTerminalClient::MaskType::DataMask, dataMaskId, softKeyMaskId);
		}

		void VtSession::beep(std::uint8_t activations, std::uint16_t frequencyHz, std::uint16_t onMs, std::uint16_t offMs)
		{
			vtClient->send_control_audio_signal(activations, frequencyHz, onMs, offMs);
		}

		void VtSession::drain(std::vector<Event> &out)
		{
			out.clear();
			std::lock_guard<std::mutex> lock(eventMutex);
			out.swap(events);
		}

		void VtSession::restart()
		{
			if (nullptr != vtClient)
			{
				vtClient->restart_communication();
			}
		}

		void VtSession::print_diagnostics(const ObjectNamer &namer) const
		{
			std::printf("VT client: %s\n", state_text());
			std::printf("  object pool %u bytes, version label %s\n", static_cast<unsigned>(designPool.size()), label.c_str());
			const int served = servedVersion.load();
			if (served > 0)
			{
				std::printf("  screens built for this terminal: VT version %d format, %u px mask, %ux%u px soft keys\n", served, servedMask.load(),
				            servedKeyW.load(), servedKeyH.load());
			}
			else
			{
				std::printf("  screens not uploaded this session (the terminal loaded its stored copy, or not connected yet)\n");
			}
			const std::string rejection = vt_rejection_report(namer);
			if (!rejection.empty())
			{
				std::printf("  LAST REJECTION: %s\n", rejection.c_str());
			}
			if (nullptr == vtClient)
			{
				return;
			}
			auto vtCf = vtClient->get_partner_control_function();
			if ((nullptr != vtCf) && vtCf->get_address_valid())
			{
				std::printf("  VT found at address 0x%02X\n", vtCf->get_address());
			}
			else
			{
				std::printf("  no VT found on the bus yet\n");
			}
			if (!vtClient->get_is_connected())
			{
				return;
			}
			static const char *versions[] = { "2 or older", "3", "4", "5", "6", "unknown" };
			const int v = static_cast<int>(vtClient->get_connected_vt_version());
			std::printf("  VT version reported by the terminal: %s\n", versions[(v >= 0 && v <= 5) ? v : 5]);
			std::printf("  VT data mask %ux%u px, soft key designator %ux%u px, %u virtual / %u physical soft keys, active mask %u\n",
			            vtClient->get_number_x_pixels(), vtClient->get_number_y_pixels(), vtClient->get_softkey_x_axis_pixels(),
			            vtClient->get_softkey_y_axis_pixels(), vtClient->get_number_virtual_softkeys(), vtClient->get_number_physical_softkeys(),
			            activeMask);
			std::printf("  fonts the VT reports:");
			for (std::uint8_t f = 0; f < 15; f++)
			{
				if (vtClient->get_font_size_supported(static_cast<isobus::VirtualTerminalClient::FontSize>(f)))
				{
					std::printf(" %s", to_string(static_cast<FontSize>(f)));
				}
			}
			std::printf("\n");
			const std::uint8_t version = (v >= 1 && v <= 4) ? static_cast<std::uint8_t>(v + 2) : 0;
			const TerminalProfile *known = match_terminal(version, vtClient->get_number_x_pixels(), vtClient->get_softkey_x_axis_pixels(),
			                                              vtClient->get_softkey_y_axis_pixels(), vtClient->get_number_physical_softkeys());
			if (nullptr != known)
			{
				std::printf("  matches known terminal: %s (%s)\n", known->name, known->status);
			}
			else
			{
				std::printf("  not in the known terminal list: add it to isobus-vt-kit terminals/terminals.json\n");
			}
		}
	} // namespace esp
} // namespace vtkit
