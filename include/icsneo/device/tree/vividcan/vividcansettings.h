#ifndef __VIVIDCANSETTINGS_H_
#define __VIVIDCANSETTINGS_H_

#include <stdint.h>
#include "icsneo/device/idevicesettings.h"

#ifdef __cplusplus

namespace icsneo {

#endif

#pragma pack(push, 2)
typedef struct {
	uint32_t ecu_id;

	CAN_SETTINGS can1;// 12 bytes
	SWCAN_SETTINGS swcan1;// 14 bytes
	CAN_SETTINGS lsftcan1;// 12 bytes

	uint16_t network_enables;
	uint16_t network_enabled_on_boot;

	uint16_t iso15765_separation_time_offset;

	uint16_t perf_en;

	uint32_t pwr_man_timeout;
	uint16_t pwr_man_enable;

	uint16_t can_switch_mode;
	uint16_t termination_enables;

	struct
	{
		uint32_t disableUsbCheckOnBoot : 1;
		uint32_t enableLatencyTest : 1;
		uint32_t reserved : 30;
	} flags;
} vividcan_settings_t;
#pragma pack(pop)

#ifdef __cplusplus

static_assert(sizeof(vividcan_settings_t) == 64, "VividCAN settings size mismatch");

#include <iostream>

class VividCANSettings : public IDeviceSettings {
public:
	VividCANSettings(Device* device) : IDeviceSettings(device, sizeof(vividcan_settings_t)) {}
	const CAN_SETTINGS* getCANSettingsFor(Network net) const override {
		auto cfg = getStructurePointer<vividcan_settings_t>();
		if(cfg == nullptr)
			return nullptr;
		switch(net.getNetID()) {
			case Network::NetID::DWCAN_01:
				return &(cfg->can1);
			case Network::NetID::LSFTCAN_01:
				return &(cfg->lsftcan1);
			default:
				return nullptr;
		}
	}

	const CAN_SETTINGS* getLSFTCANSettingsFor(Network net) const override {
		auto cfg = getStructurePointer<vividcan_settings_t>();
		if(cfg == nullptr)
			return nullptr;
		switch(net.getNetID()) {
			case Network::NetID::LSFTCAN_01:
				return &(cfg->lsftcan1);
			default:
				return nullptr;
		}
	}

	const SWCAN_SETTINGS* getSWCANSettingsFor(Network net) const override {
		auto cfg = getStructurePointer<vividcan_settings_t>();
		if(cfg == nullptr)
			return nullptr;
		switch(net.getNetID()) {
			case Network::NetID::SWCAN_01:
				return &(cfg->swcan1);
			default:
				return nullptr;
		}
	}

	virtual std::vector<TerminationGroup> getTerminationGroups() const override {
		return {
			{ Network(Network::NetID::DWCAN_01) }
		};
	}

	/**
	 * We need to override the canTerminationBeEnabledFor, isTerminationEnabledFor, and setTerminationFor
	 * functions for VividCAN because the termination_enables member is 16 bits instead of the standard 64 bits.
	 */

	bool canTerminationBeEnabledFor(Network net) const override {
		// Since there is (currently) only one network available for terminations on VividCAN,
		// there is no need to check if other networks have been enabled within the group.
		return isTerminationSupportedFor(net);
	}

	std::optional<bool> isTerminationEnabledFor(Network net) const override {
		if(!settingsLoaded) {
			report(APIEvent::Type::SettingsReadError, APIEvent::Severity::Error);
			return std::nullopt;
		}

		if(disabled) {
			report(APIEvent::Type::SettingsNotAvailable, APIEvent::Severity::Error);
			return std::nullopt;
		}

		auto cfg = getStructurePointer<vividcan_settings_t>();
		ICSNEO_UNALIGNED(const uint16_t*) terminationEnables = &cfg->termination_enables;

		const auto cmNet = net.getCoreMini();
		if(!cmNet.has_value() || uint8_t(*cmNet) >= 16 || !isTerminationSupportedFor(net)) {
			report(APIEvent::Type::TerminationNotSupportedNetwork, APIEvent::Severity::Error);
			return std::nullopt;
		}

		return (*terminationEnables >> uint8_t(*cmNet)) & 0x1;
	}

	bool setTerminationFor(Network net, bool enabled) override {
		if(!settingsLoaded) {
			report(APIEvent::Type::SettingsReadError, APIEvent::Severity::Error);
			return false;
		}

		if(disabled) {
			report(APIEvent::Type::SettingsNotAvailable, APIEvent::Severity::Error);
			return false;
		}

		if(readonly) {
			report(APIEvent::Type::SettingsReadOnly, APIEvent::Severity::Error);
			return false;
		}

		auto cfg = getMutableStructurePointer<vividcan_settings_t>();
		ICSNEO_UNALIGNED(uint16_t*) terminationEnables = &cfg->termination_enables;
		if(terminationEnables == nullptr) {
			report(APIEvent::Type::SettingsNotAvailable, APIEvent::Severity::Error);
			return false;
		}

		// This function reports its own error statuses
		if(!canTerminationBeEnabledFor(net))
			return false;

		const auto cmNet = net.getCoreMini();
		if(!cmNet.has_value() || uint8_t(*cmNet) >= 16) {
			report(APIEvent::Type::TerminationNotSupportedNetwork, APIEvent::Severity::Error);
			return false;
		}

		const uint16_t mask = 1ull << uint8_t(*cmNet);
		if(enabled)
			*terminationEnables |= mask;
		else
			*terminationEnables &= ~mask;
		return true;
	}

	std::optional<bool> isPerfTestEnabled() const override {
		auto cfg = getStructurePointer<vividcan_settings_t>();
		if(cfg == nullptr)
			return std::nullopt;
		
		return std::make_optional<bool>(cfg->perf_en != 0);
	}

	bool setPerfTestEnable(bool enable) override {
		auto cfg = getMutableStructurePointer<vividcan_settings_t>();
		if(cfg == nullptr)
			return false;

		cfg->perf_en = !!enable;
		return true;
	}
};

}

#endif // __cplusplus

#endif