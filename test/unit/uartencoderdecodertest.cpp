#include "icsneo/icsneocpp.h"
#include "icsneo/communication/encoder.h"
#include "icsneo/communication/decoder.h"
#include "icsneo/communication/packet.h"
#include "icsneo/communication/message/uartmessage.h"
#include "icsneo/communication/message/canmessage.h"
#include "icsneo/communication/packetizer.h"
#include "icsneo/api/eventmanager.h"
#include "gtest/gtest.h"
#include <algorithm>
#include <limits>
#include <optional>
#include <vector>

using namespace icsneo;

// Host to device long format: 0xAA, 0x0C, size (2 bytes), netid (2 bytes), then the UART payload
static constexpr size_t TxSizeOffset = 2;
static constexpr size_t TxNetIDOffset = 4;
static constexpr size_t TxPayloadStart = 6;
// UART payload: length (2 bytes, little endian), description ID (2 bytes, big endian), flags, data
static constexpr size_t TxLengthOffset = TxPayloadStart;
static constexpr size_t TxDescriptionOffset = TxPayloadStart + 2;
static constexpr size_t TxFlagsOffset = TxPayloadStart + 4;
static constexpr size_t TxHeaderSize = 5;
static constexpr size_t TxDataStart = TxPayloadStart + TxHeaderSize;
static constexpr uint8_t TxFlagBreak = 0x01;
// The size field counts the payload plus 7 bytes of framing
static constexpr size_t TxSizeOverhead = 7;
// A UART message longer than a CAN FD frame
static constexpr size_t LargeDataLength = 1500;

// Byte offsets in the device's CoreMini extended header, the UART data follows it
static constexpr size_t RxHeaderSize = 28;
static constexpr size_t RxWord0Offset = 0;
static constexpr size_t RxWord1Offset = 2;
static constexpr size_t RxStatsOffset = 14;
static constexpr size_t RxTimestampOffset = 16;
static constexpr size_t RxLengthOffset = 26;

// CxUART and CxUART2 bits
static constexpr uint16_t RxBreak = 0x0001;
static constexpr uint16_t RxParityError = 0x0002;
static constexpr uint16_t RxFramingError = 0x0004;
static constexpr uint16_t RxDropped = 0x0008;
static constexpr uint16_t RxTxMsg = 0x1000;
static constexpr uint16_t RxTxAborted = 0x2000;
static constexpr uint16_t RxTxError = 0x8000;
// Top bit of the 8-byte timestamp, the 60-bit tick count is below it
static constexpr uint64_t RxTimestampExtended = uint64_t(1) << 63;

// The device header fields the UART decoder reads
struct RxHeader {
	uint16_t word0 = 0; // CxUART bits
	uint16_t word1 = 0; // CxUART2 bits
	uint16_t stats = 0; // Description ID
	uint64_t timestamp = 0;
	uint16_t length = 0; // Data bytes after the header
};

class UARTEncoderDecoderTest : public ::testing::Test {
protected:
	void SetUp() override {
		report = [](APIEvent::Type, APIEvent::Severity) {
			// Unless caught by the test, nothing should report an error
			EXPECT_TRUE(false);
		};
		packetizer.emplace([this](APIEvent::Type t, APIEvent::Severity s) {
			report(t, s);
		});
		packetEncoder.emplace([this](APIEvent::Type t, APIEvent::Severity s) {
			report(t, s);
		});
		packetDecoder.emplace([this](APIEvent::Type t, APIEvent::Severity s) {
			report(t, s);
		});
	}

	// A device packet, the header then the payload
	static std::vector<uint8_t> devicePacket(const RxHeader& pkt, const std::vector<uint8_t>& payload) {
		std::vector<uint8_t> bytes(RxHeaderSize);
		putLE16(bytes, RxWord0Offset, pkt.word0);
		putLE16(bytes, RxWord1Offset, pkt.word1);
		putLE16(bytes, RxStatsOffset, pkt.stats);
		for(size_t i = 0; i < sizeof(pkt.timestamp); i++)
			bytes[RxTimestampOffset + i] = uint8_t(pkt.timestamp >> (i * 8));
		putLE16(bytes, RxLengthOffset, pkt.length);
		bytes.insert(bytes.end(), payload.begin(), payload.end());
		return bytes;
	}

