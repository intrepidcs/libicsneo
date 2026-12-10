#ifndef __UARTMESSAGE_H_
#define __UARTMESSAGE_H_

#ifdef __cplusplus

#include "icsneo/communication/message/message.h"
#include "icsneo/api/eventmanager.h"
#include <cstdint>
#include <memory>
#include <vector>

namespace icsneo {

/**
 * A UART frame, such as UART over a CAN transceiver. The device groups received
 * bytes into one message until the line goes quiet, a break comes in, or a byte has an error.
 */
class UARTMessage : public Frame {
public:
	// Decode a UART frame from the device, nullptr if the bytestream is too short for its header or data
	static std::shared_ptr<UARTMessage> DecodeToMessage(const std::vector<uint8_t>& bytestream);
	// Append the transmit request for message to bytestream, false (and reported) if the data is too long
	static bool EncodeFromMessage(const UARTMessage& message, std::vector<uint8_t>& bytestream, const device_eventhandler_t& report);

	bool breakBefore = false; // A break goes out (transmit) or came in (receive) before the data
	bool parityError = false; // The last byte in data failed its parity check
	bool framingError = false; // The last byte in data had no stop bit
	bool rxDropped = false; // The device lost received bytes somewhere before this message
	bool txAborted = false; // The device gave up on the transmit, data is what was asked for
};

}

#endif // __cplusplus

#endif
