#ifndef __VALUELIN_1_H_
#define __VALUELIN_1_H_

#ifdef __cplusplus

#include "icsneo/device/device.h"
#include "icsneo/device/devicetype.h"
#include "icsneo/device/tree/valuelin/valuelinsettings.h"

namespace icsneo {

class ValueLIN_1 : public Device {
public:
	// Serial numbers start with V6 for ValueLIN-1
	// USB PID is 0x1110, standard driver is CDCACM
	ICSNEO_FINDABLE_DEVICE(ValueLIN_1, DeviceType::ValueLIN_1, "V6");

	static const std::vector<Network>& GetSupportedNetworks() {
		static std::vector<Network> supportedNetworks = {
			Network::NetID::LIN_01,
			Network::NetID::ISO9141_01,
		};
		return supportedNetworks;
	}

	ProductID getProductID() const override {
		return ProductID::ValueLIN;
	}

	const std::vector<ChipInfo>& getChipInfo() const override {
		static std::vector<ChipInfo> chips = {
			{ChipID::ValueLIN_MCHIP, true, "MCHIP", "valuelin_mchip_ief", 0, FirmwareType::IEF},
		};
		return chips;
	}

	BootloaderPipeline getBootloader() override {
		return BootloaderPipeline()
			.add<EnterBootloaderPhase>()
			.add<FlashPhase>(ChipID::ValueLIN_MCHIP, BootloaderCommunication::RED)
			.add<EnterApplicationPhase>(ChipID::ValueLIN_MCHIP)
			.add<WaitPhase>(std::chrono::milliseconds(3000))
			.add<ReconnectPhase>();
	}

protected:
	ValueLIN_1(neodevice_t neodevice, const driver_factory_t& makeDriver) : Device(neodevice) {
		initialize<ValueLINSettings>(makeDriver);
	}

	void setupSupportedRXNetworks(std::vector<Network>& rxNetworks) override {
		for(auto& netid : GetSupportedNetworks())
			rxNetworks.emplace_back(netid);
	}

	// The supported TX networks are the same as the supported RX networks for this device
	void setupSupportedTXNetworks(std::vector<Network>& txNetworks) override { setupSupportedRXNetworks(txNetworks); }

	bool supportsEraseMemory() const override {
		return true;
	}
};

}

#endif // __cplusplus

#endif