	static void putLE16(std::vector<uint8_t>& bytes, size_t offset, uint16_t value) {
		bytes[offset] = uint8_t(value);
		bytes[offset + 1] = uint8_t(value >> 8);
	}

	static uint16_t getLE16(const std::vector<uint8_t>& bytes, size_t offset) {
		return uint16_t(bytes[offset] | (bytes[offset + 1] << 8));
	}

	static std::vector<uint8_t> counting(size_t length) {
		std::vector<uint8_t> data(length);
		for(size_t i = 0; i < length; i++)
			data[i] = uint8_t(i);
		return data;
	}

	// Encode a long message and check the framing around it
	void checkLongEncode(Network::NetID netid, size_t length) {
		auto message = std::make_shared<UARTMessage>();
		message->network = netid;
		message->data = counting(length);

		std::vector<uint8_t> bytestream;
		EXPECT_TRUE(packetEncoder->encode(*packetizer, bytestream, message));
		ASSERT_GE(bytestream.size(), TxDataStart + length);
		EXPECT_EQ(getLE16(bytestream, TxSizeOffset), TxHeaderSize + length + TxSizeOverhead);
		EXPECT_EQ(getLE16(bytestream, TxNetIDOffset), uint16_t(netid));
		EXPECT_EQ(getLE16(bytestream, TxLengthOffset), length);
		EXPECT_EQ(bytestream[TxFlagsOffset], 0x00);
		EXPECT_TRUE(std::equal(message->data.begin(), message->data.end(), bytestream.begin() + TxDataStart));
	}

	device_eventhandler_t report;
	std::optional<Encoder> packetEncoder;
	std::optional<Packetizer> packetizer;
	std::optional<Decoder> packetDecoder;
};

TEST_F(UARTEncoderDecoderTest, NetworkTypeTest) {
	EXPECT_EQ(Network(Network::NetID::UART_01).getType(), Network::Type::UART);
	EXPECT_EQ(Network(Network::NetID::UART_08).getType(), Network::Type::UART);
	EXPECT_STREQ(Network::GetTypeString(Network::Type::UART), "UART");
}

TEST_F(UARTEncoderDecoderTest, PacketEncoderShortTest) {
	auto message = std::make_shared<UARTMessage>();
	message->network = Network::NetID::UART_01;
	message->data = {0x11, 0x22, 0x33};

	std::vector<uint8_t> bytestream;
	EXPECT_TRUE(packetEncoder->encode(*packetizer, bytestream, message));
	const std::vector<uint8_t> expected = {
		0xaa, 0x0c, // long format
		0x0f, 0x00, // size
		0x40, 0x00, // UART_01
		0x03, 0x00, // length, little endian
		0x00, 0x00, // description
		0x00, // no break
		0x11, 0x22, 0x33};
	EXPECT_EQ(bytestream, expected);
}

TEST_F(UARTEncoderDecoderTest, PacketEncoderBreakDescriptionTest) {
	auto message = std::make_shared<UARTMessage>();
	message->network = Network::NetID::UART_02;
	message->breakBefore = true;
	message->description = 0x1234;
	message->data = {0xa1, 0xb2, 0xc3};

	std::vector<uint8_t> bytestream;
	EXPECT_TRUE(packetEncoder->encode(*packetizer, bytestream, message));
	const std::vector<uint8_t> expected = {
		0xaa, 0x0c, // long format
		0x0f, 0x00, // size
		0x41, 0x00, // UART_02
		0x03, 0x00, // length, little endian
		0x12, 0x34, // description, big endian
		0x01, // break
		0xa1, 0xb2, 0xc3};
	EXPECT_EQ(bytestream, expected);
}

TEST_F(UARTEncoderDecoderTest, PacketEncoderBreakOnlyTest) {
	auto message = std::make_shared<UARTMessage>();
	message->network = Network::NetID::UART_01;
	message->breakBefore = true;

	std::vector<uint8_t> bytestream;
	EXPECT_TRUE(packetEncoder->encode(*packetizer, bytestream, message));
	const std::vector<uint8_t> expected = {
		0xaa, 0x0c, // long format
		0x0c, 0x00, // size
		0x40, 0x00, // UART_01
		0x00, 0x00, // no data
		0x00, 0x00, // description
		0x01, // break
		'A'}; // padding to 16 bits
	EXPECT_EQ(bytestream, expected);
}

