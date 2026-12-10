#include "icsneo/communication/message/uartmessage.h"

#include <cstddef>
#include <limits>

using namespace icsneo;

namespace {

#pragma pack(push, 2)

// A UART frame from the device (received data or a transmit receipt), the CoreMini extended header.
// The whole payload, Length bytes, follows the header.
struct UARTHeader {
	// CxUART, word 0
	struct {
		uint16_t breakBefore : 1; // TX: a break went out before the data. RX: a break came in before the data
		uint16_t parityErr : 1; // RX: the last data byte failed its parity check
		uint16_t framingErr : 1; // RX: the last data byte had no stop bit
		uint16_t dropped : 1; // RX: received bytes were lost before this message
		uint16_t : 9;
		uint16_t NETWORKINDEX : 3; // DO NOT CLOBBER THIS
	} CxUART;

	// CxUART2, word 1, same TX bits as CxTRB0EID
	struct {
		uint16_t : 12;
		uint16_t txMsg : 1; // This is a TX receipt
		uint16_t txAborted : 1; // The device gave up on the transmit
		uint16_t : 1;
		uint16_t txError : 1; // The transmit failed (set with txAborted)
	} CxUART2;

	uint16_t unused; // Word 2, not used by UART
	uint8_t data[8]; // CxTRB0Dall, not used by UART
	uint16_t stats; // CxTRB0STAT, the description ID
	struct {
		uint64_t TS : 60;
		uint64_t : 3; // Reserved for future status bits
		uint64_t IsExtended : 1;
	} timestamp;

	uint16_t NetworkID;
	uint16_t Length; // Payload bytes after the header
};

#pragma pack(pop)

// Size of the CoreMiniMsgExtendedHdr the device sends
static constexpr size_t UARTHeaderSize = 28;
static_assert(sizeof(UARTHeader) == UARTHeaderSize, "UARTHeader must match the CoreMini extended header");

// Transmit request: length (2 bytes, little endian), description ID (2 bytes, big endian), flags (1 byte), data
static constexpr size_t TxHeaderSize = 5;
static constexpr uint8_t TxFlagBreak = 0x01; // Send a break before the data, other bits are reserved

} // namespace

std::shared_ptr<UARTMessage> UARTMessage::DecodeToMessage(const std::vector<uint8_t>& bytestream) {
	if(bytestream.size() < sizeof(UARTHeader))
		return nullptr;

	const UARTHeader* header = (const UARTHeader*)bytestream.data();

	// A Length past the end of the bytestream means a broken packet, so reject it rather than return part of the data
	const size_t dataLength = header->Length;
	if(bytestream.size() - sizeof(UARTHeader) < dataLength)
		return nullptr;

	auto msg = std::make_shared<UARTMessage>();
	const auto dataStart = bytestream.begin() + sizeof(UARTHeader);
	msg->data.assign(dataStart, dataStart + dataLength);

	msg->breakBefore = header->CxUART.breakBefore;
	msg->parityError = header->CxUART.parityErr;
	msg->framingError = header->CxUART.framingErr;
	msg->rxDropped = header->CxUART.dropped;

	// This timestamp is raw off the device (in timestampResolution increments)
	// Decoder will fix as it has information about the timestampResolution increments
	msg->timestamp = header->timestamp.TS;
	msg->transmitted = header->CxUART2.txMsg;
	msg->txAborted = header->CxUART2.txAborted;
	msg->error = msg->txAborted || header->CxUART2.txError || msg->parityError || msg->framingError;
	msg->description = header->stats;
	return msg;
}

bool UARTMessage::EncodeFromMessage(const UARTMessage& message, std::vector<uint8_t>& result, const device_eventhandler_t& report) {
	const size_t dataSize = message.data.size();
	// The length field is 2 bytes, each device rejects anything over its own limit
	if(dataSize > std::numeric_limits<uint16_t>::max()) {
		report(APIEvent::Type::MessageMaxLengthExceeded, APIEvent::Severity::Error);
		return false;
	}

	result.reserve(TxHeaderSize + dataSize);

	// Data length, little endian
	result.insert(result.end(), { uint8_t(dataSize), uint8_t(dataSize >> 8) });

	// Description ID, big endian
	result.insert(result.end(), { uint8_t(message.description >> 8), uint8_t(message.description) });

	result.push_back(message.breakBefore ? TxFlagBreak : 0);
	result.insert(result.end(), message.data.begin(), message.data.end());
	return true;
}
