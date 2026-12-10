#ifndef __READSETTINGSMESSAGE_H_
#define __READSETTINGSMESSAGE_H_

#ifdef __cplusplus

#include "icsneo/communication/message/message.h"
#include "icsneo/communication/communication.h"

namespace icsneo {

class ReadSettingsMessage : public RawMessage {
public:
	ReadSettingsMessage() : RawMessage(Message::Type::ReadSettings, Network::NetID::ReadSettings) {}
	
	enum class Response : uint8_t {
		OK = 0,
		GeneralFailure = 1,
		InvalidSubcommand = 2,
		InvalidSubversion = 3,
		NotEnoughMemory = 4,
		APIFailure = 5,
		APIUnsupported = 6,
		OKDefaultsUsed = 7, // Got the settings okay, but the defaults were used (after firmware upgrade or a checksum error)
	};

	// "OK" warning flags, the device may OR these onto OK or OKDefaultsUsed
	static constexpr uint8_t OKFlagAutomotiveSFP = 0x08; // Automotive SFP detected
	static constexpr uint8_t OKFlagPHYFirmwareMismatch = 0x10; // PHY FW to API FW potential incompatibility
	static constexpr uint8_t OKFlagsMask = OKFlagAutomotiveSFP | OKFlagPHYFirmwareMismatch;

	Response baseResponse() const { return Response(uint8_t(response) & ~OKFlagsMask); }
	bool isOK() const { return baseResponse() == Response::OK || baseResponse() == Response::OKDefaultsUsed; }

	Response response;
};

}

#endif // __cplusplus

#endif