TEST_F(UARTEncoderDecoderTest, PacketEncoderLongTest) {
	// Longer than the old one-byte length could hold
	checkLongEncode(Network::NetID::UART_03, 300);
}

TEST_F(UARTEncoderDecoderTest, PacketEncoderLargeTest) {
	checkLongEncode(Network::NetID::UART_08, LargeDataLength);
}

TEST_F(UARTEncoderDecoderTest, PacketEncoderTooLongTest) {
	std::optional<APIEvent::Type> reported;
	report = [&reported](APIEvent::Type t, APIEvent::Severity) { reported = t; };

	auto message = std::make_shared<UARTMessage>();
	message->network = Network::NetID::UART_01;
	// One byte more than the 2-byte length field holds
	message->data.resize(size_t(std::numeric_limits<uint16_t>::max()) + 1);

	std::vector<uint8_t> bytestream;
	EXPECT_FALSE(packetEncoder->encode(*packetizer, bytestream, message));
	EXPECT_EQ(reported, APIEvent::Type::MessageMaxLengthExceeded);
}

TEST_F(UARTEncoderDecoderTest, PacketEncoderWrongMessageTest) {
	std::optional<APIEvent::Type> reported;
	report = [&reported](APIEvent::Type t, APIEvent::Severity) { reported = t; };

	auto message = std::make_shared<CANMessage>();
	message->network = Network::NetID::UART_01;

	std::vector<uint8_t> bytestream;
	EXPECT_FALSE(packetEncoder->encode(*packetizer, bytestream, message));
	EXPECT_EQ(reported, APIEvent::Type::MessageFormattingError);
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderRxFlagsTest) {
	RxHeader pkt;
	pkt.word0 |= RxBreak;
	pkt.word0 |= RxFramingError;
	pkt.word0 |= RxDropped;
	pkt.length = 4;
	pkt.timestamp = 100;
	pkt.timestamp |= RxTimestampExtended;
	const std::vector<uint8_t> expected = {0xa0, 0xa1, 0xa2, 0xa3};

	auto packet = std::make_shared<Packet>();
	packet->network = Network::NetID::UART_02;
	packet->data = devicePacket(pkt, expected);

	std::shared_ptr<Message> decoded;
	EXPECT_TRUE(packetDecoder->decode(decoded, packet));
	auto msg = std::dynamic_pointer_cast<UARTMessage>(decoded);
	ASSERT_NE(msg, nullptr);
	EXPECT_EQ(msg->network, Network(Network::NetID::UART_02));
	EXPECT_EQ(msg->data, expected);
	EXPECT_TRUE(msg->breakBefore);
	EXPECT_TRUE(msg->framingError);
	EXPECT_FALSE(msg->parityError);
	EXPECT_TRUE(msg->rxDropped);
	EXPECT_FALSE(msg->transmitted);
	EXPECT_FALSE(msg->txAborted);
	EXPECT_TRUE(msg->error);
	EXPECT_EQ(msg->description, 0);
	EXPECT_EQ(msg->timestamp, 100u * packetDecoder->timestampResolution);
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderRxParityErrorTest) {
	RxHeader pkt;
	pkt.word0 |= RxParityError;
	pkt.length = 1;
	auto msg = UARTMessage::DecodeToMessage(devicePacket(pkt, {0x55}));
	ASSERT_NE(msg, nullptr);
	EXPECT_EQ(msg->data, std::vector<uint8_t>({0x55}));
	EXPECT_TRUE(msg->parityError);
	EXPECT_FALSE(msg->framingError);
	EXPECT_FALSE(msg->breakBefore);
	EXPECT_FALSE(msg->rxDropped);
	EXPECT_TRUE(msg->error);
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderRxNoErrorTest) {
	RxHeader pkt;
	pkt.length = 2;
	auto msg = UARTMessage::DecodeToMessage(devicePacket(pkt, {0x01, 0x02}));
	ASSERT_NE(msg, nullptr);
	EXPECT_EQ(msg->data, std::vector<uint8_t>({0x01, 0x02}));
	EXPECT_FALSE(msg->error);
	EXPECT_FALSE(msg->transmitted);
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderTxReceiptTest) {
	RxHeader pkt;
	pkt.word0 |= RxBreak;
	pkt.word1 |= RxTxMsg;
	pkt.word1 |= RxTxAborted;
	pkt.word1 |= RxTxError;
	pkt.stats = 0x1234;
	pkt.length = 2;
	auto msg = UARTMessage::DecodeToMessage(devicePacket(pkt, {0x04, 0x47}));
	ASSERT_NE(msg, nullptr);
	EXPECT_EQ(msg->data, std::vector<uint8_t>({0x04, 0x47}));
	EXPECT_TRUE(msg->breakBefore);
	EXPECT_TRUE(msg->transmitted);
	EXPECT_TRUE(msg->txAborted);
	EXPECT_TRUE(msg->error);
	EXPECT_EQ(msg->description, 0x1234);
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderTxReceiptOkTest) {
	RxHeader pkt;
	pkt.word1 |= RxTxMsg;
	pkt.stats = 0x55;
	auto msg = UARTMessage::DecodeToMessage(devicePacket(pkt, {}));
	ASSERT_NE(msg, nullptr);
	EXPECT_TRUE(msg->data.empty());
	EXPECT_TRUE(msg->transmitted);
	EXPECT_FALSE(msg->txAborted);
	EXPECT_FALSE(msg->error);
	EXPECT_EQ(msg->description, 0x55);
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderTxErrorOnlyTest) {
	RxHeader pkt;
	pkt.word1 |= RxTxMsg;
	pkt.word1 |= RxTxError;
	auto msg = UARTMessage::DecodeToMessage(devicePacket(pkt, {}));
	ASSERT_NE(msg, nullptr);
	EXPECT_FALSE(msg->txAborted);
	EXPECT_TRUE(msg->error);
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderBitPositionsTest) {
	// Every bit at once, then one at a time below
	std::vector<uint8_t> bytes(RxHeaderSize + 1);
	putLE16(bytes, RxWord0Offset, RxBreak | RxParityError | RxFramingError | RxDropped);
	putLE16(bytes, RxWord1Offset, RxTxMsg | RxTxAborted | RxTxError);
	putLE16(bytes, RxStatsOffset, 0xbeef);
	putLE16(bytes, RxTimestampOffset, 0x0102);
	putLE16(bytes, RxLengthOffset, 1);
	bytes[RxHeaderSize] = 0x7e;

	auto msg = UARTMessage::DecodeToMessage(bytes);
	ASSERT_NE(msg, nullptr);
	EXPECT_EQ(msg->data, std::vector<uint8_t>({0x7e}));
	EXPECT_TRUE(msg->breakBefore);
	EXPECT_TRUE(msg->parityError);
	EXPECT_TRUE(msg->framingError);
	EXPECT_TRUE(msg->rxDropped);
	EXPECT_TRUE(msg->transmitted);
	EXPECT_TRUE(msg->txAborted);
	EXPECT_TRUE(msg->error);
	EXPECT_EQ(msg->description, 0xbeef);
	EXPECT_EQ(msg->timestamp, 0x0102u);

	// One bit at a time, so a swapped pair shows up
	putLE16(bytes, RxWord1Offset, 0);
	putLE16(bytes, RxWord0Offset, RxParityError);
	msg = UARTMessage::DecodeToMessage(bytes);
	ASSERT_NE(msg, nullptr);
	EXPECT_FALSE(msg->breakBefore);
	EXPECT_TRUE(msg->parityError);
	EXPECT_FALSE(msg->framingError);
	EXPECT_FALSE(msg->rxDropped);

	putLE16(bytes, RxWord0Offset, RxDropped);
	msg = UARTMessage::DecodeToMessage(bytes);
	ASSERT_NE(msg, nullptr);
	EXPECT_FALSE(msg->parityError);
	EXPECT_FALSE(msg->framingError);
	EXPECT_TRUE(msg->rxDropped);
	EXPECT_FALSE(msg->error);

	putLE16(bytes, RxWord0Offset, 0);
	putLE16(bytes, RxWord1Offset, RxTxAborted);
	msg = UARTMessage::DecodeToMessage(bytes);
	ASSERT_NE(msg, nullptr);
	EXPECT_FALSE(msg->transmitted);
	EXPECT_TRUE(msg->txAborted);
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderLongTest) {
	// Longer than the old one-byte length could hold
	const auto expected = counting(300);
	RxHeader pkt;
	pkt.length = uint16_t(expected.size());

	auto packet = std::make_shared<Packet>();
	packet->network = Network::NetID::UART_03;
	packet->data = devicePacket(pkt, expected);

	std::shared_ptr<Message> decoded;
	EXPECT_TRUE(packetDecoder->decode(decoded, packet));
	auto msg = std::dynamic_pointer_cast<UARTMessage>(decoded);
	ASSERT_NE(msg, nullptr);
	EXPECT_EQ(msg->data, expected);
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderLargeTest) {
	const auto expected = counting(LargeDataLength);
	RxHeader pkt;
	pkt.length = uint16_t(expected.size());
	auto msg = UARTMessage::DecodeToMessage(devicePacket(pkt, expected));
	ASSERT_NE(msg, nullptr);
	EXPECT_EQ(msg->data, expected);
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderTrailingBytesTest) {
	// Bytes after Length (such as padding) are not data
	RxHeader pkt;
	pkt.length = 2;
	auto msg = UARTMessage::DecodeToMessage(devicePacket(pkt, {1, 2, 3}));
	ASSERT_NE(msg, nullptr);
	EXPECT_EQ(msg->data, std::vector<uint8_t>({1, 2}));
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderTruncatedTest) {
	// A Length past the end of the packet is a broken packet, it is rejected
	RxHeader pkt;
	pkt.length = 50;
	EXPECT_EQ(UARTMessage::DecodeToMessage(devicePacket(pkt, {1, 2, 3})), nullptr);

	pkt.length = 4;
	EXPECT_EQ(UARTMessage::DecodeToMessage(devicePacket(pkt, {1, 2, 3})), nullptr);

	std::optional<APIEvent::Type> reported;
	report = [&reported](APIEvent::Type t, APIEvent::Severity) { reported = t; };
	auto packet = std::make_shared<Packet>();
	packet->network = Network::NetID::UART_01;
	packet->data = devicePacket(pkt, {1, 2, 3});
	std::shared_ptr<Message> decoded;
	EXPECT_FALSE(packetDecoder->decode(decoded, packet));
	EXPECT_EQ(reported, APIEvent::Type::PacketDecodingError);
}

TEST_F(UARTEncoderDecoderTest, PacketDecoderTooShortTest) {
	EXPECT_EQ(UARTMessage::DecodeToMessage(std::vector<uint8_t>(RxHeaderSize - 1)), nullptr);
	EXPECT_EQ(UARTMessage::DecodeToMessage(std::vector<uint8_t>()), nullptr);

	// A header alone with no data is fine
	auto msg = UARTMessage::DecodeToMessage(std::vector<uint8_t>(RxHeaderSize));
	ASSERT_NE(msg, nullptr);
	EXPECT_TRUE(msg->data.empty());
}

TEST_F(UARTEncoderDecoderTest, EncodeDecodeRoundTripTest) {
	// The transmit payload and the receipt carry the same data and description
	auto message = std::make_shared<UARTMessage>();
	message->network = Network::NetID::UART_01;
	message->description = 0x4321;
	message->breakBefore = true;
	message->data = counting(400);

	std::vector<uint8_t> bytestream;
	EXPECT_TRUE(packetEncoder->encode(*packetizer, bytestream, message));
	ASSERT_GE(bytestream.size(), TxDataStart + message->data.size());
	EXPECT_EQ(bytestream[TxDescriptionOffset], 0x43);
	EXPECT_EQ(bytestream[TxDescriptionOffset + 1], 0x21);
	EXPECT_EQ(bytestream[TxFlagsOffset], TxFlagBreak);

	RxHeader pkt;
	pkt.word0 |= RxBreak;
	pkt.word1 |= RxTxMsg;
	pkt.stats = 0x4321;
	pkt.length = getLE16(bytestream, TxLengthOffset);
	const std::vector<uint8_t> payload(bytestream.begin() + TxDataStart, bytestream.begin() + TxDataStart + pkt.length);
	auto msg = UARTMessage::DecodeToMessage(devicePacket(pkt, payload));
	ASSERT_NE(msg, nullptr);
	EXPECT_EQ(msg->data, message->data);
	EXPECT_EQ(msg->description, message->description);
	EXPECT_TRUE(msg->breakBefore);
	EXPECT_TRUE(msg->transmitted);
}
